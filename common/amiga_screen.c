/*
** Native AGA display and input for the Amiga build. See amiga_screen.h.
*/
#ifdef __amigaos__

#include "amiga_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <graphics/view.h>
#include <graphics/copper.h>
#include <graphics/sprite.h>
#include <graphics/videocontrol.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <devices/inputevent.h>
#include <devices/input.h>
#include <devices/timer.h>
#include <hardware/intbits.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include <hardware/dmabits.h>
#include <exec/interrupts.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
/* Own name for the timer.device base, so it cannot clash with one in libnix. */
#define TimerBase AmigaTimerBase
#include <proto/timer.h>

/*
** Set by Amiga_Screen_Open: 640x256 PAL Hires (the halved 640x512 game), 320x256 PAL Lores
** or 320x200 NTSC Lores (DOS game).
*/
static int WIDTH = 640;
static int HEIGHT = 256;

/*
** Rows of the game picture that are shown, and the screen row they start at. The PAL DOS
** game uses all 256 rows on the map, but its menus and full-screen pictures are 320x200:
** those are shown centred, with black above and below (Amiga_Screen_Set_View).
*/
static int view_y = 0;
static int view_h = 256;

/* Screen row of a picture row, and the other way round (clamped to the picture). */
static int screen_row(int y)
{
    return y + view_y;
}

static int picture_row(int sy)
{
    int y = sy - view_y;
    return y < 0 ? 0 : (y >= view_h ? view_h - 1 : y);
}
static int y_scale = 2;
#define DEPTH  8

static struct Screen* screen;
static struct Window* window;
static UWORD* blank_pointer; /* chip RAM, an empty sprite hides the system pointer */
static ULONG* shadow;        /* last shown image (fast RAM), for the partial C2P */
static int shadow_valid;
static void scroll_wait(void); /* a scroll blit (Amiga_Screen_Scroll) has finished */
static ULONG* scroll_force;          /* per screen row: 32-pixel groups to convert again */
static int scroll_forced;            /* scroll_force has bits */

/*
** Two bitmaps (Intuition screen buffers), used by the map scroll and the side selection.
** Normally everything is drawn into the shown one, as with a single bitmap. A scroll blits
** the shown one, moved, into the hidden one; Show converts the rest into it and shows it
** with ChangeScreenBuffer, and the drawing stays there until the next scroll.
**
** The groups outside the map columns (the sidebar) are written into both, so they are the
** same in both and need no copy at a scroll (dual_mask). Whenever one buffer was drawn
** alone (a full conversion, the loading box, the side selection), back_stale says so, and
** the next scroll converts those groups in full.
*/
static struct ScreenBuffer* sb[2];
static int dbuf_ok;                  /* sb[] usable */
static int front;                    /* buffer shown */
static int draw;                     /* buffer drawn into (front, or front ^ 1 after a scroll) */
static int swap_pending;             /* draw is to be shown at the end of Show */
static struct MsgPort* safe_port;    /* Intuition replies here when the old bitmap is not shown */
static int safe_pending;
static unsigned long safe_wait_us;   /* time waited for it */
unsigned long Amiga_Timer_Us(void);
static int back_stale = 1;           /* the groups outside the map differ between the buffers */
static int map_x0 = -1, map_x1;      /* map columns (pixels) of the last scroll */
static ULONG dual_mask;              /* groups not fully inside the map columns */
static ULONG straddle_mask;          /* groups partly inside them */
static UBYTE* straddle_tmp;          /* planar 32-pixel column, for a straddling group */

static struct BitMap* draw_bm(void)
{
    return dbuf_ok ? sb[draw]->sb_BitMap : screen->RastPort.BitMap;
}

/* Until Intuition says the old bitmap is no longer shown (it is not drawn into before). */
static void dbuf_wait_safe(void)
{
    if (!safe_pending) {
        return;
    }
    unsigned long t0 = Amiga_Timer_Us();
    while (safe_pending) {
        WaitPort(safe_port);
        while (GetMsg(safe_port)) {
            safe_pending = 0;
        }
    }
    safe_wait_us += Amiga_Timer_Us() - t0;
}

/* Shows buffer i from the next vertical blank. 0: Intuition was busy, nothing changed. */
static int dbuf_swap(int i)
{
    dbuf_wait_safe();
    sb[i]->sb_DBufInfo->dbi_SafeMessage.mn_ReplyPort = safe_port;
    if (!ChangeScreenBuffer(screen, sb[i])) {
        return 0;
    }
    safe_pending = 1;
    front = i;
    return 1;
}

/* Side selection mode (Amiga_Side_*, at the end of the file). */
static int side_on;
/* Video mode (Amiga_Video_*, at the end of the file). */
static int video_on;
static int side_bank = -1;   /* sprite colour bank (registers bank*16 .. +15), -1: none */
static UBYTE side_bank_rgb[16 * 3];
static UBYTE last_rgb[256 * 3]; /* the game's last palette */
static int last_rgb_set;
static void side_sprite_update(void);
static UWORD* side_spr_data; /* chip RAM, the pointer sprites (kept until the screen closes) */
static unsigned long last_changed;
static ULONG display_id;

/* Loading box, drawn straight into the bitplanes while the game starts. */
static int loading_percent = -1; /* -1: not shown */
static const char* loading_text = "";
static int game_palette_set; /* the game set a palette while the box was shown */
static UBYTE game_palette[256 * 3];

/* Pens of the loading palette (load_palette below). */
#define PEN_BACK  0
#define PEN_TEXT  1
#define PEN_FRAME 2
#define PEN_BAR   3
static ULONG palette32[1 + 256 * 3 + 1];
static const char* error_text = "";

const char* Amiga_Screen_Error(void)
{
    return error_text;
}

/*
** Put the pointer in the middle of our screen. The game scrolls the map when the
** pointer sits at an edge, and Intuition leaves it wherever it was (in UAE without
** input grab, the top left corner), which would scroll the start view away.
*/
static void center_pointer(void)
{
    struct MsgPort* port = CreateMsgPort();
    struct IOStdReq* io = port ? (struct IOStdReq*)CreateIORequest(port, sizeof(struct IOStdReq)) : NULL;
    if (io && OpenDevice((CONST_STRPTR) "input.device", 0, (struct IORequest*)io, 0) == 0) {
        struct InputEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.ie_Class = IECLASS_POINTERPOS;
        ev.ie_X = WIDTH / 2;
        ev.ie_Y = HEIGHT / 2;
        io->io_Command = IND_WRITEEVENT;
        io->io_Data = &ev;
        io->io_Length = sizeof(ev);
        DoIO((struct IORequest*)io);
        CloseDevice((struct IORequest*)io);
    }
    if (io) {
        DeleteIORequest((struct IORequest*)io);
    }
    if (port) {
        DeleteMsgPort(port);
    }
}

static long first_mode_error = 0;

/* OpenScreen error of the preferred mode (NTSC Lores) when it failed, otherwise 0. */
long Amiga_Screen_First_Mode_Error(void)
{
    return first_mode_error;
}

static void kalms_init(void);
static long kalms_bplsize; /* 0: the bitplanes are not contiguous */

/* After kalms_init: both buffers with the same contiguous plane layout, or none. */
static void dbuf_open(void)
{
    struct BitMap* bm = screen->RastPort.BitMap;
    dbuf_ok = 0;
    front = draw = 0;
    swap_pending = safe_pending = 0;
    back_stale = 1;
    map_x0 = -1;
    if (!kalms_bplsize || getenv("AMIGA_DBUF_OFF")) {
        return;
    }
    safe_port = CreateMsgPort();
    straddle_tmp = (UBYTE*)AllocVec(4 * DEPTH * HEIGHT, MEMF_ANY);
    sb[0] = AllocScreenBuffer(screen, NULL, SB_SCREEN_BITMAP);
    sb[1] = AllocScreenBuffer(screen, NULL, 0);
    if (!safe_port || !straddle_tmp || !sb[0] || !sb[1]) {
        return; /* freed by dbuf_close */
    }
    struct BitMap* b1 = sb[1]->sb_BitMap;
    int ok = sb[0]->sb_BitMap == bm && b1->BytesPerRow == bm->BytesPerRow;
    for (int p = 1; p < DEPTH && ok; p++) {
        ok = b1->Planes[p] == b1->Planes[0] + p * kalms_bplsize;
    }
    if (ok) {
        for (int p = 0; p < DEPTH; p++) {
            memset(b1->Planes[p], 0, kalms_bplsize);
        }
        dbuf_ok = 1;
    }
}

static void dbuf_close(void)
{
    if (dbuf_ok && front != 0) {
        while (!dbuf_swap(0)) {
            WaitTOF();
        }
    }
    if (safe_port) {
        dbuf_wait_safe();
    }
    dbuf_ok = 0;
    front = draw = 0;
    for (int i = 1; i >= 0; i--) {
        if (sb[i]) {
            FreeScreenBuffer(screen, sb[i]);
            sb[i] = NULL;
        }
    }
    if (safe_port) {
        DeleteMsgPort(safe_port);
        safe_port = NULL;
    }
    if (straddle_tmp) {
        FreeVec(straddle_tmp);
        straddle_tmp = NULL;
    }
}

