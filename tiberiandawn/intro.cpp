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

/* $Header:   F:\projects\c&c\vcs\code\intro.cpv   1.6   16 Oct 1995 16:50:18   JOE_BOSTIC  $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : INTRO.H                                                      *
 *                                                                                             *
 *                   Programmer : Barry W. Green                                               *
 *                                                                                             *
 *                   Start Date : May 8, 1995                                                  *
 *                                                                                             *
 *                  Last Update : May 8, 1995  [BWG]                                           *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "function.h"
#include "textblit.h"
#include "common/vqatask.h"
#include "common/vqaloader.h"
#include "common/settings.h"
#ifdef __amigaos__
#include "common/amiga_screen.h"
#include "common/amiga_stats.h"
#endif
#if defined(__amigaos__) && !defined(REMASTER_BUILD)
void Animate_Score_Objs();
#endif

#ifndef DEMO
// From conquer.cpp
int MixFileHandler(VQAHandle* vqa, int action, void* buffer, int nbytes);

#ifndef REMASTER_BUILD
VQAHandle* Open_Movie(const char* name)
{
    if (!Debug_Quiet && Get_Digi_Handle() != -1) {
        AnimControl.OptionFlags |= VQAOPTF_AUDIO;
    } else {
        AnimControl.OptionFlags &= ~VQAOPTF_AUDIO;
    }

    VQAHandle* vqa = VQA_Alloc();
    if (vqa) {
        VQA_Init(vqa, MixFileHandler);

        if (VQA_Open(vqa, name, &AnimControl) != 0) {
            VQA_Free(vqa);
            vqa = 0;
        }
    }
    return (vqa);
}
#endif //(0)

#if defined(__amigaos__) && !defined(REMASTER_BUILD)
/*
** Amiga: the side-selection noise (CHOOSE.WSA, 30 frames of 320x156 that change almost
** every pixel) is decoded once into chunky and planar copies in fast RAM (about 3 MB).
** Each frame is then copied into PseudoSeenBuff and straight into the bitplanes, with no
** LCW/XOR decoding and no C2P per frame.
** With Amiga_Side_Begin (amiga_screen.c) the frames go into a second bitplane buffer that
** is switched in every third vertical blank (16.7 fps on PAL; the original waits 3 ticks
** of 60 Hz, 20 fps), the text below (rows 180-199) is converted per changed 32-pixel
** column, and the pointer is a sprite moved at 50 Hz. The 15 colours of one palette bank
** are taken for the pointer: the noise's pixels in that bank are moved to the nearest
** other colour when the frames are loaded.
*/
enum
{
    SIDE_ANIM_Y = 22,
    SIDE_ANIM_H = 156,
    SIDE_ANIM_W = 320
};

struct AmigaSideFrames
{
    int count;
    long planar_size;
    unsigned char* chunky; /* count * SIDE_ANIM_W * SIDE_ANIM_H */
    unsigned char* planar; /* count * planar_size */
    int bank_base;         /* sprite colour bank for the pointer (0: none) */
};

static void Amiga_Free_Side_Frames(AmigaSideFrames& f)
{
    free(f.chunky);
    free(f.planar);
    f.chunky = NULL;
    f.planar = NULL;
    f.count = 0;
}

