/*
** Native AGA display and input for the Amiga build (no SDL).
**
** Opens a PAL Hires 640x256 screen with 8 bitplanes and a backdrop window
** that receives the mouse and keyboard. The game draws chunky 8-bit pixels;
** Amiga_Screen_Show converts them to bitplanes (C2P). Plain C so that the
** Amiga NDK headers stay out of the game's C++ code.
*/
#ifndef AMIGA_SCREEN_H_INCLUDED
#define AMIGA_SCREEN_H_INCLUDED

#ifdef __cplusplus
extern "C" {
#endif

enum
{
    AMIGA_EVENT_KEY = 1,    /* code = Amiga raw key code (0x00-0x7f) */
    AMIGA_EVENT_BUTTON = 2, /* code = 0 left, 1 right, 2 middle */
    AMIGA_EVENT_FOCUS = 3,  /* up = 0 gained, 1 lost */
};

struct AmigaEvent
{
    int type;
    int code;
    int up; /* 1 for key or button release */
    int x;  /* mouse position on the screen (640x256) */
    int y;
};

/* Returns 0 on failure and leaves a reason in Amiga_Screen_Error(). */
/*
** Opens the screen: 640x256 PAL Hires (the 640x512 game, row pairs halved) or 320x200
** Lores (the DOS game, NTSC if available).
*/
int Amiga_Screen_Open(int width, int height);

/* Game rows per screen row: 2 for the halved Hires screen, 1 for Lores. */
int Amiga_Screen_Y_Scale(void);

/* The display mode ID the screen was opened with. */
unsigned long Amiga_Screen_Display_ID(void);

/* 32-pixel groups on the whole screen. */
unsigned long Amiga_Screen_Groups(void);
void Amiga_Screen_Close(void);
const char* Amiga_Screen_Error(void);

/* 256 colors, 3 bytes each (8-bit R, G, B). */
void Amiga_Screen_Palette(const unsigned char* rgb);

/*
** Converts the screen's chunky pixels (rows pitch bytes apart) to the bitplanes. Only 32-pixel
** groups that changed since the last call are converted. pitch must be a multiple of 4.
*/
void Amiga_Screen_Show(const unsigned char* chunky, int pitch);

/*
** Shows a loading box with text and a bar (percent 0-100) on a black screen, drawn
** straight into the bitplanes with its own palette. Until it is removed (percent < 0) the
** game's frames and palette are held back. text must stay valid.
*/
void Amiga_Screen_Loading(int percent, const char* text);

/* 32-pixel groups converted by the last Amiga_Screen_Show (of 20 x 256 = 5120). */
void Amiga_Screen_Read(unsigned char* out);

/* Which C2P is used (AMIGA_C2P=c picks the C one), and the AMIGA_C2P_BENCH test. */
const char* Amiga_Screen_C2P_Name(void);
int Amiga_Screen_C2P_Bench(void (*log)(const char* text));
long Amiga_Screen_First_Mode_Error(void);

/*
** Shows only the top `rows` rows of the game picture, centred with black above and below
** (0 or the screen height: the whole picture). Mouse coordinates follow.
*/
void Amiga_Screen_Set_View(int rows);
int Amiga_Screen_View_Y(void);
/* Do the bitplanes match the last shown image (so a Show of the same image does nothing)? */
int Amiga_Screen_Shadow_Valid(void);
int Amiga_Screen_View_H(void); /* shown picture rows: 256, or 200 for the menus */

/*
** Side selection (intro.cpp, 320-pixel screens with contiguous bitplanes): the noise frames
** are copied into a second bitplane buffer and switched in with ChangeScreenBuffer, the
** text band below is converted with c2p_rect into both buffers, and the pointer is shown
** as sprites 2-5 (two attached pairs, 15 colours from one colour bank) that the VBlank
** server moves at 50 Hz. The normal Show does nothing meanwhile.
** Pick_Bank: the 16-colour bank (1-15) whose colours 1-15 the noise uses least (hist: pixel
** count per palette index); remap moves those colours to the nearest other one. Returns
** the bank's first register for Begin.
*/
int Amiga_Side_Pick_Bank(const unsigned long* hist, const unsigned char* rgb, unsigned char* remap);
int Amiga_Side_Begin(int bank_base, const unsigned char* pointer, int w, int h, int hotx, int hoty, const unsigned char* rgb);
int Amiga_Side_Active(void);
const char* Amiga_Side_Error(void); /* why Begin returned 0 */
int Amiga_Side_Bank(void); /* -1: no sprite pointer */
void Amiga_Side_Sprite_Results(int* r); /* GetSprite results for sprites 2-5 */
void Amiga_Side_Pointer(int visible, const unsigned char* pointer, int w, int h, int hotx, int hoty, const unsigned char* rgb);
void Amiga_Side_Frame(const void* planar, int y, int rows);
void Amiga_Side_Text(const unsigned char* chunky, int pitch, int y);
void Amiga_Side_End(void);
/*
** Videos (320-pixel screens with contiguous bitplanes and two bitmaps): Begin clears both
** bitmaps; Frame converts rows chunky.. (pitch 320) to picture rows y..y+rows-1 with
** Kalms' full-screen C2P into the hidden bitmap and shows it from the next vertical blank;
** End hands the screen back to Show. Begin returns 0 (and Error says why) when the screen
** does not allow it: the video then goes the normal way. AMIGA_VIDEO_C2P_OFF=1 turns it off.
*/
int Amiga_Video_Begin(void);
int Amiga_Video_Active(void);
const char* Amiga_Video_Error(void);
void Amiga_Video_Frame(const unsigned char* chunky, int pitch, int y, int rows);
void Amiga_Video_End(void);
/* Since Begin: frames converted, time in the C2P, and time waiting for the hidden bitmap. */
void Amiga_Video_Stats(unsigned long* frames, unsigned long* c2p_us, unsigned long* wait_us);
/* The game's current pointer shape (video_amiga.cpp); version changes with each new shape. */
const unsigned char* Amiga_Video_Cursor(int* w, int* h, int* hotx, int* hoty, unsigned* version);
/* Frame time meter (video_amiga.cpp): AMIGA_FPS=1 or the Help key. */
void Amiga_Fps_Toggle(void);

unsigned long Amiga_Screen_Changed_Groups(void);

/*
** The game moved the map rectangle (x, y, w, h; picture pixels) by dx, dy in its chunky
** page: the same move is made with the blitter, from the shown bitmap into the hidden
** one (shown after the next Show), and in the C2P's shadow copy. AMIGA_SCROLL_BLIT=0
** turns it off, AMIGA_DBUF_OFF=1 too (no second bitmap). Stats: blits started, moves not
** made, and the total time (microseconds) the CPU waited for the blitter and for the old
** bitmap to leave the screen.
*/
void Amiga_Screen_Scroll(int dx, int dy, int x, int y, int w, int h);
void Amiga_Screen_Scroll_Stats(unsigned long* blits, unsigned long* fallbacks, unsigned long* wait_us, unsigned long* safe_us);

/*
** Precomputed planar pictures, full screen width (the side-selection noise in intro.cpp).
** To_Planar converts `rows` chunky rows into Planar_Size bytes (plane after plane).
** Put_Planar copies such a picture into the bitplanes at picture row y and records
** `chunky` (the same picture) as shown, so the next frame only converts what differs
** from it. Returns 0 (nothing done) if the rows are outside the shown picture.
*/
long Amiga_Screen_Planar_Size(int width, int rows);
void Amiga_Screen_To_Planar(const unsigned char* chunky, int pitch, int width, int rows, void* planar);
int Amiga_Screen_Put_Planar(const void* planar, const unsigned char* chunky, int pitch, int y, int rows);
/* The software pointer's rectangle as last drawn (w 0: none); Put_Planar leaves it alone. */
void Amiga_Screen_Set_Cursor(int x, int y, int w, int h);

/* Mouse position on the screen (640x256). */
void Amiga_Screen_Mouse(int* x, int* y);

/* Returns 1 and fills ev while there are input events. */
int Amiga_Screen_Event(struct AmigaEvent* ev);

/* Waits for the start of the next vertical blank. */
void Amiga_Screen_Wait_VBlank(void);

/*
** The FMODE value graphics.library put in the display's copper list (bits 0-1: bitplane
** fetch 1x/2x/2x/4x), or -1 if none was found. Plane address of plane i for logging.
*/
int Amiga_Screen_FMode(void);
unsigned long Amiga_Screen_Plane(int i);
int Amiga_Screen_Bytes_Per_Row(void);

/* Microseconds from the E-clock (timer.device), for measurements. Wraps after 71 minutes. */
unsigned long Amiga_Timer_Us(void);
/* The same without wrapping, for the game's clocks. */
unsigned long long Amiga_Timer_Us64(void);
/* Sleeps for us microseconds with timer.device (libnix usleep has 20 ms steps). */
void Amiga_Sleep_Us(unsigned long us);

/*
** Waiting between game ticks (see amiga_screen.c). Amiga_Sync_Wait sleeps until the next
** vertical blank or until tick_us from the first call has passed (the timer request stays
** armed until it fires or Amiga_Sync_Cancel), and says which came.
*/
#define AMIGA_SYNC_VBLANK 1
#define AMIGA_SYNC_TICK   2
unsigned Amiga_Sync_Wait(long long tick_us);
void Amiga_Sync_Cancel(void);
/* Sleeps until the next vertical blank (WaitTOF if the signal could not be set up). */
void Amiga_Sync_Wait_VBlank(void);
/* Has a vertical blank come since the last check or wait? Clears it; never waits. */
int Amiga_Sync_VBlank_Passed(void);

#ifdef __cplusplus
}
#endif

#endif