int Amiga_Screen_Open(int width, int height)
{
    ULONG screen_err = 0;

    if (screen) {
        return 1;
    }
    WIDTH = width;
    HEIGHT = height;
    view_y = 0;
    view_h = height;
    int lores = width <= 320;
    y_scale = lores ? 1 : 2;

    /* AGA is off until SetPatch or this call turns it on. */
    SetChipRev(SETCHIPREV_BEST);
    if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) {
        error_text = "no AGA chipset";
        return 0;
    }

    /*
    ** Lores (DOS game), 200 rows: NTSC first, since 200 rows fill an NTSC screen. Without the
    ** NTSC monitor (a PAL machine without DEVS:Monitors/NTSC) the default monitor is used,
    ** which on PAL shows 200 of 256 rows. 256 rows: PAL, then the default monitor.
    */
    static const ULONG ntsc_modes[] = {NTSC_MONITOR_ID | LORES_KEY, DEFAULT_MONITOR_ID | LORES_KEY};
    static const ULONG pal_modes[] = {PAL_MONITOR_ID | LORES_KEY, DEFAULT_MONITOR_ID | LORES_KEY};
    static const ULONG hires_modes[] = {PAL_MONITOR_ID | HIRES_KEY};
    const ULONG* modes = !lores ? hires_modes : (height > 200 ? pal_modes : ntsc_modes);
    int mode_count = lores ? 2 : 1;
    for (int m = 0; m < mode_count && !screen; m++) {
        display_id = modes[m];
        screen = OpenScreenTags(NULL,
                            SA_ErrorCode, (ULONG)&screen_err,
                            SA_Width, WIDTH,
                            SA_Height, HEIGHT,
                            SA_Depth, DEPTH,
                            SA_DisplayID, display_id,
                            SA_Quiet, TRUE,
                            SA_ShowTitle, FALSE,
                            SA_Type, CUSTOMSCREEN,
                            SA_Exclusive, TRUE,
                            SA_Draggable, FALSE,
                            SA_Interleaved, FALSE,
                            TAG_DONE);
        if (!screen && lores && m == 0) {
            /* NTSC/PAL failed: usually the monitor is not in DEVS:Monitors. Kept for the log. */
            first_mode_error = (long)screen_err;
        }
    }
    if (!screen) {
        error_text = !lores ? "OpenScreenTags failed (PAL Hires 640x256x8)"
                            : (height > 200 ? "OpenScreenTags failed (Lores 320x256x8)" : "OpenScreenTags failed (Lores 320x200x8)");
        return 0;
    }
    if (screen->RastPort.BitMap->Depth < DEPTH) {
        error_text = "screen bitmap has fewer than 8 planes";
        Amiga_Screen_Close();
        return 0;
    }

    window = OpenWindowTags(NULL,
                            WA_CustomScreen, (ULONG)screen,
                            WA_Left, 0,
                            WA_Top, 0,
                            WA_Width, WIDTH,
                            WA_Height, HEIGHT,
                            WA_Backdrop, TRUE,
                            WA_Borderless, TRUE,
                            WA_Activate, TRUE,
                            WA_RMBTrap, TRUE,
                            WA_NoCareRefresh, TRUE,
                            WA_SimpleRefresh, TRUE,
                            WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW,
                            TAG_DONE);
    if (!window) {
        error_text = "OpenWindowTags failed";
        Amiga_Screen_Close();
        return 0;
    }

    blank_pointer = (UWORD*)AllocVec(6 * sizeof(UWORD), MEMF_CHIP | MEMF_CLEAR);
    center_pointer();

    /* Without the copy every frame is converted in full. */
    shadow = (ULONG*)AllocVec(WIDTH * HEIGHT, MEMF_FAST);
    if (!shadow) {
        shadow = (ULONG*)AllocVec(WIDTH * HEIGHT, MEMF_ANY);
    }
    shadow_valid = 0;
    kalms_init();
    dbuf_open();
    if (blank_pointer) {
        SetPointer(window, blank_pointer, 1, 16, 0, 0);
    }

    return 1;
}

void Amiga_Screen_Close(void)
{
    scroll_wait();
    if (window) {
        if (blank_pointer) {
            ClearPointer(window);
        }
        CloseWindow(window);
        window = NULL;
    }
    if (blank_pointer) {
        FreeVec(blank_pointer);
        blank_pointer = NULL;
    }
    if (shadow) {
        FreeVec(shadow);
        shadow = NULL;
    }
    if (screen) {
        dbuf_close();
        CloseScreen(screen);
        screen = NULL;
    }
    if (side_spr_data) {
        FreeVec(side_spr_data); /* the screen and its sprite pointers are gone */
        side_spr_data = NULL;
    }
}

static void load_palette(const unsigned char* rgb)
{
    palette32[0] = (256UL << 16) | 0;
    for (int i = 0; i < 256 * 3; i++) {
        palette32[1 + i] = rgb[i] * 0x01010101UL;
    }
    palette32[1 + 256 * 3] = 0;
    if (side_bank >= 0) {
        /* Side selection: the pointer sprites' colours in their bank (unused by the picture). */
        for (int i = 3; i < 16 * 3; i++) {
            palette32[1 + side_bank * 16 * 3 + i] = side_bank_rgb[i] * 0x01010101UL;
        }
    }
    LoadRGB32(&screen->ViewPort, palette32);
}

void Amiga_Screen_Palette(const unsigned char* rgb)
{
    if (!screen) {
        return;
    }
    memcpy(last_rgb, rgb, sizeof(last_rgb));
    last_rgb_set = 1;
    if (loading_percent >= 0) {
        /* The loading box keeps its own palette; the game's is loaded when it is removed. */
        for (int i = 0; i < 256 * 3; i++) {
            game_palette[i] = rgb[i];
        }
        game_palette_set = 1;
        return;
    }
    load_palette(rgb);
}

#define LOADING_W (WIDTH >= 640 ? 320 : 240)
#define LOADING_H 32
#define LOADING_X ((WIDTH - LOADING_W) / 2)
#define LOADING_Y ((HEIGHT - LOADING_H) / 2)

static void draw_loading(void)
{
    struct RastPort rpd = screen->RastPort; /* the screen font, drawn into the shown buffer */
    struct RastPort* rp = &rpd;
    rpd.BitMap = draw_bm();
    int bar_w = (LOADING_W - 4) * loading_percent / 100;

    SetDrMd(rp, JAM2);
    SetAPen(rp, PEN_BACK);
    RectFill(rp, LOADING_X, LOADING_Y, LOADING_X + LOADING_W - 1, LOADING_Y + LOADING_H - 1);

    /* Text, centred, in the default screen font. */
    int len = 0;
    while (loading_text[len] && len < 60) {
        len++;
    }
    int tw = TextLength(rp, loading_text, len);
    SetAPen(rp, PEN_TEXT);
    SetBPen(rp, PEN_BACK);
    Move(rp, LOADING_X + (LOADING_W - tw) / 2, LOADING_Y + rp->TxBaseline + 2);
    Text(rp, loading_text, len);

    /* Bar with a frame. */
    int by = LOADING_Y + 16;
    SetAPen(rp, PEN_FRAME);
    Move(rp, LOADING_X, by);
    Draw(rp, LOADING_X + LOADING_W - 1, by);
    Draw(rp, LOADING_X + LOADING_W - 1, by + 11);
    Draw(rp, LOADING_X, by + 11);
    Draw(rp, LOADING_X, by);
    if (bar_w > 0) {
        SetAPen(rp, PEN_BAR);
        RectFill(rp, LOADING_X + 2, by + 2, LOADING_X + 2 + bar_w - 1, by + 9);
    }
}

void Amiga_Screen_Loading(int percent, const char* text)
{
    if (!screen) {
        return;
    }
    scroll_wait();
    if (percent < 0) {
        /* Done: back to the game's palette, and the next frame repaints the whole screen. */
        if (loading_percent >= 0) {
            struct RastPort rp = screen->RastPort;
            rp.BitMap = draw_bm();
            SetRast(&rp, 0);
            loading_percent = -1;
            if (game_palette_set) {
                load_palette(game_palette);
            }
        }
        shadow_valid = 0;
        return;
    }
    if (loading_percent < 0) {
        /*
        ** First step: a black screen with black, white, grey and green. While the box is
        ** shown the game's frames are not converted (they would show in these colours).
        */
        static const unsigned char boot_rgb[4 * 3] = {0, 0, 0, 255, 255, 255, 120, 120, 120, 60, 170, 60};
        unsigned char rgb[256 * 3] = {0};
        for (int i = 0; i < 4 * 3; i++) {
            rgb[i] = boot_rgb[i];
        }
        load_palette(rgb);
        struct RastPort rp = screen->RastPort;
        rp.BitMap = draw_bm();
        SetRast(&rp, 0);
        game_palette_set = 0;
        back_stale = 1;
    }
    loading_percent = percent > 100 ? 100 : percent;
    loading_text = text ? text : "";
    draw_loading();
}

/*
** C2P: 32 pixels at a time with the merge method (see amiga/screentest).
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

/*
** Partial C2P. A copy of the last shown image is kept in fast RAM, and only 32-pixel
** groups (one longword per bitplane) that differ from it are converted and written. The
** writes to chip RAM are what costs (56 ms for the whole screen on a Blizzard 1260), and
** usually only a small part of the screen changes between frames.
*/
/* Debug: read the displayed bitplanes back into chunky pixels (WIDTH bytes per row). */
void Amiga_Screen_Read(unsigned char* out)
{
    if (!screen) {
        return;
    }
    struct BitMap* bm = draw_bm();
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            unsigned char c = 0;
            for (int p = 0; p < DEPTH; p++) {
                if (bm->Planes[p][y * bm->BytesPerRow + (x >> 3)] & (0x80 >> (x & 7))) {
                    c |= 1 << p;
                }
            }
            out[y * WIDTH + x] = c;
        }
    }
}

