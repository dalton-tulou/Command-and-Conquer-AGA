/*
** Screen test for the C&C Amiga port.
**
** Opens an AGA PAL Hires screen (640x256, 8 bitplanes), loads one B2 frame
** dumped by the Mac prototype (AMIGA_DUMP), converts it to bitplanes with a
** 32-pixel merge C2P and shows it. Then times the C2P into chip RAM (the
** screen) and into fast RAM, checks the bitplanes against the chunky image
** and writes the results to screentest.log in the current directory.
**
** Usage: screentest [dumpfile] [seconds]   (defaults: b2.raw, 6)
** Left mouse button closes the screen early.
*/

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <devices/timer.h>
#include <graphics/gfx.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include <graphics/gfxbase.h>
#include <stdio.h>
#include <stdlib.h>

#define WIDTH 640
#define HEIGHT 256
#define DEPTH 8
#define RUNS 20

struct Device* TimerBase;
extern struct ExecBase* SysBase;

static UBYTE* chunky;
static ULONG palette32[1 + 256 * 3 + 1];
static BPTR logfile;

/*
** Prints to the console and the log with dos.library's formatter (RawDoFmt
** rules: every argument is a 32-bit long, so use %ld, %lx and %s). On the
** 68k all variadic arguments are passed as longs on the stack, so the
** va_list can be handed over as the argument array.
*/
#include <stdarg.h>
static void say(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    VPrintf((STRPTR)fmt, (APTR)ap);
    if (logfile) {
        VFPrintf(logfile, (STRPTR)fmt, (APTR)ap);
        Flush(logfile);
    }
    va_end(ap);
}

/*
** Reads the AMIGA_DUMP format: width and height as 16-bit little endian, then
** width*height indices, then 256 RGB triplets. In B2 mode the image is in
** the top 256 rows.
*/
static int load_dump(const char* name)
{
    UBYTE hdr[4];
    BPTR f = Open((STRPTR)name, MODE_OLDFILE);
    if (!f) {
        say("cannot open %s\n", name);
        return 0;
    }
    Read(f, hdr, 4);
    int w = hdr[0] | (hdr[1] << 8);
    int h = hdr[2] | (hdr[3] << 8);
    if (w != WIDTH || h < HEIGHT) {
        say("unexpected size %ldx%ld\n", w, h);
        Close(f);
        return 0;
    }
    Read(f, chunky, WIDTH * HEIGHT);
    Seek(f, 4 + w * h, OFFSET_BEGINNING);
    UBYTE rgb[768];
    Read(f, rgb, 768);
    Close(f);

    palette32[0] = (256 << 16) | 0;
    for (int i = 0; i < 768; i++) {
        palette32[1 + i] = rgb[i] * 0x01010101UL;
    }
    palette32[1 + 768] = 0;
    return 1;
}

/*
** 32 pixels (8 longs) to 8 plane longs. Each step swaps one bit of the long
** index with one bit of the bit position:
**   long [L2 L1 L0] pos [B1 B0 c2 c1 c0]  ->  long [c1 c0 c2] pos [L2 L1 L0 B1 B0]
** where L = long, B = byte in long, c = bit in byte from the MSB.
*/
#define MERGE(a, b, mask, shift)                                                                                       \
    {                                                                                                                  \
        ULONG t = (((b) >> (shift)) ^ (a)) & (mask);                                                                   \
        (a) ^= t;                                                                                                      \
        (b) ^= t << (shift);                                                                                           \
    }

static const int plane_of_long[8] = {
    /* long i holds bit c = (i&1)*4 + (i>>2&1)*2 + (i>>1&1) from the MSB, plane = 7-c */
    7 - 0, 7 - 4, 7 - 1, 7 - 5, 7 - 2, 7 - 6, 7 - 3, 7 - 7};

