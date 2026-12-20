/*
** Row-pair blend table for the Amiga AGA display (shared by the video backends).
**
** Two tables:
** - a lazy one that follows the current palette (menus, fades), and
** - a fixed one built once per theater from the base palette, like the Amiga will
**   precompute it. Cycling colors (water 32-38) and the pulsing color 255 change RGB
**   at run time, so they are never picked as a blend result, and a pair that contains
**   one keeps that index so the animation still shows. House remap colors stay remap
**   colors: two of them blend within the range, one of them wins over a normal color.
*/
#ifdef AMIGA_PROTO

#include "amiga_b2.h"
#include "video.h"

#include <string.h>

static unsigned char amiga_rgb[256][3];
static unsigned amiga_pal_gen = 1;
static unsigned char amiga_lut[65536];
static unsigned amiga_lut_gen[65536];
static unsigned char amiga_fixed_lut[65536];
static bool amiga_fixed = false;

static inline bool Amiga_Is_Cycling(int c)
{
    return (c >= 32 && c < 32 + 7) || c == 255;
}

static inline bool Amiga_Is_Remap(int c)
{
    return c >= 176 && c < 192;
}

void Amiga_Build_Blend_Table(const void* palette)
{
    const unsigned char* p = (const unsigned char*)palette;
    int rgb[256][3];
    for (int i = 0; i < 256; i++) {
        rgb[i][0] = p[i * 3] << 2;
        rgb[i][1] = p[i * 3 + 1] << 2;
        rgb[i][2] = p[i * 3 + 2] << 2;
    }

    for (int a = 0; a < 256; a++) {
        amiga_fixed_lut[(a << 8) | a] = (unsigned char)a;
        for (int b = a + 1; b < 256; b++) {
            int r;
            bool remap = Amiga_Is_Remap(a) && Amiga_Is_Remap(b);
            if (Amiga_Is_Cycling(a)) {
                r = a;
            } else if (Amiga_Is_Cycling(b)) {
                r = b;
            } else if (Amiga_Is_Remap(a) != Amiga_Is_Remap(b)) {
                r = Amiga_Is_Remap(a) ? a : b;
            } else {
                int tr = rgb[a][0] + rgb[b][0];
                int tg = rgb[a][1] + rgb[b][1];
                int tb = rgb[a][2] + rgb[b][2];
                long bestd = -1;
                r = a;
                for (int i = 0; i < 256; i++) {
                    if (Amiga_Is_Cycling(i) || (remap && !Amiga_Is_Remap(i))) {
                        continue;
                    }
                    long dr = 2 * rgb[i][0] - tr;
                    long dg = 2 * rgb[i][1] - tg;
                    long db = 2 * rgb[i][2] - tb;
                    long d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
                    if (bestd < 0 || d < bestd) {
                        bestd = d;
                        r = i;
                    }
                }
            }
            amiga_fixed_lut[(a << 8) | b] = (unsigned char)r;
            amiga_fixed_lut[(b << 8) | a] = (unsigned char)r;
        }
    }
    amiga_fixed = true;
}

void Amiga_Release_Blend_Table()
{
    amiga_fixed = false;
}

bool Amiga_Set_Blend_Palette(const unsigned char* colors, int stride)
{
    bool changed = false;
    for (int i = 0; i < 256; i++) {
        const unsigned char* c = colors + i * stride;
        if (memcmp(amiga_rgb[i], c, 3) != 0) {
            memcpy(amiga_rgb[i], c, 3);
            changed = true;
        }
    }
    if (changed) {
        amiga_pal_gen++;
    }
    return changed;
}

unsigned Amiga_Blend_Palette_Gen()
{
    return amiga_pal_gen;
}

const unsigned char* Amiga_Blend_RGB(int index)
{
    return amiga_rgb[index & 0xFF];
}

unsigned char Amiga_Blend_Pair(unsigned char a, unsigned char b)
{
    if (amiga_fixed) {
        return amiga_fixed_lut[(a << 8) | b];
    }
    if (a == b) {
        return a;
    }
    unsigned key = a < b ? (a << 8) | b : (b << 8) | a;
    if (amiga_lut_gen[key] != amiga_pal_gen) {
        int tr = amiga_rgb[a][0] + amiga_rgb[b][0];
        int tg = amiga_rgb[a][1] + amiga_rgb[b][1];
        int tb = amiga_rgb[a][2] + amiga_rgb[b][2];
        int best = a;
        long bestd = -1;
        for (int i = 0; i < 256; i++) {
            long dr = 2 * amiga_rgb[i][0] - tr;
            long dg = 2 * amiga_rgb[i][1] - tg;
            long db = 2 * amiga_rgb[i][2] - tb;
            long d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (bestd < 0 || d < bestd) {
                bestd = d;
                best = i;
            }
        }
        amiga_lut[key] = (unsigned char)best;
        amiga_lut_gen[key] = amiga_pal_gen;
    }
    return amiga_lut[key];
}

#endif