/* The C version (AMIGA_C2P=c, or when the bitplanes are not contiguous). */
static void show_c(const unsigned char* src, int pitch)
{
    struct BitMap* bm = draw_bm();
    PLANEPTR* planes = bm->Planes;
    int bpr = bm->BytesPerRow;
    int full = !shadow_valid || !shadow;
    unsigned long changed = 0;
    scroll_wait();

    for (int y = 0; y < view_h; y++) {
        const ULONG* s = (const ULONG*)(src + y * pitch);
        ULONG* old = shadow ? shadow + y * (WIDTH / 4) : NULL;
        int row = screen_row(y) * bpr;
        ULONG* p0 = (ULONG*)(planes[plane_of_long[0]] + row);
        ULONG* p1 = (ULONG*)(planes[plane_of_long[1]] + row);
        ULONG* p2 = (ULONG*)(planes[plane_of_long[2]] + row);
        ULONG* p3 = (ULONG*)(planes[plane_of_long[3]] + row);
        ULONG* p4 = (ULONG*)(planes[plane_of_long[4]] + row);
        ULONG* p5 = (ULONG*)(planes[plane_of_long[5]] + row);
        ULONG* p6 = (ULONG*)(planes[plane_of_long[6]] + row);
        ULONG* p7 = (ULONG*)(planes[plane_of_long[7]] + row);
        for (int x = 0; x < WIDTH / 32; x++, s += 8) {
            ULONG d0 = s[0], d1 = s[1], d2 = s[2], d3 = s[3];
            ULONG d4 = s[4], d5 = s[5], d6 = s[6], d7 = s[7];

            if (old) {
                ULONG* o = old + x * 8;
                if (!full && o[0] == d0 && o[1] == d1 && o[2] == d2 && o[3] == d3 && o[4] == d4 && o[5] == d5
                    && o[6] == d6 && o[7] == d7) {
                    continue;
                }
                o[0] = d0;
                o[1] = d1;
                o[2] = d2;
                o[3] = d3;
                o[4] = d4;
                o[5] = d5;
                o[6] = d6;
                o[7] = d7;
            }
            changed++;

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

            p0[x] = d0;
            p1[x] = d1;
            p2[x] = d2;
            p3[x] = d3;
            p4[x] = d4;
            p5[x] = d5;
            p6[x] = d6;
            p7[x] = d7;
        }
    }
    shadow_valid = 1;
    scroll_forced = 0;
    last_changed = changed;
}

/*
** Kalms' c2p_rect (common/kalmsc2p, public domain): the same merge steps, but with
** the chip RAM writes spread between the calculations, so the 68060 keeps working while
** the slow chip bus takes them. Needs contiguous bitplanes (plane n at plane 0 + n *
** bplsize), which is checked when the screen opens.
*/
/* kalmsc2p/c2p_rect.s, changed to take its arguments on the stack. */
extern void c2p_rect(const void* chunky,
                     void* bitplanes,
                     long x,
                     long y,
                     long width,
                     long height,
                     long chunky_rowmod,
                     long bpl_rowmod,
                     long bplsize);

static int use_kalms;
static ULONG* row_mask;    /* changed 32-pixel groups per row (at most 32 groups) */

static void kalms_init(void)
{
    struct BitMap* bm = screen->RastPort.BitMap;
    long size = (long)(bm->Planes[1] - bm->Planes[0]);
    kalms_bplsize = 0;
    if (size > 0 && WIDTH / 32 <= 32) {
        int ok = 1;
        for (int p = 1; p < DEPTH; p++) {
            if (bm->Planes[p] != bm->Planes[0] + p * size) {
                ok = 0;
            }
        }
        if (ok) {
            kalms_bplsize = size;
        }
    }
    const char* env = getenv("AMIGA_C2P");
    use_kalms = kalms_bplsize != 0 && !(env && (env[0] == 'c' || env[0] == 'C'));
    if (!row_mask) {
        row_mask = (ULONG*)AllocVec(sizeof(ULONG) * HEIGHT, MEMF_ANY);
    }
    if (!row_mask) {
        use_kalms = 0;
    }
}

/*
** Map scrolling (Amiga_Screen_Scroll): the game moves the map in its chunky page and
** redraws only the new edges; here the same move is made with the blitter, from the shown
** buffer into the hidden one, and in the shadow copy with memmove, so the partial C2P only
** converts the edges (and what moved on the map) instead of the whole map. Show then
** converts the rest into the hidden buffer and shows it (see sb[] at the top): the blit
** never touches the shown picture, which flickered when the map was moved in place.
**
** The 8 bitplanes lie one after the other in chip RAM (Kalms' layout), so one blit moves
** them all, as one picture 8 screens tall (AGA's BLTSIZV/BLTSIZH, up to 32768 rows). The
** CPU only starts it and goes on with the frame; Show compares while it runs and waits for
** it before converting. (A chain of 8 blits, one per plane, from QBlit's interrupt went
** wrong now and then in FS-UAE: some later planes ended up wrong.)
**
** Only the map columns that the C2P will not convert anyway are blitted. What the blit
** leaves undefined is converted again from chunky (scroll_force):
** - every row outside the moved rows: between two planes the blit runs through the rows
**   above and below the map (the tab row at the top, the exposed rows);
** - the exposed columns, rounded out to 32-pixel groups. With a shift the blit starts one
**   word inside them, since the first word written per row takes bits left over from the
**   row before: ascending (shift right) when the picture moves right, descending (shift
**   left, the rightmost word first) when it moves left.
** The shadow keeps its old bytes there, and those groups are converted whatever they hold.
*/
#define custom_hw (*(volatile struct Custom*)0xdff000)

static int scroll_busy;              /* a scroll blit was started and not waited for */
static unsigned long scroll_count, scroll_fallbacks, scroll_wait_us;

/* Waits until a started scroll blit is done (normally it already is). */
static void scroll_wait(void)
{
    if (scroll_busy) {
        unsigned long t0 = Amiga_Timer_Us();
        WaitBlit();
        scroll_busy = 0;
        scroll_wait_us += Amiga_Timer_Us() - t0;
    }
}

static void scroll_force_groups(int y0, int y1, int x0, int x1)
{
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    int g0 = x0 / 32, g1 = (x1 + 31) / 32;
    ULONG m = 0;
    for (int g = g0; g < g1 && g < 32; g++) {
        m |= 1UL << g;
    }
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < view_h; y++) {
        scroll_force[y] |= m;
    }
    scroll_forced = 1;
}

/* The map columns: which groups are written into both buffers. */
static void scroll_set_map(int x0, int x1)
{
    if (x0 == map_x0 && x1 == map_x1) {
        return;
    }
    map_x0 = x0;
    map_x1 = x1;
    dual_mask = straddle_mask = 0;
    for (int g = 0; g < WIDTH / 32; g++) {
        int a = g * 32, b = a + 32;
        if (a < x0 || b > x1) {
            dual_mask |= 1UL << g;
            if (b > x0 && a < x1) {
                straddle_mask |= 1UL << g;
            }
        }
    }
    back_stale = 1;
}

