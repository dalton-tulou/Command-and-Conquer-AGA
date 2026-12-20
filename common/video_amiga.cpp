//
// Copyright 2020 Electronic Arts Inc.
//
// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

/*
** Native Amiga video backend (replaces video_sdl1.cpp on AmigaOS).
**
** Surfaces are chunky buffers in fast RAM. The game is 640x512 and draws B2
** (pre-blended rows) into the top 256 rows of its pages; each frame the top
** half of the visible page is converted to the 640x256 AGA screen. The mouse
** cursor is drawn into the page before the conversion and removed after it.
*/

#include "gbuffer.h"
#include "palette.h"
#include "video.h"
#include "wwkeyboard.h"
#include "wwmouse.h"
#include "settings.h"
#include "debugstring.h"
#include "amiga_b2.h"
#include "amiga_screen.h"
#include "amiga_stats.h"

#include <stdlib.h>
#include <string.h>

static bool screen_open;
static unsigned char physpal[256 * 3];

static struct
{
    void* Raw;
    int W;
    int H;
    int HotX;
    int HotY;
} cursor;

class SurfaceMonitorClassDummy : public SurfaceMonitorClass
{
public:
    virtual void Restore_Surfaces()
    {
    }
    virtual void Set_Surface_Focus(bool)
    {
    }
    virtual void Release()
    {
    }
};

SurfaceMonitorClassDummy AllSurfacesDummy;
SurfaceMonitorClass& AllSurfaces = AllSurfacesDummy;

SurfaceMonitorClass::SurfaceMonitorClass()
{
    SurfacesRestored = false;
}

static void Close_Screen()
{
    Amiga_Screen_Close();
}

static void Log_C2P_Bench(const char* text)
{
    DBG_INFO("%s", text);
}

bool Set_Video_Mode(int w, int h, int bits_per_pixel)
{
    /*
    ** 640x512: Hires, row pairs halved to 640x256 (B2). 320x200 (NTSC) or 320x256 (PAL):
    ** the DOS game, Lores 1:1.
    */
    bool hires = w == 640 && h == 512;
    bool lores = w == 320 && (h == 200 || h == 256);
    if ((!hires && !lores) || bits_per_pixel != 8) {
        DBG_ERROR("Amiga video: unsupported mode %dx%d@%d", w, h, bits_per_pixel);
        return false;
    }
    if (!screen_open) {
        if (!Amiga_Screen_Open(w, hires ? h / 2 : h)) {
            DBG_ERROR("Amiga video: %s", Amiga_Screen_Error());
            return false;
        }
        screen_open = true;
        atexit(Close_Screen);
    }
    if (Amiga_Screen_First_Mode_Error()) {
        DBG_WARN("%s Lores not available (OpenScreen error %ld; 1 or 6: is it in DEVS:Monitors?),"
                 " using the default monitor",
                 h > 200 ? "PAL" : "NTSC",
                 Amiga_Screen_First_Mode_Error());
    }
    DBG_INFO("Opened AGA screen %dx%d, mode $%08lx, 8 bitplanes, %d bytes/row, FMODE $%04x (-1: not in copper list)",
             w,
             hires ? h / 2 : h,
             Amiga_Screen_Display_ID(),
             Amiga_Screen_Bytes_Per_Row(),
             Amiga_Screen_FMode());
    for (int i = 0; i < 8; i++) {
        unsigned long p = Amiga_Screen_Plane(i);
        DBG_INFO("  plane %d at $%08lx (address mod 8 = %lu)", i, p, p & 7);
    }
    DBG_INFO("C2P: %s", Amiga_Screen_C2P_Name());
    if (getenv("AMIGA_C2P_BENCH")) {
        Amiga_Screen_C2P_Bench(Log_C2P_Bench);
    }
    return true;
}

void Reset_Video_Mode()
{
    Amiga_Screen_Close();
    screen_open = false;
}

void Toggle_Video_Fullscreen()
{
}

void Get_Video_Scale(float& x, float& y)
{
    x = 1.0f;
    y = 1.0f / Amiga_Screen_Y_Scale();
}

void Set_Video_Cursor_Clip(bool)
{
    Settings.Mouse.RawInput = false;
}