static bool Amiga_Load_Side_Frames(void* anim, AmigaSideFrames& f, const unsigned char* const* keep, int nkeep)
{
    f.bank_base = 0;
    f.count = 0;
    f.chunky = NULL;
    f.planar = NULL;
    if (!anim || SeenBuff.Get_Width() != SIDE_ANIM_W || getenv("AMIGA_SIDE_PLANAR_OFF")) {
        return false;
    }
    int count = Get_Animation_Frame_Count(anim);
    long frame_size = (long)SIDE_ANIM_W * SIDE_ANIM_H;
    f.planar_size = Amiga_Screen_Planar_Size(SIDE_ANIM_W, SIDE_ANIM_H);
    f.chunky = (unsigned char*)malloc(count * frame_size);
    f.planar = (unsigned char*)malloc(count * f.planar_size);
    if (!f.chunky || !f.planar) {
        Amiga_Free_Side_Frames(f);
        return false;
    }
    unsigned long t0 = Amiga_Timer_Us();
    unsigned char* page = (unsigned char*)SysMemPage.Get_Offset();
    int pitch = SysMemPage.Get_Width() + SysMemPage.Get_XAdd() + SysMemPage.Get_Pitch();
    static unsigned long hist[256];
    memset(hist, 0, sizeof(hist));
    for (int i = 0; i < count; i++) {
        Animate_Frame(anim, SysMemPage, i);
        unsigned char* c = f.chunky + i * frame_size;
        for (int y = 0; y < SIDE_ANIM_H; y++) {
            memcpy(c + y * SIDE_ANIM_W, page + (SIDE_ANIM_Y + y) * pitch, SIDE_ANIM_W);
        }
        for (long p = 0; p < frame_size; p++) {
            hist[c[p]]++;
        }
    }
    /* The text's colours (and black) must keep their registers. */
    for (int k = 0; k < nkeep; k++) {
        for (int j = 0; j < 16; j++) {
            hist[keep[k][j]] += 0x1000000UL;
        }
    }
    hist[0] += 0x1000000UL;
    unsigned char remap[256];
    f.bank_base = getenv("AMIGA_SIDE_SPRITE_OFF") ? 0 : Amiga_Side_Pick_Bank(hist, Palette, remap);
    unsigned long moved = 0;
    if (f.bank_base) {
        for (int k = 1; k < 16; k++) {
            moved += hist[f.bank_base + k];
        }
    }
    for (int i = 0; i < count; i++) {
        unsigned char* c = f.chunky + i * frame_size;
        if (f.bank_base && moved) {
            for (long p = 0; p < frame_size; p++) {
                c[p] = remap[c[p]];
            }
        }
        Amiga_Screen_To_Planar(c, SIDE_ANIM_W, SIDE_ANIM_W, SIDE_ANIM_H, f.planar + i * f.planar_size);
    }
    DBG_INFO("Side selection: colour bank %d for the pointer, %lu of %ld noise pixels moved to other colours",
             f.bank_base / 16,
             moved,
             (long)count * frame_size);
    SysMemPage.Clear();
    f.count = count;
    DBG_INFO("Side selection: %d noise frames decoded and converted to planar in %lu ms",
             count,
             (Amiga_Timer_Us() - t0) / 1000);
    return true;
}

/* Shows frame i: into PseudoSeenBuff (like the original blit) and into the bitplanes. */
static void Amiga_Show_Side_Frame(AmigaSideFrames& f, int i)
{
    const unsigned char* c = f.chunky + (long)i * SIDE_ANIM_W * SIDE_ANIM_H;
    unsigned char* dst = (unsigned char*)PseudoSeenBuff->Get_Offset();
    int pitch = PseudoSeenBuff->Get_Width() + PseudoSeenBuff->Get_XAdd() + PseudoSeenBuff->Get_Pitch();
    for (int y = 0; y < SIDE_ANIM_H; y++) {
        memcpy(dst + (SIDE_ANIM_Y + y) * pitch, c + y * SIDE_ANIM_W, SIDE_ANIM_W);
    }
    if (Amiga_Side_Active()) {
        Amiga_Side_Frame(f.planar + i * f.planar_size, SIDE_ANIM_Y, SIDE_ANIM_H);
    } else {
        Amiga_Screen_Put_Planar(f.planar + i * f.planar_size, c, SIDE_ANIM_W, SIDE_ANIM_Y, SIDE_ANIM_H);
    }
}

/* Pointer sprite: shape from the game's current pointer, shown while the mouse is. */
static void Amiga_Side_Update_Pointer(bool force)
{
    static unsigned last_version;
    int w, h, hx, hy;
    unsigned version;
    const unsigned char* raw = Amiga_Video_Cursor(&w, &h, &hx, &hy, &version);
    bool reshape = raw && (force || version != last_version);
    last_version = version;
    Amiga_Side_Pointer(!Get_Mouse_State() && raw, reshape ? raw : NULL, w, h, hx, hy, Palette);
}