void Amiga_Screen_Scroll(int dx, int dy, int x, int y, int w, int h)
{
    static int off = -1;
    if (off < 0) {
        off = getenv("AMIGA_SCROLL_BLIT") && getenv("AMIGA_SCROLL_BLIT")[0] == '0';
    }
    if (dx == 0 && dy == 0) {
        return;
    }
    if (!screen || off || side_on || !use_kalms || !dbuf_ok || !shadow || !shadow_valid) {
        return;
    }
    if (!scroll_force) {
        scroll_force = (ULONG*)AllocVec(sizeof(ULONG) * HEIGHT, MEMF_ANY | MEMF_CLEAR);
    }
    struct BitMap* bm = sb[front]->sb_BitMap;
    int bpr = bm->BytesPerRow;
    int plane_rows = (int)(kalms_bplsize / bpr);
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int hh = h - ady;

    /* Words blitted (kw0 .. kw1, the rest is converted) and the first one written (bw0 .. bw1). */
    int s = adx & 15, q = adx >> 4;
    int desc = dx < 0;
    int kw0 = x / 16, kw1 = (x + w) / 16;
    if (dx > 0) {
        kw0 = ((x + dx + 31) & ~31) / 16;
    } else if (dx < 0) {
        kw1 = ((x + w - adx) & ~31) / 16;
    }
    int bw0 = kw0 - (dx > 0 && s ? 1 : 0), bw1 = kw1 + (dx < 0 && s ? 1 : 0);
    int nw = bw1 - bw0;
    if (!scroll_force || y_scale != 1 || (x & 15) || (w & 15) || adx >= w || ady >= h || y < 0 || y + h > view_h
        || view_y != 0 || view_h != HEIGHT || kw1 <= kw0 || swap_pending || scroll_forced || kalms_bplsize % bpr
        || (long)(DEPTH - 1) * plane_rows + hh > 32767) {
        /*
        ** Not possible (or a second move before the last one was shown): nothing is moved,
        ** and the partial C2P finds the changes by comparing, as without the blit.
        */
        scroll_fallbacks++;
        return;
    }
    scroll_wait();
    dbuf_wait_safe(); /* the hidden buffer may still be on the screen until this vertical blank */
    scroll_set_map(x, x + w);

    /* Shadow: the same move, byte for byte. */
    int ww = w - adx;
    int sy = y + (dy < 0 ? ady : 0), ty = y + (dy > 0 ? dy : 0);
    int sx = x + (dx < 0 ? adx : 0), tx = x + (dx > 0 ? dx : 0);
    UBYTE* sh = (UBYTE*)shadow;
    if (dy > 0) {
        for (int r = hh - 1; r >= 0; r--) {
            memmove(sh + (ty + r) * WIDTH + tx, sh + (sy + r) * WIDTH + sx, ww);
        }
    } else {
        for (int r = 0; r < hh; r++) {
            memmove(sh + (ty + r) * WIDTH + tx, sh + (sy + r) * WIDTH + sx, ww);
        }
    }

    /*
    ** Source word = target word + wofs, shifted by s: right (ascending) for a move to the
    ** right, left (descending) for a move to the left.
    */
    int wofs = dx > 0 ? -q : q;
    long rows = (long)(DEPTH - 1) * plane_rows + hh; /* plane 0 first moved row to plane 7 last */
    long last_row = desc ? rows - 1 : 0;
    int last_word = desc ? nw - 1 : 0;
    UBYTE* src = (UBYTE*)bm->Planes[0] + ((long)sy + last_row) * bpr + (bw0 + last_word + wofs) * 2;
    UBYTE* dst = (UBYTE*)sb[front ^ 1]->sb_BitMap->Planes[0] + ((long)ty + last_row) * bpr + (bw0 + last_word) * 2;

    /* Converted again: the rows outside the moved ones, the exposed columns. */
    scroll_force_groups(0, ty, x, x + w);
    scroll_force_groups(ty + hh, view_h, x, x + w);
    scroll_force_groups(ty, ty + hh, x, kw0 * 16);
    scroll_force_groups(ty, ty + hh, kw1 * 16, x + w);
    if (back_stale) {
        /* The groups outside the map, from the screen's top to its bottom. */
        for (int r = 0; r < view_h; r++) {
            scroll_force[r] |= dual_mask;
        }
        back_stale = 0;
    }

    OwnBlitter();
    WaitBlit();
    custom_hw.bltcon0 = (UWORD)((s << 12) | 0x0900 | 0xf0); /* USEA, USED, D = A */
    custom_hw.bltcon1 = desc ? 2 : 0;
    custom_hw.bltafwm = 0xffff;
    custom_hw.bltalwm = 0xffff;
    custom_hw.bltamod = (UWORD)(bpr - nw * 2);
    custom_hw.bltdmod = (UWORD)(bpr - nw * 2);
    custom_hw.bltapt = (APTR)src;
    custom_hw.bltdpt = (APTR)dst;
    custom_hw.bltsizv = (UWORD)rows;
    custom_hw.bltsizh = (UWORD)nw; /* starts the blit */
    DisownBlitter(); /* the next blitter user waits for this blit first */
    scroll_busy = 1;
    scroll_count++;
    draw = front ^ 1;
    swap_pending = 1;
}

void Amiga_Screen_Scroll_Stats(unsigned long* blits, unsigned long* fallbacks, unsigned long* wait_us, unsigned long* safe_us)
{
    *safe_us = safe_wait_us;
    *blits = scroll_count;
    *fallbacks = scroll_fallbacks;
    *wait_us = scroll_wait_us;
}

/*
** The groups x .. x1 of rows y0 .. y1 also into the buffer not drawn into. While a scroll
** waits to be shown that one is on the screen, and a group partly on the map gets only its
** words outside the map (the map there shows the picture before the move until the swap).
*/
static void dual_write(const unsigned char* src, int pitch, int y0, int y1, ULONG mask)
{
    struct BitMap* ob = sb[draw ^ 1]->sb_BitMap;
    int bpr = ob->BytesPerRow;
    int groups = WIDTH / 32;
    UBYTE* plane0 = (UBYTE*)ob->Planes[0];
    ULONG whole = swap_pending ? mask & ~straddle_mask : mask;
    for (int x = 0; x < groups;) {
        if (!(whole & (1UL << x))) {
            x++;
            continue;
        }
        int x1 = x;
        while (x1 < groups && (whole & (1UL << x1))) {
            x1++;
        }
        c2p_rect(src, plane0, x * 32, y0, (x1 - x) * 32, y1 - y0, pitch, bpr, kalms_bplsize);
        x = x1;
    }
    ULONG part = swap_pending ? mask & straddle_mask : 0;
    for (int g = 0; g < groups && part; g++) {
        if (!(part & (1UL << g))) {
            continue;
        }
        part &= ~(1UL << g);
        /* Into a 32-pixel planar column (4 bytes per row), then the outside words. */
        int n = y1 - y0;
        c2p_rect(src, straddle_tmp - g * 4 - (long)y0 * 4, g * 32, y0, 32, n, pitch, 4, 4L * n);
        for (int half = 0; half < 2; half++) {
            int wx = g * 32 + half * 16;
            if (wx >= map_x0 && wx + 16 <= map_x1) {
                continue;
            }
            for (int p = 0; p < DEPTH; p++) {
                const UWORD* t = (const UWORD*)(straddle_tmp + (long)p * 4 * n) + half;
                UWORD* d = (UWORD*)(plane0 + (long)p * kalms_bplsize + (long)y0 * bpr + wx / 8);
                for (int r = 0; r < n; r++) {
                    *d = t[r * 2];
                    d = (UWORD*)((UBYTE*)d + bpr);
                }
            }
        }
    }
}

static void show_kalms(const unsigned char* src, int pitch)
{
    struct BitMap* bm = draw_bm();
    int bpr = bm->BytesPerRow;
    int groups = WIDTH / 32;
    ULONG all = groups == 32 ? 0xffffffffUL : ((1UL << groups) - 1);
    int full = !shadow_valid || !shadow;
    int dual = dbuf_ok && !full && !back_stale && map_x0 >= 0;
    unsigned long changed = 0;

    /* Pass 1 (fast RAM only, while a scroll blit runs): which groups changed, per row. */
    for (int y = 0; y < view_h; y++) {
        const ULONG* s = (const ULONG*)(src + y * pitch);
        ULONG mask = 0;
        if (full || !shadow) {
            mask = all;
            if (shadow) {
                memcpy(shadow + y * (WIDTH / 4), s, WIDTH);
            }
        } else {
            ULONG* o = shadow + y * (WIDTH / 4);
            for (int x = 0; x < groups; x++, s += 8, o += 8) {
                if (o[0] != s[0] || o[1] != s[1] || o[2] != s[2] || o[3] != s[3] || o[4] != s[4] || o[5] != s[5]
                    || o[6] != s[6] || o[7] != s[7]) {
                    memcpy(o, s, 32);
                    mask |= 1UL << x;
                }
            }
            if (scroll_forced && scroll_force[y]) {
                /* Groups the scroll blit left undefined: converted again from chunky. */
                ULONG f = scroll_force[y] & ~mask & all;
                for (int x = 0; x < groups; x++) {
                    if (f & (1UL << x)) {
                        memcpy(shadow + y * (WIDTH / 4) + x * 8, src + y * pitch + x * 32, 32);
                    }
                }
                mask |= f;
            }
        }
        if (scroll_forced) {
            scroll_force[y] = 0;
        }
        row_mask[y] = mask;
    }
    scroll_wait();

    /* Pass 2: rows with the same mask form bands. */
    for (int y0 = 0; y0 < view_h;) {
        ULONG mask = row_mask[y0];
        int y1 = y0 + 1;
        while (y1 < view_h && row_mask[y1] == mask) {
            y1++;
        }
        if (mask) {
            /* Bitplane 0 placed so that chunky row y lands on its screen row. */
            UBYTE* plane0 = (UBYTE*)bm->Planes[0] + (long)(screen_row(y0) - y0) * bpr;
            for (int x = 0; x < groups;) {
                if (!(mask & (1UL << x))) {
                    x++;
                    continue;
                }
                int x1 = x;
                while (x1 < groups && (mask & (1UL << x1))) {
                    x1++;
                }
                c2p_rect(src, plane0, x * 32, y0, (x1 - x) * 32, y1 - y0, pitch, bpr, kalms_bplsize);
                changed += (unsigned long)(x1 - x) * (y1 - y0);
                x = x1;
            }
            if (dual && (mask & dual_mask)) {
                dual_write(src, pitch, y0, y1, mask & dual_mask);
            }
        }
        y0 = y1;
    }
    if (dbuf_ok && changed && !dual) {
        back_stale = 1; /* the other buffer did not get these */
    }
    shadow_valid = 1;
    scroll_forced = 0;
    last_changed = changed;
    if (swap_pending) {
        if (dbuf_swap(draw)) {
            swap_pending = 0;
        }
        /* else Intuition was busy: tried again after the next frame, which also goes here */
    }
}

void Amiga_Screen_Show(const unsigned char* src, int pitch)
{
    if (!screen || side_on || video_on) {
        scroll_wait();
        return; /* side selection and videos draw into their own buffers */
    }
    if (loading_percent >= 0) {
        /* The loading box is shown (see Amiga_Screen_Loading). */
        scroll_wait();
        last_changed = 0;
        return;
    }
    if (use_kalms) {
        /* waits for a scroll blit after comparing */
        show_kalms(src, pitch);
    } else {
        show_c(src, pitch);
    }
}

