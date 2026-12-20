/*
** Round trip of a recording of two DOS v1.22 games (tools/src/dos-nullmodem.ts --log, on
** the nullmodem-dos branch):
** every frame is rebuilt from the logged data, read back by NullWire::Receiver, turned
** into the game's own structures and back to the wire format, and compared.
**
** Usage: test_nullwire capture.log
*/
#include "tiberiandawn/nullwire.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

SpecialClass Special;

static int hexval(char c)
{
    return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s capture.log\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "r");
    if (!f) {
        perror(argv[1]);
        return 2;
    }
    /* Send_FrameSync sends one event cut after its FrameInfo; it must still go out whole. */
    {
        EventClass sync;
        memset(&sync, 0, sizeof(sync));
        sync.Type = EventClass::FRAMESYNC;
        sync.Frame = 2;
        sync.MPlayerID = 0x20;
        sync.Data.FrameInfo.CRC = 0x00577097;
        sync.Data.FrameInfo.Delay = 2;
        int short_len = (int)(offsetof(EventClass, Data) + sizeof(sync.Data.FrameInfo));
        unsigned char w[64];
        EventClass got;
        int wl = NullWire::To_Wire(&sync, short_len, w, sizeof(w));
        int nl = wl ? NullWire::From_Wire(w, wl, &got, sizeof(got)) : 0;
        if (wl != NullWire::EVENT_SIZE || nl != (int)sizeof(EventClass) || got.Type != sync.Type
            || got.Frame != 2 || got.MPlayerID != 0x20 || got.Data.FrameInfo.CRC != 0x00577097) {
            printf("short FRAMESYNC: wire %d, native %d\n", wl, nl);
            return 1;
        }
    }
    NullWire::Receiver rx;
    static char line[8192];
    int frames = 0, serial = 0, events = 0, acks = 0, bad = 0;
    unsigned char data[2048], framebuf[2100], popped[2048], native[8192], back[2048];
    while (fgets(line, sizeof(line), f)) {
        char dir[16], hex[4200];
        double t;
        int len;
        if (sscanf(line, "%lf %15s %d bytes sum ok %4199s", &t, dir, &len, hex) != 4) {
            continue;
        }
        for (int i = 0; i < len; i++) {
            data[i] = (unsigned char)(hexval(hex[2 * i]) * 16 + hexval(hex[2 * i + 1]));
        }
        /* Through the frame layer, with the '\r' and some noise in between. */
        int n = NullWire::Frame(data, len, framebuf);
        static const unsigned char noise[] = {0x00, 0xBD, 0x41};
        rx.Push(noise, sizeof(noise));
        rx.Push(framebuf, n);
        int got = rx.Pop(popped, sizeof(popped));
        frames++;
        if (got != len || memcmp(popped, data, len) != 0) {
            printf("%.3f frame layer: got %d bytes, want %d\n", t, got, len);
            bad++;
            continue;
        }
        NullWire::Header h;
        NullWire::Get_Header(data, h);
        unsigned char hb[NullWire::HEADER_SIZE];
        NullWire::Put_Header(hb, h);
        if (h.Magic != 0x1234 || memcmp(hb, data, sizeof(hb)) != 0) {
            printf("%.3f header %04x\n", t, h.Magic);
            bad++;
            continue;
        }
        if (h.Code == NullWire::CODE_ACK) {
            acks++;
            continue;
        }
        const unsigned char* wire = data + NullWire::HEADER_SIZE;
        int wlen = len - NullWire::HEADER_SIZE;
        int nlen = NullWire::From_Wire(wire, wlen, native, sizeof(native));
        int blen = nlen ? NullWire::To_Wire(native, nlen, back, sizeof(back)) : 0;
        if (blen != wlen) {
            printf("%.3f payload of %d bytes: native %d, back %d\n", t, wlen, nlen, blen);
            bad++;
            continue;
        }
        if (wlen == NullWire::SERIAL_PACKET) {
            serial++;
        } else {
            events += wlen / NullWire::EVENT_SIZE;
        }
        for (int i = 0; i < wlen; i++) {
            /* Union bytes a type does not use are old memory on DOS. */
            if (wlen % NullWire::EVENT_SIZE == 0) {
                int at = i % NullWire::EVENT_SIZE;
                if (at >= NullWire::Used_Bytes(wire[i - at])) {
                    continue;
                }
            }
            if (back[i] != wire[i]) {
                printf("%.3f %s byte %d of %d: %02x, want %02x\n  %s", t, dir, i, wlen, back[i], wire[i], line);
                bad++;
                break;
            }
        }
    }
    fclose(f);
    printf("%d frames: %d settings packets, %d events, %d acks; %d wrong; receiver: %u bad, %u bytes skipped\n",
           frames, serial, events, acks, bad, rx.BadFrames, rx.SkippedBytes);
    return bad ? 1 : 0;
}
