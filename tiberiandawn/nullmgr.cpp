/*
** Null-modem connection manager speaking the original game's protocol. See nullmgr.h.
*/
#include "function.h"
#include "nullmgr.h"
#include "nullwire.h"
#include "common/timer.h"
#include "common/debugstring.h"

#include <string.h>

using NullWire::Receiver;
using NullWire::Header;
using namespace NullWire;

#define RXBUF(p) ((Receiver*)(p))

NullModemClass::NullModemClass(int numsend, int numreceive, int maxlen, unsigned short magicnum)
    : BuildBuf(NULL)
    , MaxLen(maxlen)
    , Port(NULL)
    , NumConnections(0)
    , MagicNum(magicnum)
    , NumSend(numsend)
    , NumReceive(numreceive)
    , SendQueue(NULL)
    , ReceiveQueue(NULL)
    , RetryDelta(60)
    , MaxRetries((unsigned long)-1)
    , Timeout(1200)
    , RxReceiver(NULL)
{
    Reset_Connection();
}

NullModemClass::~NullModemClass()
{
    Shutdown();
}

static unsigned long Game_Clock(void)
{
    return WinTickCount.Time();
}

unsigned long (*NullModemClass::Clock)(void) = Game_Clock;

int NullModemClass::Init(NullModemPort* port)
{
    Shutdown();
    Port = port;
    BuildBuf = new char[MaxLen];
    SendQueue = new SendEntry[NumSend];
    ReceiveQueue = new ReceiveEntry[NumReceive];
    RxReceiver = new Receiver;
    NumConnections = 1;
    SendOverflows = ReceiveOverflows = CRCErrors = Resends = PacketsSent = PacketsReceived = 0;
    Reset_Connection();
    return true;
}

void NullModemClass::Shutdown(void)
{
    if (Port) {
        DBG_INFO("Null modem: %u sent, %u received, %u resent, %u send and %u receive overflows, %u bad frames, "
                 "%u bytes between frames",
                 PacketsSent,
                 PacketsReceived,
                 Resends,
                 SendOverflows,
                 ReceiveOverflows,
                 RXBUF(RxReceiver)->BadFrames,
                 RXBUF(RxReceiver)->SkippedBytes);
    }
    delete[] BuildBuf;
    delete[] SendQueue;
    delete[] ReceiveQueue;
    delete RXBUF(RxReceiver);
    BuildBuf = NULL;
    SendQueue = NULL;
    ReceiveQueue = NULL;
    RxReceiver = NULL;
    Port = NULL;
    NumConnections = 0;
}

int NullModemClass::Delete_Connection(void)
{
    NumConnections = 0;
    Reset_Connection();
    return true;
}

/* Starts over: empty queues, packet numbering from 0, as when a connection is made. */
void NullModemClass::Reset_Connection(void)
{
    Init_Send_Queue();
    if (ReceiveQueue) {
        for (int i = 0; i < NumReceive; i++) {
            ReceiveQueue[i].Used = false;
        }
    }
    NumReceiveQueued = 0;
    ArrivalCount = 0;
    NumSendAck = 0;
    NumSendNoAck = 0;
    LastSeqID = 0xFFFFFFFF;
    LastReadID = 0xFFFFFFFF;
    Reset_Response_Time();
    if (RxReceiver) {
        RXBUF(RxReceiver)->Clear();
    }
}

/* Empties the send queue only, as Westwood's does: the packet numbering goes on.
   The dialogs call this when they close and the game starts, and the other side
   still remembers the last number it got, so starting again from 0 would make it
   take the next packets for old ones and drop them. */
int NullModemClass::Init_Send_Queue(void)
{
    if (SendQueue) {
        for (int i = 0; i < NumSend; i++) {
            SendQueue[i].Used = false;
        }
    }
    NumSendQueued = 0;
    return true;
}

void NullModemClass::Set_Timing(unsigned int retrydelta, unsigned int maxretries, unsigned int timeout)
{
    RetryDelta = retrydelta;
    MaxRetries = (unsigned long)(int)maxretries;
    Timeout = timeout;
}

