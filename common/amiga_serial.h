/*
** The Amiga's serial port for the null-modem game: serial.device behind NullModemPort.
** The game's protocol (tiberiandawn/nullmgr.h) runs on top; this only moves bytes.
*/
#ifndef AMIGA_SERIAL_H
#define AMIGA_SERIAL_H

#include "nullport.h"

/* Settings from the Shell arguments or tool types (amiga_env.c). */
extern "C" {
extern char Amiga_Serial_Device[64]; /* SERIALDEVICE=, default serial.device */
extern int Amiga_Serial_Unit;        /* SERIALUNIT=, default 0 */
extern int Amiga_Serial_Baud;        /* BAUD=, default 38400 */
extern int Amiga_Serial_RtsCts;      /* RTSCTS: hardware handshake (7-wire cable) */
}

struct MsgPort;
struct IOExtSer;

class AmigaSerialPort : public NullModemPort
{
public:
    AmigaSerialPort(void);
    virtual ~AmigaSerialPort(void);

    bool Open(void);
    void Close(void);
    bool Is_Open(void) const
    {
        return DeviceOpen;
    }
    /* Why the port did not open, for the message box. */
    const char* Error(void) const
    {
        return ErrorText;
    }

    virtual int Read(unsigned char* buf, int max);
    virtual int Write(const unsigned char* buf, int len);

    /* Counters for debug.log. */
    unsigned BytesSent;
    unsigned BytesReceived;
    unsigned ReadErrors;
    unsigned TxDropped;

private:
    enum
    {
        TX_RING = 16384,
        TX_CHUNK = 2048,
    };
    void Kick_Write(void);

    MsgPort* ReadPort;
    MsgPort* WritePort;
    IOExtSer* ReadReq;
    IOExtSer* WriteReq;
    bool DeviceOpen;
    bool WritePending;
    const char* ErrorText;
    unsigned char* TxRing;
    int TxHead;
    int TxTail;
    unsigned char* TxChunk;
    unsigned char* RxChunk;
    int RxChunkSize;
};

#endif
