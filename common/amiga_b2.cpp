#include "amiga_b2.h"

#ifdef AMIGA_PROTO
#include "gbuffer.h"
#include <algorithm>
#include <stdlib.h>
#include <vector>

bool Amiga_B2()
{
#ifdef __amigaos__
    /* On the Amiga the screen is always drawn this way. */
    return true;
#endif
    static int enabled = -1;
    if (enabled < 0) {
        const char* e = getenv("AMIGA_B2");
        enabled = (e && *e && *e != '0') ? 1 : 0;
    }
    return enabled != 0;
}

bool Amiga_Halved(GraphicViewPortClass& vp)
{
    if (!Amiga_B2()) {
        return false;
    }
    GraphicBufferClass* gb = vp.Get_Graphic_Buffer();
    return gb && gb->Get_Width() == 640 && gb->Get_Height() == 512;
}

static inline int Pitch(GraphicViewPortClass& vp)
{
    return vp.Get_Pitch() + vp.Get_XAdd() + vp.Get_Width();
}

int Amiga_Abs_Y(GraphicViewPortClass& vp, int y)
{
    return vp.Get_YPos() + y;
}

uint8_t* Amiga_Row(GraphicViewPortClass& vp, int y)
{
    int half = (vp.Get_YPos() + y) >> 1;
    return reinterpret_cast<uint8_t*>(vp.Get_Offset()) + (intptr_t)(half - vp.Get_YPos()) * Pitch(vp);
}

int Amiga_Pair(int p, bool pv, int q, bool qv, bool trans, const uint8_t* ghost)
{
    if (trans) {
        pv = pv && p != 0;
        qv = qv && q != 0;
    }
    if (!pv && !qv) {
        return -1;
    }
    if (!pv) {
        return q;
    }
    if (!qv) {
        return p;
    }
    if (p == q) {
        return p;
    }
    if (ghost) {
        bool gp = ghost[p] != 0xFF;
        bool gq = ghost[q] != 0xFF;
        if (gp && gq) {
            return p;
        }
        if (gp) {
            return q;
        }
        if (gq) {
            return p;
        }
    }
    return Amiga_Blend_Pair((unsigned char)p, (unsigned char)q);
}

void Amiga_Half_Blit(GraphicViewPortClass& vp,
                     int x,
                     int y,
                     int w,
                     int h,
                     const uint8_t* src,
                     int src_pitch,
                     bool trans)
{
    if (x < 0) {
        src -= x;
        w += x;
        x = 0;
    }
    if (y < 0) {
        src -= (intptr_t)y * src_pitch;
        h += y;
        y = 0;
    }
    w = std::min(w, vp.Get_Width() - x);
    h = std::min(h, vp.Get_Height() - y);
    if (w <= 0 || h <= 0) {
        return;
    }

    int abs0 = Amiga_Abs_Y(vp, y);
    int abs1 = abs0 + h - 1;
    for (int r = abs0 >> 1; r <= (abs1 >> 1); ++r) {
        int ra = 2 * r - abs0;
        int rb = ra + 1;
        bool av = ra >= 0;
        bool bv = rb < h;
        const uint8_t* a = src + (intptr_t)(av ? ra : 0) * src_pitch;
        const uint8_t* b = src + (intptr_t)(bv ? rb : 0) * src_pitch;
        uint8_t* d = Amiga_Row(vp, 2 * r - vp.Get_YPos()) + x;
        for (int i = 0; i < w; ++i) {
            int c = Amiga_Pair(a[i], av, b[i], bv, trans);
            if (c >= 0) {
                d[i] = (uint8_t)c;
            }
        }
    }
}

uint8_t* Amiga_Temp(int which, int size)
{
    static std::vector<uint8_t> buf[2];
    std::vector<uint8_t>& b = buf[which & 1];
    if ((int)b.size() < size) {
        b.resize(size);
    }
    return b.data();
}
#endif