static void c2p(const UBYTE* src, PLANEPTR* planes, int bpr)
{
    for (int y = 0; y < HEIGHT; y++) {
        const ULONG* s = (const ULONG*)(src + y * WIDTH);
        int row = y * bpr;
        ULONG* p0 = (ULONG*)(planes[plane_of_long[0]] + row);
        ULONG* p1 = (ULONG*)(planes[plane_of_long[1]] + row);
        ULONG* p2 = (ULONG*)(planes[plane_of_long[2]] + row);
        ULONG* p3 = (ULONG*)(planes[plane_of_long[3]] + row);
        ULONG* p4 = (ULONG*)(planes[plane_of_long[4]] + row);
        ULONG* p5 = (ULONG*)(planes[plane_of_long[5]] + row);
        ULONG* p6 = (ULONG*)(planes[plane_of_long[6]] + row);
        ULONG* p7 = (ULONG*)(planes[plane_of_long[7]] + row);
        for (int x = 0; x < WIDTH / 32; x++) {
            ULONG d0 = s[0], d1 = s[1], d2 = s[2], d3 = s[3];
            ULONG d4 = s[4], d5 = s[5], d6 = s[6], d7 = s[7];
            s += 8;

            MERGE(d0, d4, 0x0000ffff, 16);
            MERGE(d1, d5, 0x0000ffff, 16);
            MERGE(d2, d6, 0x0000ffff, 16);
            MERGE(d3, d7, 0x0000ffff, 16);

            MERGE(d0, d2, 0x00ff00ff, 8);
            MERGE(d1, d3, 0x00ff00ff, 8);
            MERGE(d4, d6, 0x00ff00ff, 8);
            MERGE(d5, d7, 0x00ff00ff, 8);

            MERGE(d0, d1, 0x0f0f0f0f, 4);
            MERGE(d2, d3, 0x0f0f0f0f, 4);
            MERGE(d4, d5, 0x0f0f0f0f, 4);
            MERGE(d6, d7, 0x0f0f0f0f, 4);

            MERGE(d0, d4, 0x33333333, 2);
            MERGE(d1, d5, 0x33333333, 2);
            MERGE(d2, d6, 0x33333333, 2);
            MERGE(d3, d7, 0x33333333, 2);

            MERGE(d0, d2, 0x55555555, 1);
            MERGE(d1, d3, 0x55555555, 1);
            MERGE(d4, d6, 0x55555555, 1);
            MERGE(d5, d7, 0x55555555, 1);

            *p0++ = d0;
            *p1++ = d1;
            *p2++ = d2;
            *p3++ = d3;
            *p4++ = d4;
            *p5++ = d5;
            *p6++ = d6;
            *p7++ = d7;
        }
    }
}

/* Counts pixels whose bitplane value differs from the chunky image. */
static long verify(PLANEPTR* planes, int bpr)
{
    long bad = 0;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            int v = 0;
            for (int p = 0; p < DEPTH; p++) {
                if (planes[p][y * bpr + (x >> 3)] & (0x80 >> (x & 7))) {
                    v |= 1 << p;
                }
            }
            if (v != chunky[y * WIDTH + x]) {
                bad++;
            }
        }
    }
    return bad;
}

static ULONG eclock_freq;

/* Average C2P time in microseconds (integer math: no float support needed). */
static ULONG time_c2p(PLANEPTR* planes, int bpr)
{
    struct EClockVal a, b;
    eclock_freq = ReadEClock(&a);
    for (int i = 0; i < RUNS; i++) {
        c2p(chunky, planes, bpr);
    }
    ReadEClock(&b);
    ULONG ticks = (b.ev_lo - a.ev_lo) / RUNS;
    return ticks * 1000 / (eclock_freq / 1000);
}

static int lmb(void)
{
    return !(*(volatile UBYTE*)0xbfe001 & 0x40);
}

