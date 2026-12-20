/*
** The serial line under the null-modem game (tiberiandawn/nullmgr.h): raw bytes in and
** out. Neither call may block the game.
*/
#ifndef NULLPORT_H
#define NULLPORT_H

class NullModemPort
{
public:
    virtual ~NullModemPort()
    {
    }
    /* Bytes that have arrived, at most max; 0 if none. */
    virtual int Read(unsigned char* buf, int max) = 0;
    /* Queues bytes for sending; returns how many were taken. */
    virtual int Write(const unsigned char* buf, int len) = 0;
};

#endif