/*
** Precomputed planar pictures (the side-selection noise): converted once, then copied
** straight into the bitplanes, with no C2P per frame.
*/
long Amiga_Screen_Planar_Size(int width, int rows)
{
    return (long)width / 8 * DEPTH * rows;
}

void Amiga_Screen_To_Planar(const unsigned char* chunky, int pitch, int width, int rows, void* planar)
{
    /* Plane p at planar + p * (width / 8 * rows); c2p_rect works on any memory. */
    c2p_rect(chunky, planar, 0, 0, width, rows, pitch, width / 8, (long)width / 8 * rows);
}

/*
** The software pointer's last rectangle (picture rows), so Put_Planar can leave it alone:
** the pointer is only drawn by Amiga_Screen_Show, and a frame copied over it would make
** it flicker until the next Show.
*/
static int cursor_x, cursor_y, cursor_w, cursor_h;

void Amiga_Screen_Set_Cursor(int x, int y, int w, int h)
{
    cursor_x = x;
    cursor_y = y;
    cursor_w = w;
    cursor_h = h;
}

int Amiga_Screen_Put_Planar(const void* planar, const unsigned char* chunky, int pitch, int y, int rows)
{
    scroll_wait();
    if (!screen || side_on || loading_percent >= 0 || y < 0 || rows <= 0 || y + rows > view_h) {
        return 0;
    }
    struct BitMap* bm = draw_bm();
    int bpr = bm->BytesPerRow;
    int line = WIDTH / 8;
    back_stale = 1;
    long plane_size = (long)line * rows;
    const UBYTE* src = (const UBYTE*)planar;

    /*
    ** Rows with the pointer keep its bytes: there the bitplanes and the shadow keep the
    ** previous frame with the pointer, and the next Show converts that part from chunky
    ** with the pointer drawn in. The noise under the pointer is at most one frame late.
    */
    int skip0 = 0, skip1 = 0, cy0 = 0, cy1 = 0;
    if (cursor_w > 0 && cursor_h > 0 && shadow && shadow_valid) {
        skip0 = cursor_x / 8;
        skip1 = (cursor_x + cursor_w + 7) / 8;
        skip0 = skip0 < 0 ? 0 : skip0;
        skip1 = skip1 > line ? line : skip1;
        cy0 = cursor_y - y;
        cy1 = cy0 + cursor_h;
        cy0 = cy0 < 0 ? 0 : cy0;
        cy1 = cy1 > rows ? rows : cy1;
        if (skip0 >= skip1 || cy0 >= cy1) {
            cy0 = cy1 = 0;
        }
    }
    for (int p = 0; p < DEPTH; p++, src += plane_size) {
        UBYTE* dst = (UBYTE*)bm->Planes[p] + (long)screen_row(y) * bpr;
        if (bpr == line && cy0 == cy1) {
            CopyMem((APTR)src, dst, plane_size);
        } else {
            for (int r = 0; r < rows; r++) {
                const UBYTE* s = src + r * line;
                UBYTE* d = dst + r * bpr;
                if (r >= cy0 && r < cy1) {
                    if (skip0 > 0) {
                        CopyMem((APTR)s, d, skip0);
                    }
                    if (skip1 < line) {
                        CopyMem((APTR)(s + skip1), d + skip1, line - skip1);
                    }
                } else {
                    CopyMem((APTR)s, d, line);
                }
            }
        }
    }
    /* The copy of the shown image follows, so the next frame converts only what differs. */
    if (shadow && shadow_valid) {
        for (int r = 0; r < rows; r++) {
            unsigned char* sh = (unsigned char*)(shadow + (y + r) * (WIDTH / 4));
            const unsigned char* c = chunky + r * pitch;
            if (r >= cy0 && r < cy1) {
                memcpy(sh, c, skip0 * 8);
                memcpy(sh + skip1 * 8, c + skip1 * 8, WIDTH - skip1 * 8);
            } else {
                memcpy(sh, c, WIDTH);
            }
        }
    }
    return 1;
}

const char* Amiga_Screen_C2P_Name(void)
{
    return use_kalms ? "Kalms c2p_rect" : (kalms_bplsize ? "C merge (AMIGA_C2P=c)" : "C merge (bitplanes not contiguous)");
}

/*
** Debug: AMIGA_C2P_BENCH=1 converts a whole random screen 20 times with each C2P, logs
** the time per screen, and checks that both give the same bitplanes. Returns 0 if they
** differ.
*/
int Amiga_Screen_C2P_Bench(void (*log)(const char* text))
{
    scroll_wait();
    char line[160];
    if (!screen || !shadow) {
        return 1;
    }
    int pitch = WIDTH;
    unsigned char* chunky = (unsigned char*)AllocVec(WIDTH * HEIGHT, MEMF_FAST);
    unsigned char* a = (unsigned char*)AllocVec(WIDTH * HEIGHT, MEMF_ANY);
    unsigned char* b = (unsigned char*)AllocVec(WIDTH * HEIGHT, MEMF_ANY);
    if (!chunky || !a || !b) {
        log("C2P bench: no memory");
        if (chunky) FreeVec(chunky);
        if (a) FreeVec(a);
        if (b) FreeVec(b);
        return 1;
    }
    ULONG seed = 12345;
    for (int i = 0; i < WIDTH * HEIGHT; i++) {
        seed = seed * 1103515245 + 12345;
        chunky[i] = (unsigned char)(seed >> 16);
    }
    int saved_h = view_h, saved_y = view_y;
    view_h = HEIGHT;
    view_y = 0;

    unsigned long t_c = 0, t_k = 0;
    const int runs = 20;
    unsigned long t0 = Amiga_Timer_Us();
    for (int r = 0; r < runs; r++) {
        shadow_valid = 0;
        show_c(chunky, pitch);
    }
    t_c = Amiga_Timer_Us() - t0;
    Amiga_Screen_Read(a);
    for (int p = 0; p < DEPTH; p++) {
        struct BitMap* bm = draw_bm();
        memset(bm->Planes[p], 0, (size_t)bm->BytesPerRow * HEIGHT);
    }
    int same = -1;
    if (kalms_bplsize) {
        t0 = Amiga_Timer_Us();
        for (int r = 0; r < runs; r++) {
            shadow_valid = 0;
            show_kalms(chunky, pitch);
        }
        t_k = Amiga_Timer_Us() - t0;
        Amiga_Screen_Read(b);
        same = memcmp(a, b, WIDTH * HEIGHT) == 0 && memcmp(a, chunky, WIDTH * HEIGHT) == 0;
    }
    sprintf(line,
            "C2P bench %dx%d, whole screen: C merge %lu.%02lu ms, Kalms c2p_rect %lu.%02lu ms, %s",
            WIDTH,
            HEIGHT,
            t_c / runs / 1000,
            t_c / runs % 1000 / 10,
            t_k / runs / 1000,
            t_k / runs % 1000 / 10,
            same < 0 ? "Kalms not usable (bitplanes not contiguous)" : (same ? "same bitplanes" : "BITPLANES DIFFER"));
    log(line);

    view_h = saved_h;
    view_y = saved_y;
    shadow_valid = 0;
    FreeVec(chunky);
    FreeVec(a);
    FreeVec(b);
    return same != 0;
}

/*
** Menus and full-screen pictures are 200 rows, shown in the middle of the 256-row screen
** with black rows above and below. The display window stays 256 rows: shrinking it meant
** changing Intuition's viewport behind its back, and Intuition put the screen's own size
** back whenever it remade the display (on the A1200 the window then ran on too far).
*/
static void set_view(int h)
{
    scroll_wait();
    int y = (HEIGHT - h) / 2;
    if (h == view_h && y == view_y) {
        return;
    }
    view_h = h;
    view_y = y;
    shadow_valid = 0;
    if (screen) {
        /* Black borders; the picture itself is converted in full on the next frame. */
        struct BitMap* bm = draw_bm();
        for (int p = 0; p < DEPTH; p++) {
            memset(bm->Planes[p], 0, (size_t)bm->BytesPerRow * HEIGHT);
        }
    }
}

void Amiga_Screen_Set_View(int rows)
{
    if (WIDTH > 320) {
        return; /* Only the DOS (Lores) game has 320x200 menus on a taller screen. */
    }
    set_view(rows <= 0 || rows > HEIGHT ? HEIGHT : rows);
}

int Amiga_Screen_View_Y(void)
{
    return view_y;
}

int Amiga_Screen_Shadow_Valid(void)
{
    return screen && shadow && shadow_valid && loading_percent < 0;
}

int Amiga_Screen_View_H(void)
{
    return view_h;
}

unsigned long Amiga_Screen_Changed_Groups(void)
{
    return last_changed;
}

unsigned long Amiga_Screen_Groups(void)
{
    return (unsigned long)(WIDTH / 32) * view_h;
}

int Amiga_Screen_Y_Scale(void)
{
    return y_scale;
}

unsigned long Amiga_Screen_Display_ID(void)
{
    return display_id;
}

void Amiga_Screen_Mouse(int* x, int* y)
{
    int mx = screen ? screen->MouseX : 0;
    int my = screen ? screen->MouseY : 0;
    *x = mx < 0 ? 0 : (mx >= WIDTH ? WIDTH - 1 : mx);
    *y = picture_row(my);
}