void NullModemClass::Reset_Response_Time(void)
{
    ResponseSum = 0;
    ResponseCount = 0;
}

unsigned int NullModemClass::Response_Time(void)
{
    return ResponseCount ? ResponseSum / ResponseCount : 0;
}

/* ---------------------------------------------------------------- sending */

void NullModemClass::Send_Raw(const unsigned char* data, int len)
{
    unsigned char frame[sizeof(SendEntry::Data) + FRAME_HEAD + FRAME_TAIL];
    int n = NullWire::Frame(data, len, frame);
    if (Port->Write(frame, n) != n) {
        SendOverflows++;
    }
}

void NullModemClass::Send_Ack(unsigned int id)
{
    unsigned char buf[HEADER_SIZE];
    Header h;
    h.Magic = MagicNum;
    h.Code = CODE_ACK;
    h.PacketID = id;
    Put_Header(buf, h);
    Send_Raw(buf, HEADER_SIZE);
}

int NullModemClass::Send_Message(void* buf, int buflen, int ack_req)
{
    if (!Port || !SendQueue) {
        return false;
    }
    SendEntry* e = NULL;
    for (int i = 0; i < NumSend; i++) {
        if (!SendQueue[i].Used) {
            e = &SendQueue[i];
            break;
        }
    }
    if (!e) {
        SendOverflows++;
        return false;
    }
    int len = To_Wire(buf, buflen, e->Data + HEADER_SIZE, sizeof(e->Data) - HEADER_SIZE);
    if (!len) {
        DBG_ERROR("Null modem: cannot send a packet of %d bytes", buflen);
        return false;
    }
    Header h;
    h.Magic = MagicNum;
    h.Code = ack_req ? CODE_DATA_ACK : CODE_DATA_NOACK;
    h.PacketID = ack_req ? NumSendAck++ : NumSendNoAck++;
    Put_Header(e->Data, h);
    e->Used = true;
    e->Code = h.Code;
    e->ID = h.PacketID;
    e->Len = HEADER_SIZE + len;
    e->Tries = 0;
    e->FirstTime = Now();
    e->LastTime = 0;
    NumSendQueued++;
    PacketsSent++;

    /* Out at once, as the original does (its Service call follows the queueing). */
    Send_Raw(e->Data, e->Len);
    e->Tries = 1;
    e->LastTime = e->FirstTime;
    if (e->Code == CODE_DATA_NOACK) {
        e->Used = false;
        NumSendQueued--;
    }
    return true;
}

/* ---------------------------------------------------------------- receiving */