void Move_Video_Mouse(float, float)
{
}

void Get_Video_Mouse(int& x, int& y)
{
    Amiga_Screen_Mouse(&x, &y);
    y *= Amiga_Screen_Y_Scale();
}

static unsigned cursor_version; /* changes with every new cursor shape */

const unsigned char* Amiga_Video_Cursor(int* w, int* h, int* hotx, int* hoty, unsigned* version)
{
    *w = cursor.W;
    *h = cursor.H;
    *hotx = cursor.HotX;
    *hoty = cursor.HotY;
    *version = cursor_version;
    return (const unsigned char*)cursor.Raw;
}

void Set_Video_Cursor(void* raw, int w, int h, int hotx, int hoty)
{
    cursor_version++;
    cursor.Raw = raw;
    cursor.W = w;
    cursor.H = h;
    cursor.HotX = hotx;
    cursor.HotY = hoty;
    static bool log_cursor = getenv("AMIGA_CURSOR_LOG") != nullptr;
    if (log_cursor && raw) {
        static unsigned long seen[512];
        static int nseen;
        const unsigned char* r = (const unsigned char*)raw;
        unsigned long hash = 5381;
        int count[256] = {0};
        int x0 = w, x1 = -1, y0 = h, y1 = -1;
        for (int i = 0; i < w * h; i++) {
            hash = hash * 33 + r[i];
            if (r[i]) {
                count[r[i]]++;
                int x = i % w, y = i / w;
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
            }
        }
        for (int i = 0; i < nseen; i++) {
            if (seen[i] == hash) {
                return;
            }
        }
        if (nseen < 512) {
            seen[nseen++] = hash;
        }
        char line[1024];
        int n = snprintf(line, sizeof(line), "Cursor %dx%d hot %d,%d bbox %d-%d,%d-%d colors", w, h, hotx, hoty, x0, x1, y0, y1);
        for (int c = 1; c < 256 && n < (int)sizeof(line) - 16; c++) {
            if (count[c]) {
                n += snprintf(line + n, sizeof(line) - n, " %d:%d", c, count[c]);
            }
        }
        DBG_INFO("%s", line);
    }
}

unsigned Get_Free_Video_Memory()
{
    return 1000000000;
}

unsigned Get_Video_Hardware_Capabilities()
{
    return VIDEO_BLITTER;
}

void Wait_Vert_Blank()
{
}

void Wait_Blit()
{
}

void Set_DD_Palette(void* rpalette)
{
    const unsigned char* rcolors = (const unsigned char*)rpalette;
    for (int i = 0; i < 256 * 3; i++) {
        physpal[i] = (unsigned char)((rcolors[i] << 2) | ((rcolors[i] >> 4) & 3));
    }
    Amiga_Screen_Palette(physpal);
    Amiga_Set_Blend_Palette(physpal, 3);
}

/*
** Chunky surface. Blt and FillRect clip like SDL_BlitSurface/SDL_FillRect did.
*/
/*
** Frame time meter, bottom left: the time since the previous shown frame and the longest
** frame in the last AMIGA_FPS_WINDOW ms (default 2000), in 0.1 ms. On with AMIGA_FPS=1,
** toggled with the Help key. Drawn into the chunky image like the pointer, so only its
** few 32-pixel groups are converted.
*/
static bool fps_on = getenv("AMIGA_FPS") != NULL;
static unsigned long fps_window = getenv("AMIGA_FPS_WINDOW") ? strtoul(getenv("AMIGA_FPS_WINDOW"), NULL, 10) * 1000 : 2000000;

void Amiga_Fps_Toggle(void)
{
    fps_on = !fps_on;
}

#define FPS_RING 512
static unsigned long fps_when[FPS_RING]; /* microseconds */
static unsigned long fps_len[FPS_RING];
static int fps_next;
static unsigned long fps_last, fps_now;

/* A shown frame that changed the screen (more than the meter itself). */
static void Fps_Record(void)
{
    unsigned long now = Amiga_Timer_Us();
    fps_now = fps_last ? now - fps_last : 0;
    fps_last = now;
    fps_when[fps_next] = now;
    fps_len[fps_next] = fps_now;
    fps_next = (fps_next + 1) % FPS_RING;
}