int Amiga_Screen_Event(struct AmigaEvent* ev)
{
    struct IntuiMessage* msg;

    if (!window) {
        return 0;
    }
    while ((msg = (struct IntuiMessage*)GetMsg(window->UserPort)) != NULL) {
        ULONG cls = msg->Class;
        UWORD code = msg->Code;
        UWORD qual = msg->Qualifier;
        int x = msg->MouseX;
        int y = msg->MouseY;
        ReplyMsg((struct Message*)msg);

        ev->x = x < 0 ? 0 : (x >= WIDTH ? WIDTH - 1 : x);
        ev->y = picture_row(y);

        switch (cls) {
        case IDCMP_RAWKEY:
            if (qual & IEQUALIFIER_REPEAT) {
                continue;
            }
            ev->type = AMIGA_EVENT_KEY;
            ev->code = code & 0x7f;
            ev->up = (code & IECODE_UP_PREFIX) ? 1 : 0;
            return 1;
        case IDCMP_MOUSEBUTTONS:
            ev->type = AMIGA_EVENT_BUTTON;
            ev->up = (code & IECODE_UP_PREFIX) ? 1 : 0;
            switch (code & ~IECODE_UP_PREFIX) {
            case IECODE_LBUTTON:
                ev->code = 0;
                break;
            case IECODE_RBUTTON:
                ev->code = 1;
                break;
            case IECODE_MBUTTON:
                ev->code = 2;
                break;
            default:
                continue;
            }
            return 1;
        case IDCMP_ACTIVEWINDOW:
        case IDCMP_INACTIVEWINDOW:
            ev->type = AMIGA_EVENT_FOCUS;
            ev->code = 0;
            ev->up = cls == IDCMP_INACTIVEWINDOW;
            return 1;
        default:
            break;
        }
    }
    return 0;
}

void Amiga_Screen_Wait_VBlank(void)
{
    WaitTOF();
}

/*
** Waiting between game ticks: the main task sleeps in Wait() until the vertical blank
** (a VERTB interrupt server that only signals it) or until the next game tick is due (a
** timer.device request). The game logic itself stays in the main task.
*/
static struct Interrupt vbl_interrupt;
static struct Task* vbl_task;
static ULONG vbl_mask;
static BYTE vbl_bit = -1;
static struct MsgPort* tick_port;
static struct timerequest* tick_request;
static int tick_pending;
static int sync_state; /* 0: not opened, 1: open, -1: failed (WaitTOF and timed sleeps) */

/* Called by exec in the VERTB interrupt; returns 0 (Z set) so the chain goes on. */
static int vbl_server(void)
{
    side_sprite_update();
    Signal(vbl_task, vbl_mask);
    return 0;
}

static void sync_close(void)
{
    if (sync_state > 0) {
        RemIntServer(INTB_VERTB, &vbl_interrupt);
        if (tick_pending) {
            AbortIO((struct IORequest*)tick_request);
            WaitIO((struct IORequest*)tick_request);
            tick_pending = 0;
        }
        CloseDevice((struct IORequest*)tick_request);
    }
    if (tick_request) {
        DeleteIORequest((struct IORequest*)tick_request);
        tick_request = NULL;
    }
    if (tick_port) {
        DeleteMsgPort(tick_port);
        tick_port = NULL;
    }
    if (vbl_bit >= 0) {
        FreeSignal(vbl_bit);
        vbl_bit = -1;
    }
    sync_state = 0;
}

static int sync_open(void)
{
    if (sync_state) {
        return sync_state > 0;
    }
    sync_state = -1;
    atexit(sync_close);
    if ((vbl_bit = AllocSignal(-1)) < 0 || !(tick_port = CreateMsgPort())
        || !(tick_request = (struct timerequest*)CreateIORequest(tick_port, sizeof(struct timerequest)))
        || OpenDevice((STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest*)tick_request, 0)) {
        return 0;
    }
    vbl_task = FindTask(NULL);
    vbl_mask = 1UL << vbl_bit;
    vbl_interrupt.is_Node.ln_Type = NT_INTERRUPT;
    vbl_interrupt.is_Node.ln_Pri = 0;
    vbl_interrupt.is_Node.ln_Name = (char*)"vanillatd vblank";
    vbl_interrupt.is_Data = NULL;
    vbl_interrupt.is_Code = (void (*)(void))vbl_server;
    AddIntServer(INTB_VERTB, &vbl_interrupt);
    sync_state = 1;
    return 1;
}

void Amiga_Sync_Cancel(void)
{
    if (tick_pending) {
        AbortIO((struct IORequest*)tick_request);
        WaitIO((struct IORequest*)tick_request);
        tick_pending = 0;
    }
    if (tick_port) {
        SetSignal(0, 1UL << tick_port->mp_SigBit);
    }
}

unsigned Amiga_Sync_Wait(long long tick_us)
{
    if (tick_us <= 0) {
        Amiga_Sync_Cancel();
        return AMIGA_SYNC_TICK;
    }
    if (!sync_open()) {
        /* No signals: a vertical blank, or the tick if it comes first (whole sleeps). */
        if (tick_us < 20000) {
            Amiga_Sleep_Us((unsigned long)tick_us);
            return AMIGA_SYNC_TICK;
        }
        WaitTOF();
        return AMIGA_SYNC_VBLANK;
    }
    if (!tick_pending) {
        tick_request->tr_node.io_Command = TR_ADDREQUEST;
        tick_request->tr_time.tv_secs = (ULONG)(tick_us / 1000000);
        tick_request->tr_time.tv_micro = (ULONG)(tick_us % 1000000);
        SetSignal(0, 1UL << tick_port->mp_SigBit);
        SendIO((struct IORequest*)tick_request);
        tick_pending = 1;
    }
    ULONG sigs = Wait(vbl_mask | (1UL << tick_port->mp_SigBit));
    unsigned flags = 0;
    if (tick_pending && CheckIO((struct IORequest*)tick_request)) {
        WaitIO((struct IORequest*)tick_request);
        tick_pending = 0;
        flags |= AMIGA_SYNC_TICK;
    }
    if (sigs & vbl_mask) {
        flags |= AMIGA_SYNC_VBLANK;
    }
    return flags;
}

int Amiga_Sync_VBlank_Passed(void)
{
    if (!sync_open()) {
        return 1;
    }
    return (SetSignal(0, vbl_mask) & vbl_mask) != 0;
}

void Amiga_Sync_Wait_VBlank(void)
{
    if (!sync_open()) {
        WaitTOF();
        return;
    }
    SetSignal(0, vbl_mask);
    Wait(vbl_mask);
}

int Amiga_Screen_FMode(void)
{
    struct View* view = GfxBase->ActiView;
    struct cprlist* cl;

    if (!screen || !view || !(cl = view->LOFCprList) || !cl->start) {
        return -1;
    }
    /* Copper MOVE: register offset (even), then value. FMODE is $1FC. */
    for (int i = 0; i + 1 < cl->MaxCount * 2; i += 2) {
        if (cl->start[i] == 0x01fc) {
            return cl->start[i + 1];
        }
        if (cl->start[i] == 0xffff && cl->start[i + 1] == 0xfffe) {
            break;
        }
    }
    return -1;
}

unsigned long Amiga_Screen_Plane(int i)
{
    return screen ? (unsigned long)draw_bm()->Planes[i] : 0;
}

int Amiga_Screen_Bytes_Per_Row(void)
{
    return screen ? draw_bm()->BytesPerRow : 0;
}

struct Device* AmigaTimerBase;
static struct timerequest timer_request;

unsigned long long Amiga_Timer_Us64(void)
{
    struct EClockVal ev;
    static int failed;

    if (!AmigaTimerBase) {
        if (failed || OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest*)&timer_request, 0)) {
            failed = 1;
            return 0;
        }
        AmigaTimerBase = timer_request.tr_node.io_Device;
    }
    ULONG freq = ReadEClock(&ev);
    unsigned long long ticks = ((unsigned long long)ev.ev_hi << 32) | ev.ev_lo;
    /* Split so the product cannot overflow: E-clock ticks reach 2^64 / 10^6 after ~830 years. */
    return ticks / freq * 1000000ULL + ticks % freq * 1000000ULL / freq;
}

unsigned long Amiga_Timer_Us(void)
{
    return (unsigned long)Amiga_Timer_Us64();
}

/*
** Sleeping with timer.device (UNIT_MICROHZ). libnix's usleep goes through Delay(), whole
** 20 ms ticks, so the game noticed its 66.7 ms frame timer late and ran at 12.5 instead
** of 15 ticks per second.
*/
static struct MsgPort* sleep_port;
static struct timerequest* sleep_request;
static int sleep_open; /* 1: open, -1: failed */

static void sleep_close(void)
{
    if (sleep_open > 0) {
        CloseDevice((struct IORequest*)sleep_request);
    }
    if (sleep_request) {
        DeleteIORequest((struct IORequest*)sleep_request);
    }
    if (sleep_port) {
        DeleteMsgPort(sleep_port);
    }
    sleep_request = NULL;
    sleep_port = NULL;
    sleep_open = 0;
}

