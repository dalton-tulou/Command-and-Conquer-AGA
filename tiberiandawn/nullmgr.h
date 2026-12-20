/*
** Null-modem connection manager that speaks the original game's protocol (C&C DOS
** v1.22), so this game can play against a PC running the original over a serial cable.
**
** Replaces EA's NullModemClass (NULLMGR.CPP, NULLCONN.CPP, NOSEQCON.CPP; never compiled
** in the remaster and built on Win32 there). The same behaviour, written anew:
**   - frames, header and payloads in the DOS layout (nullwire.h),
**   - DATA_ACK packets numbered, kept and resent every RetryDelta ticks until the other
**     side's ACK comes; the connection is lost when one goes unanswered for Timeout ticks,
**   - received DATA_ACK packets answered with an ACK, duplicates dropped, handed to the
**     game in order; DATA_NOACK packets handed over as they come,
**   - the average ACK round trip as the response time.
** The bytes go through a NullModemPort, so the class itself has no platform code.
*/
#ifndef NULLMGR_H
#define NULLMGR_H

#include "common/connmgr.h"
#include "common/nullport.h"

/*
** The most Get_Message writes: a settings packet, or the events of one packet. A buffer
** for it must hold this much (or MaxLen, if that is less).
*/
#define NULLMODEM_RECEIVE_MAX 512

class NullModemClass : public ConnManClass
{
public:
    NullModemClass(int numsend, int numreceive, int maxlen, unsigned short magicnum);
    virtual ~NullModemClass();

    /* Starts talking over port (not owned). One connection from here on. */
    int Init(NullModemPort* port);
    void Shutdown(void);
    int Delete_Connection(void);
    int Init_Send_Queue(void);
    void Reset_Connection(void);

    virtual int Service(void);
    int Send_Message(void* buf, int buflen, int ack_req = 1);
    int Get_Message(void* buf, int* buflen);

    virtual int Num_Connections(void)
    {
        return NumConnections;
    }
    virtual int Connection_ID(int)
    {
        return 0;
    }
    virtual int Connection_Index(int)
    {
        return 0;
    }
    int Num_Send(void)
    {
        return NumSendQueued;
    }
    int Num_Receive(void)
    {
        return NumReceiveQueued;
    }
    virtual int Global_Num_Send(void)
    {
        return Num_Send();
    }
    virtual int Global_Num_Receive(void)
    {
        return Num_Receive();
    }
    virtual int Private_Num_Send(int = CONNECTION_NONE)
    {
        return Num_Send();
    }
    virtual int Private_Num_Receive(int = CONNECTION_NONE)
    {
        return Num_Receive();
    }

    virtual void Reset_Response_Time(void);
    virtual unsigned int Response_Time(void);
    virtual void Set_Timing(unsigned int retrydelta, unsigned int maxretries, unsigned int timeout);

    virtual void Configure_Debug(int, int, int, const char**, int, int)
    {
    }
    virtual void Mono_Debug_Print(int, int)
    {
    }
    void Change_IRQ_Priority(int)
    {
    }

    /* Through the ConnManClass interface (queue.cpp uses these as "net"). */
    virtual int Send_Private_Message(void* buf, int buflen, int ack_req = 1, int = CONNECTION_NONE)
    {
        return Send_Message(buf, buflen, ack_req);
    }
    virtual int Get_Private_Message(void* buf, int* buflen, int* conn_id)
    {
        if (conn_id) {
            *conn_id = 0;
        }
        return Get_Message(buf, buflen);
    }

    char* BuildBuf; // the game builds its packets here (native layout)
    int MaxLen;     // largest packet the game may build, with a CommHeaderType

    /* Counters, written to debug.log when the connection closes. */
    unsigned SendOverflows;
    unsigned ReceiveOverflows;
    unsigned CRCErrors;
    unsigned Resends;
    unsigned PacketsSent;
    unsigned PacketsReceived;

    /* The clock in ticks of 1/60 s; the game's timer unless a test sets its own. */
    static unsigned long (*Clock)(void);

private:
    struct SendEntry
    {
        bool Used;
        unsigned char Code;
        unsigned int ID;
        unsigned long FirstTime;
        unsigned long LastTime;
        unsigned int Tries;
        int Len;
        unsigned char Data[512]; // header + payload, wire layout
    };
    struct ReceiveEntry
    {
        bool Used;
        unsigned long Order; // arrival order
        unsigned char Code;
        unsigned int ID;
        int Len;
        unsigned char Data[512]; // payload, wire layout
    };

    void Send_Raw(const unsigned char* data, int len);
    void Send_Ack(unsigned int id);
    void Receive_Packet(const unsigned char* data, int len);
    static unsigned long Now(void)
    {
        return Clock();
    }

    NullModemPort* Port;
    int NumConnections;
    unsigned short MagicNum;
    int NumSend;
    int NumReceive;
    SendEntry* SendQueue;
    ReceiveEntry* ReceiveQueue;
    int NumSendQueued;
    int NumReceiveQueued;
    unsigned long ArrivalCount;

    unsigned int NumSendAck;   // next DATA_ACK ID
    unsigned int NumSendNoAck; // next DATA_NOACK ID
    unsigned int LastSeqID;    // highest DATA_ACK ID received in sequence
    unsigned int LastReadID;   // last DATA_ACK ID handed to the game
    bool AnyReceived;          // LastSeqID is valid

    unsigned long RetryDelta;
    unsigned long MaxRetries; // (unsigned)-1: no limit
    unsigned long Timeout;

    unsigned long ResponseSum;
    unsigned int ResponseCount;

    void* RxReceiver; // NullWire::Receiver, kept out of this header
};

#endif