/*
** Instead of Call_Back_Delay(3): waits for the given number of vertical blanks; at each
** one music and sound, the letters of the text, and the pointer.
*/
static void Amiga_Side_Wait(int vblanks)
{
    enum
    {
        TEXT_Y = 180,
        TEXT_ROWS = 20
    };
    for (int i = 0; i < vblanks; i++) {
        {
            AMIGA_TIME(AMIGA_T_SLEEP);
            Amiga_Sync_Wait_VBlank();
        }
        Call_Back();
        Animate_Score_Objs();
        /* The letters as Call_Back_Delay draws them: on black, from TextPrintBuffer. */
        if (HidPage.Lock()) {
            unsigned char* p = (unsigned char*)HidPage.Get_Offset();
            int pitch = HidPage.Get_Width() + HidPage.Get_XAdd() + HidPage.Get_Pitch();
            for (int y = 0; y < TEXT_ROWS; y++) {
                memset(p + (TEXT_Y + y) * pitch, 0, 320);
            }
            HidPage.Unlock();
        }
        BlitList.Update();
        if (HidPage.Lock()) {
            unsigned char* p = (unsigned char*)HidPage.Get_Offset();
            int pitch = HidPage.Get_Width() + HidPage.Get_XAdd() + HidPage.Get_Pitch();
            Amiga_Side_Text(p + TEXT_Y * pitch, pitch, TEXT_Y);
            HidPage.Unlock();
        }
        Amiga_Side_Update_Pointer(false);
    }
}
#endif

/***********************************************************************************************
 * Choose_Side -- play the introduction movies, select house                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   5/08/1995 BWG : Created.                                                                  *
 *=============================================================================================*/
