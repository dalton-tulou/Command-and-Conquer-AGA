/*
** A null-modem cable over TCP for the native build (tiberiandawn/nullgame.cpp), so that two
** games on one computer can play each other: VC_NULLMODEM_TCP=listen:<port> on one side,
** connect:<host>:<port> on the other. The game's protocol runs on top; this only moves bytes.
*/
#ifndef TCPSERIAL_H
#define TCPSERIAL_H

#include "nullport.h"

#include <vector>

class TcpSerialPort : public NullModemPort
{
public:
    TcpSerialPort(void);
    virtual ~TcpSerialPort(void);

    /* Opens the line as spec says; waits up to a minute for the other side. */
    bool Open(const char* spec);
    void Close(void);
    bool Is_Open(void) const
    {
        return Socket >= 0;
    }
    const char* Error(void) const
    {
        return ErrorText;
    }

    virtual int Read(unsigned char* buf, int max);
    virtual int Write(const unsigned char* buf, int len);

private:
    void Flush(void);

    int Socket;
    const char* ErrorText;
    std::vector<unsigned char> Pending; /* bytes the socket did not take yet */
};

#endif