/* The longest frame in the window up to now. */
static unsigned long Fps_Peak(void)
{
    unsigned long now = Amiga_Timer_Us(), peak = 0;
    for (int i = 0; i < FPS_RING; i++) {
        if (fps_when[i] && now - fps_when[i] <= fps_window && fps_len[i] > peak) {
            peak = fps_len[i];
        }
    }
    return peak;
}

/* 3x5 glyphs, one byte per row, bit 2 = left column. */
static const unsigned char* Fps_Glyph(char c)
{
    static const unsigned char digits[10][5] = {{7, 5, 5, 5, 7},
                                                {2, 6, 2, 2, 7},
                                                {7, 1, 7, 4, 7},
                                                {7, 1, 3, 1, 7},
                                                {5, 5, 7, 1, 1},
                                                {7, 4, 7, 1, 7},
                                                {7, 4, 7, 5, 7},
                                                {7, 1, 1, 2, 2},
                                                {7, 5, 7, 5, 7},
                                                {7, 5, 7, 1, 7}};
    static const unsigned char dot[5] = {0, 0, 0, 0, 2};
    static const unsigned char letters[][6] = {{'N', 7, 5, 5, 5, 5},
                                               {'O', 7, 5, 5, 5, 7},
                                               {'W', 5, 5, 5, 7, 7},
                                               {'P', 7, 5, 7, 4, 4},
                                               {'E', 7, 4, 6, 4, 7},
                                               {'A', 2, 5, 7, 5, 5},
                                               {'K', 5, 5, 6, 5, 5},
                                               {'M', 5, 7, 7, 5, 5},
                                               {'S', 7, 4, 7, 1, 7}};
    if (c >= '0' && c <= '9') {
        return digits[c - '0'];
    }
    if (c == '.') {
        return dot;
    }
    for (unsigned i = 0; i < sizeof(letters) / sizeof(letters[0]); i++) {
        if (letters[i][0] == c) {
            return letters[i] + 1;
        }
    }
    return NULL;
}

#define FPS_COLS  14 /* "PEAK 1234.5 MS" */
#define FPS_W     (FPS_COLS * 4 + 3)
#define FPS_H     (2 * 6 + 3)
#define FPS_BACK  12 /* black in the game palettes */
#define FPS_TEXT  15 /* white */

static void Fps_Text(unsigned char* pixels, int pitch, int x, int y, const char* text)
{
    for (; *text; text++, x += 4) {
        const unsigned char* g = Fps_Glyph(*text);
        if (!g) {
            continue;
        }
        for (int r = 0; r < 5; r++) {
            unsigned char* row = pixels + (y + r) * pitch + x;
            for (int c = 0; c < 3; c++) {
                if (g[r] & (4 >> c)) {
                    row[c] = FPS_TEXT;
                }
            }
        }
    }
}

class VideoSurfaceAmiga;
static VideoSurfaceAmiga* frontSurface = nullptr;

static bool Clip_Rect(int& x, int& y, int& w, int& h, int maxw, int maxh)
{
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > maxw) {
        w = maxw - x;
    }
    if (y + h > maxh) {
        h = maxh - y;
    }
    return w > 0 && h > 0;
}

class VideoSurfaceAmiga : public VideoSurface
{
public:
    VideoSurfaceAmiga(int w, int h, GBC_Enum flags)
        : width(w)
        , height(h)
        , pitch((w + 3) & ~3)
    {
        pixels = (unsigned char*)calloc(1, pitch * h);
        if (flags & GBC_VISIBLE) {
            frontSurface = this;
        }
    }

    virtual ~VideoSurfaceAmiga()
    {
        if (frontSurface == this) {
            frontSurface = nullptr;
        }
        free(pixels);
    }

