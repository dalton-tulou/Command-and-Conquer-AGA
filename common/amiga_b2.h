#ifndef AMIGA_B2_H
#define AMIGA_B2_H

/*
** Amiga preview, B2 mode (env AMIGA_B2=1).
**
** The game still thinks the screen is 640x512, but the two screen pages only use
** their first 256 rows: absolute row Y of the game lands on row Y/2. The drawing
** primitives blend each row pair while drawing (with the same rules as the
** pre-blended data the Amiga will load), so no blending happens at display time.
**
** Only full screen pages (640x512 graphic buffers) are halved. Small work buffers
** such as the radar stages stay full resolution and are halved when drawn to a page.
*/
#ifdef AMIGA_PROTO
#include <stdint.h>

class GraphicViewPortClass;

bool Amiga_B2();
bool Amiga_Halved(GraphicViewPortClass& vp);

/* Pointer to x=0 of the halved row that holds the viewport's local row y. */
uint8_t* Amiga_Row(GraphicViewPortClass& vp, int y);

/* Halved row index (relative to the viewport's own halved row 0) helpers. */
int Amiga_Abs_Y(GraphicViewPortClass& vp, int y);

/*
** Combine one row pair. Returns -1 when nothing should be drawn.
** trans: index 0 is transparent. ghost: optional shadow lookup (0xFF = not shadow).
** Rules: a pixel with no partner keeps its color ("keep edge"); shadow loses to color.
*/
int Amiga_Pair(int p, bool pv, int q, bool qv, bool trans, const uint8_t* ghost = nullptr);

/* Draw a full resolution source rectangle into a halved page, blending row pairs. */
void Amiga_Half_Blit(GraphicViewPortClass& vp,
                     int x,
                     int y,
                     int w,
                     int h,
                     const uint8_t* src,
                     int src_pitch,
                     bool trans);

/* Scratch buffers (two, so one caller can use both). */
uint8_t* Amiga_Temp(int which, int size);

/* Blend table (amiga_blend.cpp). */
unsigned char Amiga_Blend_Pair(unsigned char a, unsigned char b);
/* Current 8-bit RGB palette, read with the given stride (4 for SDL_Color). True if it changed. */
bool Amiga_Set_Blend_Palette(const unsigned char* colors, int stride);
/* Increases every time the palette changes. */
unsigned Amiga_Blend_Palette_Gen();
/* 8-bit RGB of a palette index. */
const unsigned char* Amiga_Blend_RGB(int index);
#endif

#endif
