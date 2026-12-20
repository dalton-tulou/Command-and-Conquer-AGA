/*
** The Amiga's serial port for the null-modem game. See amiga_serial.h.
**
** Nothing here blocks the game: writes go out asynchronously from a ring buffer, and
** reads only take the bytes serial.device already has (SDCMD_QUERY, then CMD_READ).
** serial.device raises DTR and RTS when it opens, which the original game on a PC
** needs to see before it talks.
*/
#include "amiga_serial.h"
#include "debugstring.h"

#include <devices/serial.h>
#include <exec/errors.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <string.h>

AmigaSerialPort::AmigaSerialPort(void)
    : BytesSent(0)
    , BytesReceived(0)
    , ReadErrors(0)
    , TxDropped(0)
    , ReadPort(NULL)
    , WritePort(NULL)
    , ReadReq(NULL)
    , WriteReq(NULL)
    , DeviceOpen(false)
    , WritePending(false)
    , ErrorText("Cannot open serial port")
    , TxRing(NULL)
    , TxHead(0)
    , TxTail(0)
    , TxChunk(NULL)
    , RxChunk(NULL)
    , RxChunkSize(0)
{
}

AmigaSerialPort::~AmigaSerialPort(void)
{
    Close();
}

bool AmigaSerialPort::Open(void)
{
    if (DeviceOpen) {
        return true;
    }

    TxRing = new unsigned char[TX_RING];
    TxChunk = (unsigned char*)AllocMem(TX_CHUNK, MEMF_PUBLIC);
    RxChunkSize = 0;
    ReadPort = CreateMsgPort();
    WritePort = CreateMsgPort();
    if (ReadPort) {
        ReadReq = (IOExtSer*)CreateIORequest(ReadPort, sizeof(IOExtSer));
    }
    if (WritePort) {
        WriteReq = (IOExtSer*)CreateIORequest(WritePort, sizeof(IOExtSer));
    }
    if (!TxRing || !TxChunk || !ReadReq || !WriteReq) {
        ErrorText = "Out of memory";
        Close();
        return false;
    }

    ULONG flags = SERF_XDISABLED | (Amiga_Serial_RtsCts ? SERF_7WIRE : 0);
    ReadReq->io_SerFlags = flags;
    if (OpenDevice((CONST_STRPTR)Amiga_Serial_Device, Amiga_Serial_Unit, (IORequest*)ReadReq, 0) != 0) {
        DBG_INFO("Serial port: cannot open %s unit %d (error %d)",
                 Amiga_Serial_Device,
                 Amiga_Serial_Unit,
                 (int)ReadReq->IOSer.io_Error);
        ErrorText = ReadReq->IOSer.io_Error == SerErr_DevBusy ? "Serial port is in use" : "Cannot open serial port";
        Close();
        return false;
    }
    DeviceOpen = true;

    ReadReq->IOSer.io_Command = SDCMD_SETPARAMS;
    ReadReq->io_Baud = Amiga_Serial_Baud;
    ReadReq->io_RBufLen = 16384;
    ReadReq->io_ReadLen = 8;
    ReadReq->io_WriteLen = 8;
    ReadReq->io_StopBits = 1;
    ReadReq->io_SerFlags = flags | SERF_RAD_BOOGIE;
    ReadReq->io_ExtFlags = 0;
    if (DoIO((IORequest*)ReadReq) != 0) {
        DBG_INFO("Serial port: %s does not take %d baud (error %d)",
                 Amiga_Serial_Device,
                 Amiga_Serial_Baud,
                 (int)ReadReq->IOSer.io_Error);
        ErrorText = "Serial port does not take the speed";
        Close();
        return false;
    }

    /* The write request shares the opened unit, with its own reply port. */
    memcpy(WriteReq, ReadReq, sizeof(IOExtSer));
    WriteReq->IOSer.io_Message.mn_ReplyPort = WritePort;

    /* Throw away whatever was waiting on the line before the game started. */
    ReadReq->IOSer.io_Command = CMD_CLEAR;
    DoIO((IORequest*)ReadReq);

    TxHead = TxTail = 0;
    BytesSent = BytesReceived = ReadErrors = TxDropped = 0;
    DBG_INFO("Serial port: %s unit %d, %d baud, %s handshake",
             Amiga_Serial_Device,
             Amiga_Serial_Unit,
             Amiga_Serial_Baud,
             Amiga_Serial_RtsCts ? "RTS/CTS" : "no");
    return true;
}

