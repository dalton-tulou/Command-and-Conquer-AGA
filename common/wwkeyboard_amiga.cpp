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
** Native Amiga keyboard and mouse input (replaces wwkeyboard_sdl1.cpp on AmigaOS).
**
** The game's VK_ codes are SDL 1.2 key symbols (SDL1_BUILD, header only), so
** Amiga raw key codes are translated to those.
*/

#include "macros.h"
#include <string.h>
#include "wwkeyboard.h"
#include "video.h"
#include "settings.h"
#include "amiga_screen.h"

#ifdef NETWORKING
void Process_Network(); /* wsproto.cpp: the null-modem transport (amiga_serial.cpp) */
#endif

void Focus_Loss();
void Focus_Restore();

class WWKeyboardClassAmiga : public WWKeyboardClass
{
public:
    virtual void Fill_Buffer_From_System(void);
    virtual KeyASCIIType To_ASCII(unsigned short key);

private:
    bool shift[2] = {false, false};
};

/* Amiga raw key code (US layout) to SDL 1.2 key symbol; 0 = no key. */
static const unsigned short rawkey_to_sdl[0x80] = {
    /* 0x00 */ SDLK_BACKQUOTE, SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7,
    /* 0x08 */ SDLK_8, SDLK_9, SDLK_0, SDLK_MINUS, SDLK_EQUALS, SDLK_BACKSLASH, 0, SDLK_KP0,
    /* 0x10 */ SDLK_q, SDLK_w, SDLK_e, SDLK_r, SDLK_t, SDLK_y, SDLK_u, SDLK_i,
    /* 0x18 */ SDLK_o, SDLK_p, SDLK_LEFTBRACKET, SDLK_RIGHTBRACKET, 0, SDLK_KP1, SDLK_KP2, SDLK_KP3,
    /* 0x20 */ SDLK_a, SDLK_s, SDLK_d, SDLK_f, SDLK_g, SDLK_h, SDLK_j, SDLK_k,
    /* 0x28 */ SDLK_l, SDLK_SEMICOLON, SDLK_QUOTE, SDLK_BACKSLASH, 0, SDLK_KP4, SDLK_KP5, SDLK_KP6,
    /* 0x30 */ SDLK_LESS, SDLK_z, SDLK_x, SDLK_c, SDLK_v, SDLK_b, SDLK_n, SDLK_m,
    /* 0x38 */ SDLK_COMMA, SDLK_PERIOD, SDLK_SLASH, 0, SDLK_KP_PERIOD, SDLK_KP7, SDLK_KP8, SDLK_KP9,
    /* 0x40 */ SDLK_SPACE, SDLK_BACKSPACE, SDLK_TAB, SDLK_KP_ENTER, SDLK_RETURN, SDLK_ESCAPE, SDLK_DELETE, SDLK_INSERT,
    /* 0x48 */ SDLK_PAGEUP, SDLK_PAGEDOWN, SDLK_KP_MINUS, SDLK_F11, SDLK_UP, SDLK_DOWN, SDLK_RIGHT, SDLK_LEFT,
    /* 0x50 */ SDLK_F1, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8,
    /* 0x58 */ SDLK_F9, SDLK_F10, 0, 0, SDLK_KP_DIVIDE, SDLK_KP_MULTIPLY, SDLK_KP_PLUS, SDLK_HELP,
    /* 0x60 */ SDLK_LSHIFT, SDLK_RSHIFT, SDLK_CAPSLOCK, SDLK_LCTRL, SDLK_LALT, SDLK_RALT, SDLK_LSUPER, SDLK_RSUPER,
    /* 0x68 */ 0, 0, 0, 0, 0, 0, 0, SDLK_F12,
    /* 0x70 */ SDLK_HOME, SDLK_END, 0, 0, 0, 0, 0, 0,
    /* 0x78 */ 0, 0, 0, 0, 0, 0, 0, 0,
};

/* NewMouse wheel raw key codes. */
#define RAWKEY_WHEEL_UP   0x7a
#define RAWKEY_WHEEL_DOWN 0x7b
#define RAWKEY_HELP       0x5f

void WWKeyboardClassAmiga::Fill_Buffer_From_System(void)
{
    AmigaEvent ev;

#ifdef NETWORKING
    Process_Network();
#endif

    while (!Is_Buffer_Full() && Amiga_Screen_Event(&ev)) {
        switch (ev.type) {
        case AMIGA_EVENT_KEY:
            if (ev.code == RAWKEY_WHEEL_UP || ev.code == RAWKEY_WHEEL_DOWN) {
                if (!ev.up) {
                    unsigned short key = ev.code == RAWKEY_WHEEL_UP ? VK_MOUSEWHEEL_UP : VK_MOUSEWHEEL_DOWN;
                    Put_Mouse_Message(key, ev.x, ev.y * Amiga_Screen_Y_Scale(), false);
                    Put_Mouse_Message(key, ev.x, ev.y * Amiga_Screen_Y_Scale(), true);
                }
            } else if (ev.code == RAWKEY_HELP) {
                if (!ev.up) {
                    Amiga_Fps_Toggle(); /* Help: frame time meter; the game has no use for the key */
                }
            } else if (rawkey_to_sdl[ev.code]) {
                if (ev.code == 0x60 || ev.code == 0x61) {
                    shift[ev.code - 0x60] = !ev.up;
                }
                Put_Key_Message(rawkey_to_sdl[ev.code], ev.up != 0);
            }
            break;
        case AMIGA_EVENT_BUTTON: {
            static const unsigned short buttons[3] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON};
            Put_Mouse_Message(buttons[ev.code], ev.x, ev.y * Amiga_Screen_Y_Scale(), ev.up != 0);
        } break;
        case AMIGA_EVENT_FOCUS:
            if (ev.up) {
                Focus_Loss();
            } else {
                Focus_Restore();
            }
            break;
        }
    }
}

/*
** The key codes are SDL 1.2 key symbols, which for printable keys are the ASCII code
** of the unshifted character (US layout, as rawkey_to_sdl). sdl_keymap is indexed by
** SDL2 scan codes and does not fit them.
*/
KeyASCIIType WWKeyboardClassAmiga::To_ASCII(unsigned short key)
{
    if (key & WWKEY_RLS_BIT) {
        return KA_NONE;
    }

    key &= 0xFF; // drop all mods

    /*
    ** Return, backspace, tab and escape are characters too: the message editor (lobby and
    ** game chat) sends on KA_RETURN. Their SDL 1.2 symbols are their ASCII codes.
    */
    if (key == SDLK_RETURN || key == SDLK_BACKSPACE || key == SDLK_TAB || key == SDLK_ESCAPE) {
        return (KeyASCIIType)key;
    }

    if (key < ' ' || key > '~') {
        return KA_NONE;
    }
    if (!shift[0] && !shift[1]) {
        return (KeyASCIIType)key;
    }
    if (key >= 'a' && key <= 'z') {
        return (KeyASCIIType)(key - 'a' + 'A');
    }

    static const char plain[] = "`1234567890-=[]\\;',./<";
    static const char shifted[] = "~!@#$%^&*()_+{}|:\"<>?>";
    const char* p = strchr(plain, key);
    return (KeyASCIIType)(p ? shifted[p - plain] : key);
}

WWKeyboardClass* CreateWWKeyboardClass(void)
{
    return new WWKeyboardClassAmiga;
}