void Choose_Side(void)
{
#ifdef REMASTER_BUILD
    // static char const _yellowpal[]={0x0,0x0,0xC9,0x0,0xBA,0x0,0x93,0x0,0x61,0x0,0x0,0x0,0x0,0x0,0xEE,0x0};
    // static char const _redpal[]   ={0x0,0x0,0xA8,0x0,0xD9,0x0,0xDA,0x0,0xE1,0x0,0x0,0x0,0x0,0x0,0xD4,0x0};
    // static char const _graypal[]  ={0x0,0x0,0x17,0x0,0x10,0x0,0x12,0x0,0x14,0x0,0x0,0x0,0x0,0x0,0x1C,0x0};

    // PG_TO_FIX
    // Chose GDI
    Whom = HOUSE_GOOD;
    ScenPlayer = SCEN_PLAYER_GDI;
    return;

#else

    static unsigned char const _yellowpal_win[] = {
        0x0, 0xC9, 0xBA, 0x93, 0x61, 0xEE, 0xee, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0, 0x0};
    static unsigned char const _redpal_win[] = {
        0x0, 0xa8, 0xd9, 0xda, 0xe1, 0xd4, 0xDA, 0x0, 0xE1, 0x0, 0x0, 0x0, 0x0, 0x0, 0xD4, 0x0};
    static unsigned char const _graypal_win[] = {
        0x0, 0x17, 0x10, 0x12, 0x14, 0x1c, 0x12, 0x1c, 0x14, 0x0, 0x0, 0x0, 0x0, 0x0, 0x1C, 0x0};
    /*
    ** 320x200 uses the DOS score font SCOREFNT.FNT, whose letters are in colours 8, 6, 4, 2
    ** and 14 (top row to bottom); the other palettes are the Windows ones for 12GRNGRD.FNT
    ** (colours 2-5). The DOS palettes are those of C&C for DOS.
    */
    static unsigned char const _yellowpal_dos[] = {
        0x0, 0x0, 0xC9, 0x0, 0xBA, 0x0, 0x93, 0x0, 0x61, 0x0, 0x0, 0x0, 0x0, 0x0, 0xEE, 0x0};
    static unsigned char const _redpal_dos[] = {
        0x0, 0x0, 0xA8, 0x0, 0xD9, 0x0, 0xDA, 0x0, 0xE1, 0x0, 0x0, 0x0, 0x0, 0x0, 0xD4, 0x0};
    static unsigned char const _graypal_dos[] = {
        0x0, 0x0, 0x17, 0x0, 0x10, 0x0, 0x12, 0x0, 0x14, 0x0, 0x0, 0x0, 0x0, 0x0, 0x1C, 0x0};
    bool dos_font = !Get_Resolution_Factor();
    unsigned char const* _yellowpal = dos_font ? _yellowpal_dos : _yellowpal_win;
    unsigned char const* _redpal = dos_font ? _redpal_dos : _redpal_win;
    unsigned char const* _graypal = dos_font ? _graypal_dos : _graypal_win;

    void* anim;
    VQAHandle *gdibrief = 0, *nodbrief = 0;
    void const *staticaud, *oldfont;
    void const *speechg, *speechn, *speech;
    int statichandle, speechhandle, speechplaying = 0;
    int oldfontxspacing = FontXSpacing;
    int setpalette = 0;
    int gdi_start_palette;
    int scale_factor = Get_Resolution_Factor() + 1;

    TextPrintBuffer = new GraphicBufferClass(SeenBuff.Get_Width(), SeenBuff.Get_Height(), (void*)NULL);
    TextPrintBuffer->Clear();
    BlitList.Clear();
    PseudoSeenBuff = new GraphicBufferClass(320, 200, (void*)NULL);
    int frame = 0, endframe = 255, selection = 0, lettersdone = 0;

    Hide_Mouse();
    /* Change to the six-point font for Text_Print */
    oldfont = Set_Font(ScoreFontPtr);

    Call_Back();

    staticaud = Load_Alloc_Data(CCFileClass("STRUGGLE.AUD"));
    speechg = Load_Alloc_Data(CCFileClass("GDI_SLCT.AUD"));
    speechn = Load_Alloc_Data(CCFileClass("NOD_SLCT.AUD"));

    //	staticaud = MFCD::Retrieve("STRUGGLE.AUD");
    //	speechg = MFCD::Retrieve("GDI_SLCT.AUD");
    //	speechn = MFCD::Retrieve("NOD_SLCT.AUD");

    if (Special.IsFromInstall) {
        VisiblePage.Clear();
        PreserveVQAScreen = 1;
        Play_Movie("INTRO2", THEME_NONE, false);
        BreakoutAllowed = true;
    }

    // anim = Open_Animation("CHOOSE.WSA",NULL,0L,(WSAOpenType)(WSA_OPEN_FROM_MEM | WSA_OPEN_TO_PAGE),Palette);
#ifdef __amigaos__
    /* Amiga: read the whole file at once instead of 4 seeks and ~52 KB per frame. */
    anim = Open_Animation("CHOOSE.WSA", NULL, 0L, (WSAOpenType)(WSA_OPEN_FROM_MEM | WSA_OPEN_TO_PAGE), Palette);
    AmigaSideFrames side_frames;
    const unsigned char* const side_keep[] = {_yellowpal, _redpal, _graypal};
    if (Amiga_Load_Side_Frames(anim, side_frames, side_keep, 3)) {
        Close_Animation(anim);
        anim = NULL;
    }
    int anim_frame_count = side_frames.count ? side_frames.count : Get_Animation_Frame_Count(anim);
#else
    anim = Open_Animation("CHOOSE.WSA", NULL, 0L, (WSAOpenType)(WSA_OPEN_FROM_DISK | WSA_OPEN_TO_PAGE), Palette);
    int anim_frame_count = Get_Animation_Frame_Count(anim);
#endif
    Call_Back();
    InterpolationPaletteChanged = true;
    InterpolationPalette = Palette;
    Read_Interpolation_Palette("SIDES.PAL");

    nodbrief = Open_Movie("NOD1PRE.VQA");
    gdi_start_palette = Load_Interpolated_Palettes("NOD1PRE.VQP");
    Call_Back();
    gdibrief = Open_Movie("GDI1.VQA");
    Load_Interpolated_Palettes("GDI1.VQP", true);

    WWMouse->Erase_Mouse(&HidPage, true);
    HiddenPage.Clear();
    PseudoSeenBuff->Clear();
    SysMemPage.Clear();
    // if (!Special.IsFromInstall) {
    VisiblePage.Clear();
    Set_Palette(Palette);
    //} else {
    // setpalette = 1;
    //}

#ifdef __amigaos__
    if (side_frames.count && Amiga_Side_Begin(side_frames.bank_base, NULL, 0, 0, 0, 0, Palette)) {
        Amiga_Side_Update_Pointer(true);
        int got[4];
        Amiga_Side_Sprite_Results(got);
        DBG_INFO("Side selection: double buffer on, pointer %s (GetSprite 2-5: %d %d %d %d)",
                 Amiga_Side_Bank() >= 0 ? "as sprites 2-5" : "not shown (no sprites)",
                 got[0], got[1], got[2], got[3]);
    } else if (side_frames.count) {
        DBG_INFO("Side selection: no double buffer (%s)", Amiga_Side_Error());
    }
#endif
    statichandle = Play_Sample(staticaud, 255, 64);
    CountDownTimerClass sample_timer;
    sample_timer.Set(0x3f);
    Alloc_Object(new ScorePrintClass(TXT_GDI_NAME, 0, 180, _yellowpal));
#ifdef FRENCH
    Alloc_Object(new ScorePrintClass(TXT_GDI_NAME2, 0, 187, _yellowpal));
#endif
    Alloc_Object(new ScorePrintClass(TXT_NOD_NAME, 180, 180, _redpal));

#ifdef GERMAN
    Alloc_Object(new ScorePrintClass(TXT_SEL_TRANS, 57, 190, _graypal));
#else
#ifdef FRENCH
    Alloc_Object(new ScorePrintClass(TXT_SEL_TRANS, 103, 194, _graypal));
#else
    Alloc_Object(new ScorePrintClass(TXT_SEL_TRANS, 103, 190, _graypal));
#endif
#endif
    Keyboard->Clear();

    while (Get_Mouse_State())
        Show_Mouse();

#ifdef __amigaos__
    unsigned long side_t0 = Amiga_Timer_Us();
    int side_shown = 0;
#endif
    while (endframe != frame || (speechplaying && Is_Sample_Playing(speech))) {
#ifdef __amigaos__
        side_shown++;
#endif
#ifdef __amigaos__
        if (side_frames.count) {
            if (setpalette) {
                Wait_Vert_Blank();
                Set_Palette(Palette);
                setpalette = 0;
            }
            Amiga_Show_Side_Frame(side_frames, frame++);
        } else
#endif
        {
            Animate_Frame(anim, SysMemPage, frame++);
            if (setpalette) {
                Wait_Vert_Blank();
                Set_Palette(Palette);
                setpalette = 0;
            }
            SysMemPage.Blit(*PseudoSeenBuff, 0, 22, 0, 22, 320, 156);
        }

        /*
        ** If the sample has stopped or is about to then restart it
        */
        if (!Is_Sample_Playing(staticaud) || !sample_timer.Time()) {
            Stop_Sample(statichandle);
            statichandle = Play_Sample(staticaud, 255, 64);
            sample_timer.Set(0x3f);
        }
#ifdef __amigaos__
        if (Amiga_Side_Active()) {
            Amiga_Side_Wait(3);
        } else
#endif
            Call_Back_Delay(3); // delay only if haven't clicked

        /* keep the mouse hidden until the letters are thru printing */
        if (!lettersdone) {
            lettersdone = true;
            for (int i = 0; i < MAXSCOREOBJS; i++)
                if (ScoreObjs[i])
                    lettersdone = 0;
            if (lettersdone) {
                Show_Mouse();
            }
        }
        if (frame >= anim_frame_count)
            frame = 0;
        if (Keyboard->Check() && endframe == 255) {
            if ((Keyboard->Get() & 0x10FF) == KN_LMOUSE) {
                if ((Keyboard->MouseQY > 48 * scale_factor) && (Keyboard->MouseQY < 150 * scale_factor)) {
                    if ((Keyboard->MouseQX > 18 * scale_factor) && (Keyboard->MouseQX < 148 * scale_factor)) {
                        // Chose GDI
                        Whom = HOUSE_GOOD;
                        ScenPlayer = SCEN_PLAYER_GDI;
                        endframe = 0;
                        speechhandle = Play_Sample(speechg);
                        speechplaying = true;
                        speech = speechg;
                    } else if ((Keyboard->MouseQX > 160 * scale_factor) && (Keyboard->MouseQX < 300 * scale_factor)) {
                        // Chose Nod
                        selection = 1;
                        endframe = 14;
                        Whom = HOUSE_BAD;
                        ScenPlayer = SCEN_PLAYER_NOD;
                        speechhandle = Play_Sample(speechn);
                        speechplaying = true;
                        speech = speechn;
                    }
                }
            }
        }
    }

#ifdef __amigaos__
    Amiga_Side_End();
#endif
    Stop_Sample(statichandle);
    Hide_Mouse();
#ifdef __amigaos__
    {
        unsigned long ms = (Amiga_Timer_Us() - side_t0) / 1000;
        DBG_INFO("Side selection: %d frames in %lu ms (%lu.%lu fps, %s)",
                 side_shown,
                 ms,
                 ms ? side_shown * 1000UL / ms : 0UL,
                 ms ? side_shown * 10000UL / ms % 10 : 0UL,
                 side_frames.count ? "planar" : "WSA");
    }
    Amiga_Free_Side_Frames(side_frames);
    if (anim)
#endif
        Close_Animation(anim);

    // erase the "choose side" text
    PseudoSeenBuff->Fill_Rect(0, 180, 319, 199, 0);
    SeenBuff.Fill_Rect(0, 180 * scale_factor, 319 * scale_factor, 199 * scale_factor, 0);
    Interpolate_2X_Scale(PseudoSeenBuff, &SeenBuff, "SIDES.PAL", Settings.Video.InterpolationMode);
    Keyboard->Clear();
    SysMemPage.Clear();

    /*
    ** Skip the briefings if we're in special mode.
    */
    if (Special.IsJurassic && AreThingiesEnabled) {
        if (nodbrief) {
            VQA_Close(nodbrief);
            VQA_Free(nodbrief);
            nodbrief = NULL;
        }
        if (gdibrief) {
            VQA_Close(gdibrief);
            VQA_Free(gdibrief);
            gdibrief = NULL;
        }
    }

    /* play the scenario 1 briefing movie */
    if (Whom == HOUSE_GOOD) {
        if (nodbrief) {
            VQA_Close(nodbrief);
            VQA_Free(nodbrief);
        }
        if (gdibrief) {
            PaletteCounter = gdi_start_palette;
#ifdef __amigaos__
            Amiga_Movie_Begin(gdibrief);
#endif
            VQA_Play(gdibrief, VQAMODE_RUN);
#ifdef __amigaos__
            Amiga_Movie_End();
#endif
            VQA_Close(gdibrief);
            VQA_Free(gdibrief);
        }
    } else {
        if (gdibrief) {
            VQA_Close(gdibrief);
            VQA_Free(gdibrief);
        }
        if (nodbrief) {
#ifdef __amigaos__
            Amiga_Movie_Begin(nodbrief);
#endif
            VQA_Play(nodbrief, VQAMODE_RUN);
#ifdef __amigaos__
            Amiga_Movie_End();
#endif
            VQA_Close(nodbrief);
            VQA_Free(nodbrief);
        }
    }

    Free_Interpolated_Palettes();
    Set_Primary_Buffer_Format();
    /* get rid of all the animating objects */
    for (int i = 0; i < MAXSCOREOBJS; i++)
        if (ScoreObjs[i]) {
            delete ScoreObjs[i];
            ScoreObjs[i] = 0;
        }

    if (Whom == HOUSE_GOOD) {
        /*
        ** Make sure the screen's fully clear after the movie plays
        */
        VisiblePage.Clear();
        memset(BlackPalette, 0x01, 768);
        Set_Palette(BlackPalette);
        memset(BlackPalette, 0x00, 768);
    } else {
        PreserveVQAScreen = 1;
    }
    Free(staticaud);
    Free(speechg);
    Free(speechn);

    Set_Font(oldfont);
    FontXSpacing = oldfontxspacing;

    delete PseudoSeenBuff;
    delete TextPrintBuffer;
    TextPrintBuffer = NULL;
    BlitList.Clear();

#endif
}
#endif