void Amiga_Sleep_Us(unsigned long us)
{
    if (!sleep_open) {
        sleep_open = -1;
        if ((sleep_port = CreateMsgPort()) != NULL
            && (sleep_request = (struct timerequest*)CreateIORequest(sleep_port, sizeof(struct timerequest))) != NULL
            && OpenDevice((STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest*)sleep_request, 0) == 0) {
            sleep_open = 1;
        }
        atexit(sleep_close);
    }
    if (sleep_open < 0) {
        Delay((us + 19999) / 20000); /* no timer.device: whole 50 Hz ticks */
        return;
    }
    if (us == 0) {
        return;
    }
    sleep_request->tr_node.io_Command = TR_ADDREQUEST;
    sleep_request->tr_time.tv_secs = us / 1000000;
    sleep_request->tr_time.tv_micro = us % 1000000;
    DoIO((struct IORequest*)sleep_request);
}

#endif

/*
** Side selection (see amiga_screen.h): the two bitplane buffers (sb[] at the top) switched
** with Intuition's ChangeScreenBuffer, and the pointer as two attached sprite pairs (sprites 2+3 and 4+5,
** 32 pixels wide, 15 colours) moved by the VBlank server at 50 Hz.
*/
#define SIDE_TEXT_ROWS 20
#define SIDE_SPRITE_H  32 /* at most this many pointer rows */

static UBYTE side_remap[256];
static UBYTE side_text_prev[320 * SIDE_TEXT_ROWS];
static UBYTE side_text_tmp[320 * SIDE_TEXT_ROWS];
static int side_text_y;      /* picture row of the text band */

static struct SimpleSprite side_spr[4];
static int side_spr_got[4];
static volatile int side_spr_visible;
static volatile int side_spr_ready;
static int side_spr_h, side_hotx, side_hoty;
static int side_v0, side_h0;  /* sprite VSTART/HSTART for viewport (0, 0) */
static UWORD side_ctl_extra;  /* ctl bits graphics set that are not position bits */

#define SIDE_SPR_WORDS (2 + 2 * SIDE_SPRITE_H + 2)

static void side_sprite_update(void)
{
    if (!side_spr_ready) {
        return;
    }
    int x = screen->MouseX - side_hotx;
    int y = screen->MouseY - side_hoty;
    int vis = side_spr_visible;
    if (x < -31) {
        x = -31;
    }
    for (int s = 0; s < 4; s++) {
        UWORD* d = side_spr_data + s * SIDE_SPR_WORDS;
        int h = side_h0 + x + (s >= 2 ? 16 : 0);
        int vs = side_v0 + y;
        int ve = vs + side_spr_h;
        if (!vis || h < 0 || vs < 0) {
            d[0] = 0;
            d[1] = 0;
            continue;
        }
        d[0] = (UWORD)(((vs & 0xff) << 8) | ((h >> 1) & 0xff));
        d[1] = (UWORD)(((ve & 0xff) << 8) | ((s & 1) ? 0x80 : 0) | ((vs & 0x100) ? 4 : 0) | ((ve & 0x100) ? 2 : 0)
                       | (h & 1) | side_ctl_extra);
    }
}

/* Remap of the 15 bank registers to the nearest colour outside the bank. */
static int side_nearest(const UBYTE* rgb, int r, int g, int b, int bank)
{
    int best = 0;
    long bestd = 0x7fffffff;
    for (int i = 0; i < 256; i++) {
        if (i / 16 == bank) {
            continue;
        }
        long dr = rgb[i * 3] - r, dg = rgb[i * 3 + 1] - g, db = rgb[i * 3 + 2] - b;
        long d = dr * dr + dg * dg + db * db;
        if (d < bestd) {
            bestd = d;
            best = i;
        }
    }
    return best;
}

int Amiga_Side_Pick_Bank(const unsigned long* hist, const unsigned char* rgb, unsigned char* remap)
{
    int bank = 1;
    unsigned long best = 0xffffffffUL;
    for (int b = 1; b < 16; b++) {
        unsigned long n = 0;
        for (int k = 1; k < 16; k++) {
            n += hist[b * 16 + k];
        }
        if (n < best) {
            best = n;
            bank = b;
        }
    }
    for (int i = 0; i < 256; i++) {
        remap[i] = (unsigned char)i;
    }
    for (int k = 1; k < 16; k++) {
        int i = bank * 16 + k;
        remap[i] = (unsigned char)side_nearest(rgb, rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2], bank);
    }
    memcpy(side_remap, remap, 256);
    side_bank = -1; /* used from Amiga_Side_Begin on */
    return bank * 16; /* the bank's first register */
}

/* Pointer shape into the sprite data, its colours into the bank. */
static void side_sprite_shape(const unsigned char* raw, int w, int h, int hotx, int hoty, const UBYTE* rgb, int bank)
{
    int stride = w;
    int map[256];
    int used = 0;
    UBYTE col[16];
    for (int i = 0; i < 256; i++) {
        map[i] = 0;
    }
    if (h > SIDE_SPRITE_H) {
        h = SIDE_SPRITE_H;
    }
    if (w > 32) {
        w = 32;
    }
    /* The first 15 colours get their own register; further ones the nearest of those. */
    for (int i = 0; i < w * h; i++) {
        int c = raw[(i / w) * stride + i % w];
        if (c && !map[c] && used < 15) {
            map[c] = ++used;
            col[used] = (UBYTE)c;
        }
    }
    for (int i = 0; i < w * h; i++) {
        int c = raw[(i / w) * stride + i % w];
        if (c && !map[c]) {
            long bestd = 0x7fffffff;
            for (int k = 1; k <= used; k++) {
                int o = col[k];
                long dr = rgb[c * 3] - rgb[o * 3], dg = rgb[c * 3 + 1] - rgb[o * 3 + 1], db = rgb[c * 3 + 2] - rgb[o * 3 + 2];
                long d = dr * dr + dg * dg + db * db;
                if (d < bestd) {
                    bestd = d;
                    map[c] = k;
                }
            }
        }
    }
    memset(side_bank_rgb, 0, sizeof(side_bank_rgb));
    for (int k = 1; k <= used; k++) {
        memcpy(side_bank_rgb + k * 3, rgb + col[k] * 3, 3);
    }
    side_spr_ready = 0;
    for (int s = 0; s < 4; s++) {
        UWORD* d = side_spr_data + s * SIDE_SPR_WORDS;
        int x0 = s >= 2 ? 16 : 0;
        int pa = (s & 1) ? 2 : 0; /* odd sprite: the colour's bits 2 and 3 */
        for (int y = 0; y < SIDE_SPRITE_H; y++) {
            UWORD a = 0, b = 0;
            for (int x = 0; x < 16; x++) {
                int v = (y < h && x0 + x < w) ? map[raw[y * stride + x0 + x]] : 0;
                if (v & (1 << pa)) {
                    a |= 0x8000 >> x;
                }
                if (v & (2 << pa)) {
                    b |= 0x8000 >> x;
                }
            }
            d[2 + y * 2] = a;
            d[3 + y * 2] = b;
        }
        d[2 + SIDE_SPRITE_H * 2] = 0;
        d[3 + SIDE_SPRITE_H * 2] = 0;
    }
    side_spr_h = h;
    side_hotx = hotx;
    side_hoty = hoty;
    (void)bank;
}

static void side_set_bank(int base)
{
    struct TagItem tags[] = {{VTAG_SPEVEN_BASE_SET, (ULONG)base}, {VTAG_SPODD_BASE_SET, (ULONG)base}, {TAG_DONE, 0}};
    VideoControl(screen->ViewPort.ColorMap, tags);
    MakeScreen(screen);
    RethinkDisplay();
}

static const char* side_error = "";
static int side_spr_result[4];

/* GetSprite's answers for sprites 2-5, for the log. */
void Amiga_Side_Sprite_Results(int* r)
{
    for (int s = 0; s < 4; s++) {
        r[s] = side_spr_result[s];
    }
}

const char* Amiga_Side_Error(void)
{
    return side_error;
}

int Amiga_Side_Begin(int bank_base, const unsigned char* pointer, int w, int h, int hotx, int hoty, const unsigned char* rgb)
{
    scroll_wait();
    struct BitMap* bm = screen ? screen->RastPort.BitMap : NULL;
    sync_open(); /* the VBlank server also moves the pointer sprites */
    side_error = !bm ? "no screen" : !kalms_bplsize ? "bitplanes not contiguous" : !dbuf_ok ? "no second bitmap" : WIDTH != 320 ? "not 320 wide" : getenv("AMIGA_SIDE_DBUF_OFF") ? "AMIGA_SIDE_DBUF_OFF" : "";
    if (*side_error) {
        return 0;
    }
    long bplsize = kalms_bplsize;
    if (!side_spr_data) {
        side_spr_data = (UWORD*)AllocVec(4 * SIDE_SPR_WORDS * sizeof(UWORD), MEMF_CHIP | MEMF_CLEAR);
    }
    if (!side_spr_data) {
        side_error = "no chip RAM for the sprites";
        Amiga_Side_End();
        return 0;
    }
    /* Both buffers start black; the frames and the text are drawn into them. */
    dbuf_wait_safe();
    for (int i = 0; i < 2; i++) {
        struct BitMap* b = sb[i]->sb_BitMap;
        for (int p = 0; p < DEPTH; p++) {
            memset(b->Planes[p], 0, bplsize);
        }
    }
    draw = front;
    swap_pending = 0;
    side_on = 1;
    memset(side_text_prev, 0, sizeof(side_text_prev));
    shadow_valid = 0;

    /* Pointer: sprites 2-5, colours in the bank chosen by Amiga_Side_Pick_Bank. */
    int ok = 1;
    for (int s = 0; s < 4; s++) {
        side_spr[s].height = SIDE_SPRITE_H;
        side_spr[s].x = 0;
        side_spr[s].y = 0;
        int got = GetSprite(&side_spr[s], 2 + s);
        side_spr_got[s] = got == 2 + s;
        side_spr_result[s] = got;
        ok = ok && side_spr_got[s];
    }
    if (last_rgb_set) {
        rgb = last_rgb; /* the colours the screen shows (8 bits) */
    }
    if (ok && bank_base >= 16) {
        side_bank = bank_base / 16;
        if (pointer) {
            side_sprite_shape(pointer, w, h, hotx, hoty, rgb, side_bank);
        }
        for (int s = 0; s < 4; s++) {
            ChangeSprite(&screen->ViewPort, &side_spr[s], (APTR)(side_spr_data + s * SIDE_SPR_WORDS));
        }
        /* Where graphics puts viewport (0, 0): the base for the VBlank server. */
        UWORD pos = side_spr_data[0], ctl = side_spr_data[1];
        side_v0 = (pos >> 8) | ((ctl & 4) << 6);
        side_h0 = ((pos & 0xff) << 1) | (ctl & 1);
        side_ctl_extra = ctl & 0x18; /* AGA horizontal fine position */
        side_set_bank(bank_base);
        if (last_rgb_set) {
            load_palette(last_rgb);
        }
        side_spr_visible = 0;
        side_spr_ready = pointer != NULL; /* else from the first Amiga_Side_Pointer */
    } else {
        for (int s = 0; s < 4; s++) {
            if (side_spr_got[s]) {
                FreeSprite(2 + s);
                side_spr_got[s] = 0;
            }
        }
        side_bank = -1;
    }
    return 1;
}