    virtual void* GetData() const
    {
        return pixels;
    }
    virtual int GetPitch() const
    {
        return pitch;
    }
    virtual bool IsAllocated() const
    {
        return false;
    }
    virtual void AddAttachedSurface(VideoSurface*)
    {
    }
    virtual bool IsReadyToBlit()
    {
        return true;
    }
    /*
    ** Changes to the surface, so that a frame with nothing new skips the C2P: the game
    ** only writes the pixels while the surface is locked, or through Blt and FillRect.
    */
    virtual bool LockWait()
    {
        locks++;
        dirty = true;
        return true;
    }
    virtual bool Unlock()
    {
        if (locks > 0) {
            locks--;
        }
        dirty = true;
        return true;
    }

    virtual void Blt(const Rect& destRect, VideoSurface* src, const Rect& srcRect, bool)
    {
        dirty = true;
        VideoSurfaceAmiga* s = (VideoSurfaceAmiga*)src;
        int sx = srcRect.X, sy = srcRect.Y, w = srcRect.Width, h = srcRect.Height;
        int dx = destRect.X, dy = destRect.Y;

        /* Clip the source, moving the destination along. */
        int ox = sx, oy = sy;
        if (!Clip_Rect(sx, sy, w, h, s->width, s->height)) {
            return;
        }
        dx += sx - ox;
        dy += sy - oy;

        /* Clip the destination, moving the source along. */
        ox = dx;
        oy = dy;
        if (!Clip_Rect(dx, dy, w, h, width, height)) {
            return;
        }
        sx += dx - ox;
        sy += dy - oy;

        /*
        ** A blit within one surface overlaps when the map scrolls: copy the rows
        ** bottom up when moving down, so no source row is overwritten before it is read.
        ** (memmove covers the overlap within a row.)
        */
        if (s == this && dy > sy) {
            for (int y = h - 1; y >= 0; y--) {
                memmove(pixels + (dy + y) * pitch + dx, s->pixels + (sy + y) * s->pitch + sx, w);
            }
        } else {
            for (int y = 0; y < h; y++) {
                memmove(pixels + (dy + y) * pitch + dx, s->pixels + (sy + y) * s->pitch + sx, w);
            }
        }
    }

    virtual void FillRect(const Rect& rect, unsigned char color)
    {
        dirty = true;
        int x = rect.X, y = rect.Y, w = rect.Width + 1, h = rect.Height + 1;
        if (!Clip_Rect(x, y, w, h, width, height)) {
            return;
        }
        for (int i = 0; i < h; i++) {
            memset(pixels + (y + i) * pitch + x, color, w);
        }
    }