void AmigaSerialPort::Close(void)
{
    if (DeviceOpen) {
        DBG_INFO("Serial port closed: %u bytes sent, %u received, %u read errors, %u bytes not sent",
                 BytesSent,
                 BytesReceived,
                 ReadErrors,
                 TxDropped);
        if (WritePending) {
            AbortIO((IORequest*)WriteReq);
            WaitIO((IORequest*)WriteReq);
            WritePending = false;
        }
        CloseDevice((IORequest*)ReadReq);
        DeviceOpen = false;
    }
    if (ReadReq) {
        DeleteIORequest((IORequest*)ReadReq);
        ReadReq = NULL;
    }
    if (WriteReq) {
        DeleteIORequest((IORequest*)WriteReq);
        WriteReq = NULL;
    }
    if (ReadPort) {
        DeleteMsgPort(ReadPort);
        ReadPort = NULL;
    }
    if (WritePort) {
        DeleteMsgPort(WritePort);
        WritePort = NULL;
    }
    if (TxChunk) {
        FreeMem(TxChunk, TX_CHUNK);
        TxChunk = NULL;
    }
    if (RxChunk) {
        FreeMem(RxChunk, RxChunkSize);
        RxChunk = NULL;
        RxChunkSize = 0;
    }
    delete[] TxRing;
    TxRing = NULL;
}

void AmigaSerialPort::Kick_Write(void)
{
    if (!DeviceOpen) {
        return;
    }
    if (WritePending) {
        if (!CheckIO((IORequest*)WriteReq)) {
            return;
        }
        WaitIO((IORequest*)WriteReq);
        WritePending = false;
    }
    if (TxHead == TxTail) {
        return;
    }

    int n = 0;
    while (TxTail != TxHead && n < TX_CHUNK) {
        TxChunk[n++] = TxRing[TxTail];
        TxTail = (TxTail + 1) % TX_RING;
    }
    WriteReq->IOSer.io_Command = CMD_WRITE;
    WriteReq->IOSer.io_Data = TxChunk;
    WriteReq->IOSer.io_Length = n;
    SendIO((IORequest*)WriteReq);
    WritePending = true;
}

int AmigaSerialPort::Write(const unsigned char* buf, int len)
{
    if (!DeviceOpen) {
        return 0;
    }
    int n = 0;
    for (; n < len; n++) {
        int next = (TxHead + 1) % TX_RING;
        if (next == TxTail) {
            TxDropped += len - n;
            break;
        }
        TxRing[TxHead] = buf[n];
        TxHead = next;
    }
    BytesSent += n;
    Kick_Write();
    return n;
}

int AmigaSerialPort::Read(unsigned char* buf, int max)
{
    if (!DeviceOpen) {
        return 0;
    }
    Kick_Write();
    ReadReq->IOSer.io_Command = SDCMD_QUERY;
    if (DoIO((IORequest*)ReadReq) != 0) {
        return 0;
    }
    ULONG avail = ReadReq->IOSer.io_Actual;
    if (avail == 0) {
        return 0;
    }
    if (avail > (ULONG)max) {
        avail = max;
    }
    /* CMD_READ wants public memory; the game's buffer may be anywhere. */
    if ((int)avail > RxChunkSize) {
        if (RxChunk) {
            FreeMem(RxChunk, RxChunkSize);
        }
        RxChunkSize = max;
        RxChunk = (unsigned char*)AllocMem(RxChunkSize, MEMF_PUBLIC);
        if (!RxChunk) {
            RxChunkSize = 0;
            return 0;
        }
    }
    ReadReq->IOSer.io_Command = CMD_READ;
    ReadReq->IOSer.io_Data = RxChunk;
    ReadReq->IOSer.io_Length = avail;
    if (DoIO((IORequest*)ReadReq) != 0) {
        /* Overrun or framing error: the bytes are lost, the frame's checksum will fail. */
        ReadErrors++;
    }
    int n = ReadReq->IOSer.io_Actual;
    memcpy(buf, RxChunk, n);
    BytesReceived += n;
    return n;
}