int main(int argc, char** argv)
{
    const char* dump = argc > 1 ? argv[1] : "b2.raw";
    int seconds = argc > 2 ? atoi(argv[2]) : 6;
    int rc = 20;
    struct Screen* scr = NULL;
    struct timerequest tr;
    UBYTE* fast = NULL;

    logfile = Open((STRPTR) "screentest.log", MODE_NEWFILE);
    say("C&C Amiga screen test\n");
    say("CPU flags $%04lx, chip %ld KB, fast %ld KB free\n",
         (long)SysBase->AttnFlags,
         (unsigned long)AvailMem(MEMF_CHIP) / 1024,
         (unsigned long)AvailMem(MEMF_FAST) / 1024);

    if (OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest*)&tr, 0)) {
        say("cannot open timer.device\n");
        goto out;
    }
    TimerBase = tr.tr_node.io_Device;

    chunky = AllocVec(WIDTH * HEIGHT, MEMF_FAST | MEMF_CLEAR);
    if (!chunky) {
        chunky = AllocVec(WIDTH * HEIGHT, MEMF_ANY | MEMF_CLEAR);
    }
    if (!chunky || !load_dump(dump)) {
        goto out;
    }

    ULONG modeid = PAL_MONITOR_ID | HIRES_KEY;
    say("mode $%08lx available: %s\n", (unsigned long)modeid, ModeNotAvailable(modeid) ? "no" : "yes");

    ULONG screen_err = 0;
    /* Without SetPatch in the Startup-Sequence the ROM leaves AGA off; turn it on. */
    SetChipRev(SETCHIPREV_BEST);
    say("chip revision bits $%02lx (AGA Alice: %s)\n", (long)GfxBase->ChipRevBits0,
        (GfxBase->ChipRevBits0 & GFXF_AA_ALICE) ? "yes" : "no");
    scr = OpenScreenTags(NULL,
                         SA_ErrorCode, (ULONG)&screen_err,
                         SA_Width, WIDTH,
                         SA_Height, HEIGHT,
                         SA_Depth, DEPTH,
                         SA_DisplayID, modeid,
                         SA_Quiet, TRUE,
                         SA_ShowTitle, FALSE,
                         SA_Type, CUSTOMSCREEN,
                         SA_Exclusive, TRUE,
                         SA_Draggable, FALSE,
                         SA_Interleaved, FALSE,
                         TAG_DONE);
    if (!scr) {
        say("cannot open the screen, error %ld\n", (long)screen_err);
        goto out;
    }
    struct BitMap* bm = scr->RastPort.BitMap;
    say("screen %ldx%ld, bitmap %ld planes, %ld bytes/row, %s\n",
         scr->Width, scr->Height, bm->Depth, bm->BytesPerRow,
         (GetBitMapAttr(bm, BMA_FLAGS) & BMF_INTERLEAVED) ? "interleaved" : "planar");
    if (bm->Depth < DEPTH) {
        say("bitmap has too few planes\n");
        goto out;
    }

    LoadRGB32(&scr->ViewPort, palette32);
    c2p(chunky, bm->Planes, bm->BytesPerRow);

    long bad = verify(bm->Planes, bm->BytesPerRow);
    say("verify against chunky: %ld wrong pixels\n", bad);

    ULONG chip_us = time_c2p(bm->Planes, bm->BytesPerRow);
    say("c2p 640x256 to chip RAM: %ld.%02ld ms (avg of %ld)\n",
        (unsigned long)chip_us / 1000, (unsigned long)chip_us % 1000 / 10, RUNS);

    fast = AllocVec(WIDTH / 8 * HEIGHT * DEPTH, MEMF_FAST);
    if (fast) {
        PLANEPTR fp[DEPTH];
        for (int p = 0; p < DEPTH; p++) {
            fp[p] = fast + p * (WIDTH / 8 * HEIGHT);
        }
        ULONG fast_us = time_c2p(fp, WIDTH / 8);
        say("c2p 640x256 to fast RAM: %ld.%02ld ms (avg of %ld)\n",
            (unsigned long)fast_us / 1000, (unsigned long)fast_us % 1000 / 10, RUNS);
        say("verify fast copy: %ld wrong pixels\n", verify(fp, WIDTH / 8));
    } else {
        say("no fast RAM for the second timing\n");
    }
    say("E-clock %ld Hz\n", (unsigned long)eclock_freq);

    for (int i = 0; i < seconds * 50 && !lmb(); i++) {
        WaitTOF();
    }
    rc = bad ? 10 : 0;
    say("done\n");

out:
    if (scr) {
        CloseScreen(scr);
    }
    if (fast) {
        FreeVec(fast);
    }
    if (chunky) {
        FreeVec(chunky);
    }
    if (TimerBase) {
        CloseDevice((struct IORequest*)&tr);
    }
    if (logfile) {
        Close(logfile);
    }
    return rc;
}