int Amiga_Side_Active(void)
{
    return side_on;
}

void Amiga_Side_Pointer(int visible, const unsigned char* pointer, int w, int h, int hotx, int hoty, const unsigned char* rgb)
{
    if (!side_on || side_bank < 0) {
        return;
    }
    if (pointer) {
        side_sprite_shape(pointer, w, h, hotx, hoty, last_rgb_set ? last_rgb : rgb, side_bank);
        if (last_rgb_set) {
            load_palette(last_rgb);
        }
        side_spr_ready = 1;
    }
    side_spr_visible = visible;
}

/* Copies a precomputed planar frame (Amiga_Screen_To_Planar) into the hidden buffer and shows it. */
void Amiga_Side_Frame(const void* planar, int y, int rows)
{
    if (!side_on) {
        return;
    }
    dbuf_wait_safe(); /* the hidden buffer may still be on the screen */
    struct BitMap* bm = sb[front ^ 1]->sb_BitMap;
    long line = WIDTH / 8;
    long plane_size = line * rows;
    const UBYTE* src = (const UBYTE*)planar;
    for (int p = 0; p < DEPTH; p++, src += plane_size) {
        CopyMem((APTR)src, (UBYTE*)bm->Planes[p] + (long)screen_row(y) * bm->BytesPerRow, plane_size);
    }
    dbuf_swap(front ^ 1);
    draw = front;
}

/*
** The text band (picture rows y .. y+19, chunky): 32-pixel columns that changed since the
** last call are converted with c2p_rect into both buffers.
*/
void Amiga_Side_Text(const unsigned char* chunky, int pitch, int y)
{
    if (!side_on) {
        return;
    }
    side_text_y = y;
    int groups = WIDTH / 32;
    for (int g = 0; g < groups; g++) {
        int changed = 0;
        for (int r = 0; r < SIDE_TEXT_ROWS && !changed; r++) {
            changed = memcmp(chunky + r * pitch + g * 32, side_text_prev + r * 320 + g * 32, 32) != 0;
        }
        if (!changed) {
            continue;
        }
        for (int r = 0; r < SIDE_TEXT_ROWS; r++) {
            const unsigned char* s = chunky + r * pitch + g * 32;
            memcpy(side_text_prev + r * 320 + g * 32, s, 32);
            for (int x = 0; x < 32; x++) {
                side_text_tmp[r * 320 + g * 32 + x] = side_remap[s[x]];
            }
        }
        for (int b = 0; b < 2; b++) {
            struct BitMap* bm = sb[b]->sb_BitMap;
            UBYTE* plane0 = (UBYTE*)bm->Planes[0] + (long)screen_row(y) * bm->BytesPerRow;
            c2p_rect(side_text_tmp, plane0, g * 32, 0, 32, SIDE_TEXT_ROWS, 320, bm->BytesPerRow, kalms_bplsize);
        }
    }
}

void Amiga_Side_End(void)
{
    side_spr_ready = 0;
    side_spr_visible = 0;
    if (side_spr_data) {
        memset(side_spr_data, 0, 4 * SIDE_SPR_WORDS * sizeof(UWORD));
    }
    if (side_on) {
        WaitTOF();
        WaitTOF();
    }
    for (int s = 0; s < 4; s++) {
        if (side_spr_got[s]) {
            FreeSprite(2 + s);
            side_spr_got[s] = 0;
        }
    }
    if (side_bank >= 0) {
        side_bank = -1;
        side_set_bank(16);
        if (last_rgb_set) {
            load_palette(last_rgb);
        }
    }
    /* The game goes on in the buffer shown, converted in full. */
    draw = front;
    back_stale = 1;
    if (side_spr_data) {
        /*
        ** Kept, empty: graphics leaves the freed sprites pointing at this data, so it must
        ** not go back to the free memory (reused by the next side selection).
        */
        memset(side_spr_data, 0, 4 * SIDE_SPR_WORDS * sizeof(UWORD));
    }
    side_on = 0;
    shadow_valid = 0;
}

int Amiga_Side_Bank(void)
{
    return side_bank;
}

/*
** Videos (Play_Movie, VQ_Call_Back): each frame's band of rows goes through Kalms'
** full-screen c2p1x1_8_c5_040 (common/kalmsc2p, public domain) straight from the chunky
** page into the hidden bitmap, which is switched in at the next vertical blank. No
** comparison with the last frame (almost every pixel changes), no copy to the game's
** screen page, no pointer. Both bitmaps start black, so the rows around the picture stay
** black. The normal Show does nothing meanwhile.
*/
extern void c2p1x1_8_c5_040_init(long chunkyx, long chunkyy, long scroffsy, long bplsize);
extern void c2p1x1_8_c5_040(const void* chunky, void* bitplanes);

static const char* video_error = "";
static int video_y = -1, video_rows; /* band set up in c2p1x1_8_c5_040_init */
static unsigned long video_frames, video_c2p_us, video_wait_us;

int Amiga_Video_Begin(void)
{
    scroll_wait();
    video_error = !screen ? "no screen" : !kalms_bplsize ? "bitplanes not contiguous" : !dbuf_ok ? "no second bitmap" : WIDTH != 320 ? "not 320 wide" : screen->RastPort.BitMap->BytesPerRow != WIDTH / 8 ? "bitplane rows padded" : getenv("AMIGA_VIDEO_C2P_OFF") ? "AMIGA_VIDEO_C2P_OFF" : "";
    if (*video_error) {
        return 0;
    }
    dbuf_wait_safe();
    for (int i = 0; i < 2; i++) {
        struct BitMap* b = sb[i]->sb_BitMap;
        for (int p = 0; p < DEPTH; p++) {
            memset(b->Planes[p], 0, kalms_bplsize);
        }
    }
    draw = front;
    swap_pending = 0;
    video_y = -1;
    video_frames = video_c2p_us = video_wait_us = 0;
    video_on = 1;
    shadow_valid = 0;
    return 1;
}

void Amiga_Video_Stats(unsigned long* frames, unsigned long* c2p_us, unsigned long* wait_us)
{
    *frames = video_frames;
    *c2p_us = video_c2p_us;
    *wait_us = video_wait_us;
}

int Amiga_Video_Active(void)
{
    return video_on;
}

const char* Amiga_Video_Error(void)
{
    return video_error;
}

void Amiga_Video_Frame(const unsigned char* chunky, int pitch, int y, int rows)
{
    if (!video_on || pitch != WIDTH) {
        return;
    }
    if (y < 0) {
        chunky -= (long)y * pitch;
        rows += y;
        y = 0;
    }
    if (y + rows > view_h) {
        rows = view_h - y;
    }
    if (rows <= 0) {
        return;
    }
    if (y != video_y || rows != video_rows) {
        c2p1x1_8_c5_040_init(WIDTH, rows, screen_row(y), kalms_bplsize);
        video_y = y;
        video_rows = rows;
    }
    unsigned long t0 = Amiga_Timer_Us();
    dbuf_wait_safe(); /* the hidden bitmap may still be on the screen */
    unsigned long t1 = Amiga_Timer_Us();
    struct BitMap* bm = sb[front ^ 1]->sb_BitMap;
    c2p1x1_8_c5_040(chunky, bm->Planes[0]);
    video_wait_us += t1 - t0;
    video_c2p_us += Amiga_Timer_Us() - t1;
    video_frames++;
    last_changed = (unsigned long)(WIDTH / 32) * rows;
    if (dbuf_swap(front ^ 1)) {
        draw = front;
    }
}

void Amiga_Video_End(void)
{
    if (!video_on) {
        return;
    }
    /* The game goes on in the buffer shown, converted in full on its next frame. */
    draw = front;
    back_stale = 1;
    video_on = 0;
    shadow_valid = 0;
}