    void RenderSurface()
    {
        /*
        ** Nothing new since the last frame (no writes, pointer and meter the same, the
        ** bitplanes valid): skip it. The C2P would compare the whole picture to find no
        ** change, about 5.5 ms on the A1200.
        */
        {
            static int last_mx = -1, last_my = -1, last_hidden = -1, last_fps = -1;
            static const void* last_raw = nullptr;
            static unsigned last_cursor_version = 0;
            static unsigned long last_now = 0, last_peak = 0;
            int mx = -1, my = -1;
            int hidden = Get_Mouse_State() ? 1 : 0;
            if (!hidden) {
                Get_Video_Mouse(mx, my);
            }
            unsigned long peak = fps_on ? Fps_Peak() / 100 : 0;
            unsigned long now_tenths = fps_on ? fps_now / 100 : 0;
            bool same = !dirty && locks == 0 && Amiga_Screen_Shadow_Valid() && hidden == last_hidden
                        && (hidden || (mx == last_mx && my == last_my && cursor.Raw == last_raw
                                       && cursor_version == last_cursor_version))
                        && (int)fps_on == last_fps && now_tenths == last_now && peak == last_peak;
            last_mx = mx;
            last_my = my;
            last_hidden = hidden;
            last_raw = cursor.Raw;
            last_cursor_version = cursor_version;
            last_fps = fps_on;
            last_now = now_tenths;
            last_peak = peak;
            if (same) {
                AMIGA_TIME(AMIGA_T_SKIP);
                return;
            }
            dirty = false;
        }

        /* Software cursor: draw it into the B2 rows, show the frame, restore. */
        unsigned char under[64 * 64];
        int cx = 0, cy = 0, cw = 0, ch = 0;
        bool drawn = false;

        /*
        ** Frame time meter, under the pointer. Its own changed 32-pixel groups are counted
        ** (against the last box drawn), so that only frames where something else changed
        ** are measured.
        */
        static unsigned char fps_prev[FPS_W * FPS_H];
        static bool fps_prev_valid = false;
        unsigned char fps_under[FPS_W * FPS_H];
        int fx = 2, fy = Amiga_Screen_View_H() - FPS_H - 2;
        int fps_groups = 0; /* (group, row) pairs the meter changes in this frame */
        bool fps_drawn = fps_on && fy >= 0 && fx + FPS_W <= width;
        if (fps_drawn) {
            for (int y = 0; y < FPS_H; y++) {
                unsigned char* row = pixels + (fy + y) * pitch + fx;
                memcpy(fps_under + y * FPS_W, row, FPS_W);
                memset(row, FPS_BACK, FPS_W);
            }
            char line[24];
            unsigned long peak = Fps_Peak();
            snprintf(line, sizeof(line), "NOW %6lu.%lu MS", fps_now / 1000, fps_now / 100 % 10);
            Fps_Text(pixels, pitch, fx + 2, fy + 2, line);
            snprintf(line, sizeof(line), "PEAK%6lu.%lu MS", peak / 1000, peak / 100 % 10);
            Fps_Text(pixels, pitch, fx + 2, fy + 8, line);
            for (int y = 0; y < FPS_H; y++) {
                const unsigned char* row = pixels + (fy + y) * pitch + fx;
                const unsigned char* prev = fps_prev + y * FPS_W;
                int last_group = -1;
                for (int x = 0; x < FPS_W; x++) {
                    int g = (fx + x) / 32;
                    if (g != last_group && (!fps_prev_valid || row[x] != prev[x])) {
                        fps_groups++;
                        last_group = g;
                    }
                }
                memcpy(fps_prev + y * FPS_W, row, FPS_W);
            }
            fps_prev_valid = true;
        } else if (fps_prev_valid) {
            fps_groups = ((fx + FPS_W - 1) / 32 + 1) * FPS_H; /* the picture comes back under it */
            fps_prev_valid = false;
        }

        if (!Get_Mouse_State() && cursor.Raw != nullptr && cursor.W <= 64 && cursor.H <= 64) {
            int mx, my;
            Get_Video_Mouse(mx, my);
            cx = mx - cursor.HotX;
            cy = (my - cursor.HotY) / Amiga_Screen_Y_Scale();
            cw = cursor.W;
            ch = cursor.H;
            int ox = cx, oy = cy;
            if (Clip_Rect(cx, cy, cw, ch, width, height / Amiga_Screen_Y_Scale())) {
                const unsigned char* raw = (const unsigned char*)cursor.Raw;
                for (int y = 0; y < ch; y++) {
                    unsigned char* row = pixels + (cy + y) * pitch + cx;
                    const unsigned char* c = raw + (cy - oy + y) * cursor.W + (cx - ox);
                    memcpy(under + y * cw, row, cw);
                    for (int x = 0; x < cw; x++) {
                        if (c[x]) {
                            row[x] = c[x];
                        }
                    }
                }
                drawn = true;
            }
        }

        /*
        ** Debug: AMIGA_DUMP=<file> writes the shown chunky image once, at frame AMIGA_DUMP_FRAME
        ** (default 300): width and height as 16-bit LE, the rows, then the 768-byte RGB palette
        ** (same format as the Mac preview's AMIGA_DUMP).
        */
        static const char* dump = getenv("AMIGA_DUMP");
        static int dump_frame = getenv("AMIGA_DUMP_FRAME") ? atoi(getenv("AMIGA_DUMP_FRAME")) : 300;
        static int frame_no = 0;
        static int dump_every = getenv("AMIGA_DUMP_EVERY") ? atoi(getenv("AMIGA_DUMP_EVERY")) : 0;
        ++frame_no;
        if (dump && dump_every > 0 && frame_no > dump_frame && (frame_no - dump_frame) % dump_every == 0) {
            dump_frame = frame_no; /* AMIGA_DUMP_EVERY: a numbered series instead of one image */
        }
        static char dump_name[256];
        if (dump && frame_no == dump_frame) {
            if (dump_every > 0) {
                snprintf(dump_name, sizeof(dump_name), "%s.%d", dump, frame_no);
            } else {
                snprintf(dump_name, sizeof(dump_name), "%s", dump);
            }
            FILE* fp = fopen(dump_name, "wb");
            if (fp) {
                int rows = height / Amiga_Screen_Y_Scale();
                unsigned char hdr[4] = {(unsigned char)(width & 0xFF),
                                        (unsigned char)(width >> 8),
                                        (unsigned char)(rows & 0xFF),
                                        (unsigned char)(rows >> 8)};
                fwrite(hdr, 1, 4, fp);
                for (int y = 0; y < rows; y++) {
                    fwrite(pixels + y * pitch, 1, width, fp);
                }
                fwrite(physpal, 1, 768, fp);
                fclose(fp);
                DBG_INFO("Dumped frame %d to %s", frame_no, dump_name);
            }
        }

        {
            AMIGA_TIME(AMIGA_T_C2P);
            Amiga_Screen_Show(pixels, pitch);
        }
        if (Amiga_Screen_Changed_Groups() > (unsigned long)fps_groups) {
            Fps_Record();
        }
        Amiga_Screen_Set_Cursor(cx, cy, drawn ? cw : 0, drawn ? ch : 0);
        if (dump && frame_no == dump_frame) {
            /* Same image read back from the bitplanes, to check the C2P. */
            static char name[256];
            snprintf(name, sizeof(name), "%s.planes", dump_name);
            int rows = height / Amiga_Screen_Y_Scale();
            unsigned char* buf = (unsigned char*)malloc(width * rows);
            FILE* fp = buf ? fopen(name, "wb") : NULL;
            if (fp) {
                unsigned char hdr[4] = {(unsigned char)(width & 0xFF),
                                        (unsigned char)(width >> 8),
                                        (unsigned char)(rows & 0xFF),
                                        (unsigned char)(rows >> 8)};
                Amiga_Screen_Read(buf);
                fwrite(hdr, 1, 4, fp);
                fwrite(buf, 1, width * rows, fp);
                fwrite(physpal, 1, 768, fp);
                fclose(fp);
            }
            free(buf);
        }
        Amiga_Time_Groups(Amiga_Screen_Changed_Groups());

        if (drawn) {
            for (int y = 0; y < ch; y++) {
                memcpy(pixels + (cy + y) * pitch + cx, under + y * cw, cw);
            }
        }
        if (fps_drawn) {
            for (int y = 0; y < FPS_H; y++) {
                memcpy(pixels + (fy + y) * pitch + fx, fps_under + y * FPS_W, FPS_W);
            }
        }
    }

private:
    unsigned char* pixels;
    int width;
    int height;
    int pitch;
    bool dirty = true; /* written since the last shown frame */
    int locks = 0;     /* locked now (the game may still be writing) */
};

void Video_Render_Frame()
{
    if (frontSurface && screen_open) {
        {
            AMIGA_TIME(AMIGA_T_SHOW);
            frontSurface->RenderSurface();
        }
        Amiga_Time_Report();
    }
}

Video::Video()
{
}

Video::~Video()
{
}

Video& Video::Shared()
{
    static Video video;
    return video;
}

VideoSurface* Video::CreateSurface(int w, int h, GBC_Enum flags)
{
    return new VideoSurfaceAmiga(w, h, flags);
}

void Amiga_Note_Scroll(int dx, int dy, int tx, int ty, int tw, int th)
{
    /* The game gives the view's move; the picture moves the other way. */
    Amiga_Screen_Scroll(-dx, -dy, tx, ty, tw, th);
    unsigned long blits, fallbacks, wait_us, safe_us;
    Amiga_Screen_Scroll_Stats(&blits, &fallbacks, &wait_us, &safe_us);
    static unsigned long logged;
    if (blits != logged && blits % 100 == 0) {
        logged = blits;
        DBG_INFO("Scroll blits %lu, not moved %lu, CPU waited %lu us for the blitter and %lu us for the buffer swap in all",
                 blits,
                 fallbacks,
                 wait_us,
                 safe_us);
    }
}