void NullModemClass::Receive_Packet(const unsigned char* data, int len)
{
    if (len < HEADER_SIZE) {
        return;
    }
    Header h;
    Get_Header(data, h);
    if (h.Magic != MagicNum) {
        return;
    }

    if (h.Code == CODE_ACK) {
        for (int i = 0; i < NumSend; i++) {
            SendEntry& e = SendQueue[i];
            if (e.Used && e.Code == CODE_DATA_ACK && e.ID == h.PacketID) {
                ResponseSum += Now() - e.FirstTime;
                ResponseCount++;
                e.Used = false;
                NumSendQueued--;
                break;
            }
        }
        return;
    }
    if (h.Code != CODE_DATA_ACK && h.Code != CODE_DATA_NOACK) {
        return;
    }
    int plen = len - HEADER_SIZE;
    if (plen > (int)sizeof(ReceiveEntry::Data)) {
        return;
    }

    if (h.Code == CODE_DATA_NOACK) {
        /* Keep the last free slot for the next DATA_ACK packet. */
        if (NumReceive - NumReceiveQueued <= 1) {
            ReceiveOverflows++;
            return;
        }
    } else {
        bool resend = (LastSeqID != 0xFFFFFFFF && h.PacketID <= LastSeqID);
        for (int i = 0; !resend && i < NumReceive; i++) {
            const ReceiveEntry& r = ReceiveQueue[i];
            resend = r.Used && r.Code == CODE_DATA_ACK && r.ID == h.PacketID;
        }
        if (resend) {
            Send_Ack(h.PacketID);
            return;
        }
        /* With one slot left, take only the packet that lets LastSeqID move on. */
        if (NumReceive - NumReceiveQueued <= 1 && h.PacketID != LastSeqID + 1) {
            ReceiveOverflows++;
            return;
        }
    }

    ReceiveEntry* r = NULL;
    for (int i = 0; i < NumReceive; i++) {
        if (!ReceiveQueue[i].Used) {
            r = &ReceiveQueue[i];
            break;
        }
    }
    if (!r) {
        ReceiveOverflows++;
        return; /* no ACK: the other side sends it again */
    }
    r->Used = true;
    r->Order = ArrivalCount++;
    r->Code = h.Code;
    r->ID = h.PacketID;
    r->Len = plen;
    memcpy(r->Data, data + HEADER_SIZE, plen);
    NumReceiveQueued++;
    PacketsReceived++;

    if (h.Code == CODE_DATA_ACK) {
        if (h.PacketID == LastSeqID + 1) {
            LastSeqID = h.PacketID;
            bool found;
            do {
                found = false;
                for (int i = 0; i < NumReceive; i++) {
                    const ReceiveEntry& q = ReceiveQueue[i];
                    if (q.Used && q.Code == CODE_DATA_ACK && q.ID == LastSeqID + 1) {
                        LastSeqID++;
                        found = true;
                        break;
                    }
                }
            } while (found);
        }
        Send_Ack(h.PacketID);
    }
}

int NullModemClass::Get_Message(void* buf, int* buflen)
{
    if (!ReceiveQueue) {
        return false;
    }
    /* Oldest first; a DATA_ACK packet only when it is the next in sequence. */
    for (;;) {
        ReceiveEntry* best = NULL;
        for (int i = 0; i < NumReceive; i++) {
            ReceiveEntry& r = ReceiveQueue[i];
            if (!r.Used) {
                continue;
            }
            if (r.Code == CODE_DATA_ACK && r.ID != LastReadID + 1) {
                continue;
            }
            if (!best || r.Order < best->Order) {
                best = &r;
            }
        }
        if (!best) {
            return false;
        }
        if (best->Code == CODE_DATA_ACK) {
            LastReadID = best->ID;
        }
        best->Used = false;
        NumReceiveQueued--;
        int n = From_Wire(best->Data, best->Len, buf, MaxLen < NULLMODEM_RECEIVE_MAX ? MaxLen : NULLMODEM_RECEIVE_MAX);
        if (n) {
            *buflen = n;
            return true;
        }
        DBG_ERROR("Null modem: dropped a packet of %d bytes", best->Len);
    }
}

/* ---------------------------------------------------------------- service */

int NullModemClass::Service(void)
{
    if (!Port) {
        return false;
    }

    unsigned char in[512];
    int n;
    while ((n = Port->Read(in, sizeof(in))) > 0) {
        int off = 0;
        while (off < n) {
            int took = RXBUF(RxReceiver)->Push(in + off, n - off);
            off += took;
            unsigned char packet[MAX_DATA];
            int len;
            while ((len = RXBUF(RxReceiver)->Pop(packet, sizeof(packet))) > 0) {
                Receive_Packet(packet, len);
            }
            if (!took) {
                RXBUF(RxReceiver)->Clear(); /* full of junk: start over */
            }
        }
    }
    CRCErrors = RXBUF(RxReceiver)->BadFrames;

    bool bad = false;
    unsigned long now = Now();
    for (int i = 0; i < NumSend; i++) {
        SendEntry& e = SendQueue[i];
        if (!e.Used) {
            continue;
        }
        if (now - e.LastTime > RetryDelta) {
            Send_Raw(e.Data, e.Len);
            e.LastTime = now;
            e.Tries++;
            Resends++;
        }
        if ((MaxRetries != (unsigned long)-1 && e.Tries >= MaxRetries) || now - e.FirstTime > Timeout) {
            bad = true;
        }
    }
    return !bad;
}
