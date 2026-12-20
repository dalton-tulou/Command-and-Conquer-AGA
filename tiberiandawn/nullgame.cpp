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
** Null-modem game against another machine on a serial cable, the original's way, so the
** other side may be a PC running C&C for DOS (v1.22).
**
** The connect test and the host and join dialogs are EA's (NULLDLG.CPP, never compiled
** in the remaster), with the Windows modem code left out, and the host starting the game
** at once on OK, as DOS v1.22 does (no READY_TO_GO). Port settings come from the Shell
** arguments or tool types (amiga_env.c), not from a settings dialog.
*/
#include "function.h"
#include "nullmgr.h"
#ifdef __amigaos__
#include "common/amiga_serial.h"
#else
#include "common/tcpserial.h"
#endif
#include "common/framelimit.h"

#include <stdint.h>
#include <time.h>

/* The packets' Version: what DOS v1.22 sends; it refuses a game with any other. */
#define NULLMODEM_VERSION 2

//
// how much time (ticks) to go by before thinking other system
// is not responding.
//
#define PACKET_SENDING_TIMEOUT 1800
#define PACKET_CANCEL_TIMEOUT  900

//
// how much time (ticks) to go by before sending another packet
// of game options or serial connect.
//
#define PACKET_RETRANS_TIME 30
#define PACKET_REDRAW_TIME  60

#define SHOW_MONO 0


static int Serial_Host_Dialog(void);

/*
** Is this received packet a game event rather than a settings packet? EA's dialogs read
** the first byte as an event type, which on x86 is the low byte of Command; on the
** 68k it is the high byte, so look at Command instead.
*/
static bool Is_Event_Packet(const SerialPacketType* packet)
{
    return packet->Command < SERIAL_CONNECT || packet->Command >= SERIAL_LAST_COMMAND;
}
static int Serial_Join_Dialog(void);

static SerialPacketType SendPacket;
/* Room for whatever comes in, events too (Get_Message). */
struct ReceiveBufferType : SerialPacketType
{
    char Room[NULLMODEM_RECEIVE_MAX - sizeof(SerialPacketType)];
};
static ReceiveBufferType ReceivePacket;
char TheirName[MPLAYER_NAME_MAX];
unsigned char TheirColor;
HousesType TheirHouse;
unsigned char TheirID;

#ifdef __amigaos__
static AmigaSerialPort SerialPort;
#else
/* The native build's cable: a TCP line (common/tcpserial.h). */
static TcpSerialPort SerialPort;
#endif

/*
** The automatic test (tools/nullmodem-test.sh): with VC_NULLMODEM_AUTO set, the game goes
** straight to the null-modem connection, the host starts as soon as the other side has
** answered, both sides give random orders, and the game ends after a number of frames.
** VC_NULLMODEM_AUTO is a list of words, such as "frames=3000 seed=7 ghosts=1".
*/
static bool AutoRead = false;
static const char* AutoText = NULL;

bool Null_Auto(void)
{
    if (!AutoRead) {
        AutoText = getenv("VC_NULLMODEM_AUTO");
        AutoRead = true;
    }
    return AutoText != NULL;
}

int Null_Auto_Value(const char* name, int value)
{
    if (!Null_Auto()) {
        return value;
    }
    size_t len = strlen(name);
    for (const char* p = AutoText; (p = strstr(p, name)) != NULL; p += len) {
        if ((p == AutoText || p[-1] == ' ') && p[len] == '=') {
            return atoi(p + len + 1);
        }
    }
    return value;
}

/*
** Opens the serial port and starts the null-modem manager on it. Shows why in a
** message box if the port does not open.
*/
static bool Init_Null_Modem(void)
{
#ifdef __amigaos__
    if (!SerialPort.Open()) {
        char text[160];
        snprintf(text,
                 sizeof(text),
                 "%s\r(%s unit %d)",
                 SerialPort.Error(),
                 Amiga_Serial_Device,
                 Amiga_Serial_Unit);
        WWMessageBox().Process(text);
        return false;
    }
    NullModem.Init(&SerialPort);
    return true;
#else
    const char* spec = getenv("VC_NULLMODEM_TCP");
    if (spec == NULL || !SerialPort.Open(spec)) {
        printf("null modem: %s\n", spec == NULL ? "no VC_NULLMODEM_TCP" : SerialPort.Error());
        WWMessageBox().Process(spec == NULL ? "No serial port (VC_NULLMODEM_TCP)" : SerialPort.Error());
        return false;
    }
    NullModem.Init(&SerialPort);
    return true;
#endif
}

void Shutdown_Modem(void)
{
    NullModem.Shutdown();
    SerialPort.Close();
}

/*
** Another game over the cable that is still connected: the host and join dialogs again.
** Closes the port if the player backs out.
*/
int Null_Modem_Again(void)
{
    if (ModemGameToPlay == MODEM_NULL_HOST) {
        return Serial_Host_Dialog();
    }
    return Serial_Join_Dialog();
}

/*
** The null-modem button of the multiplayer menu: connect, then host or join. Returns
** GAME_NULL_MODEM with the game set up, or GAME_NORMAL if it did not come about.
*/
GameType Null_Modem_Game(void)
{
    /* The Amiga does not read the scenario names at start-up; the dialogs need them. */
    if (MPlayerFilenum.Count() == 0) {
        Read_Scenario_Descriptions();
    }
    /* Name, colour and side from CONQUER.INI, as the skirmish button does. */
    Read_MultiPlayer_Settings();
    /* Log the game's random draws, to compare with DOS C&C (dosrand.h). */
    DosRandTrace = true;
    if (!Init_Null_Modem()) {
        return GAME_NORMAL;
    }
    int rc = Test_Null_Modem();
    if (Null_Auto()) {
        printf("null modem: connection test %d\n", rc);
    }
    switch (rc) {
    case 1:
        ModemGameToPlay = MODEM_NULL_HOST;
        if (Serial_Host_Dialog()) {
            return GAME_NULL_MODEM;
        }
        break;
    case 2:
        ModemGameToPlay = MODEM_NULL_JOIN;
        if (Serial_Join_Dialog()) {
            return GAME_NULL_MODEM;
        }
        break;
    case 3:
        WWMessageBox().Process(TXT_MODEM_OR_LOOPBACK);
        break;
    default:
        break;
    }
    /* The dialogs close the port themselves when they give up; the test does not. */
    Shutdown_Modem();
    return GAME_NORMAL;
}

void Modem_Signoff(void)
{
    unsigned long starttime;
    EventClass event;

    if (!PlaybackGame) {
        /*------------------------------------------------------------------------
		Send a sign-off packet
		------------------------------------------------------------------------*/
        event.Type = EventClass::EXIT;
        NullModem.Send_Message(&event, sizeof(EventClass), 0);
        NullModem.Send_Message(&event, sizeof(EventClass), 0);

        starttime = WinTickCount.Time();
        while ((WinTickCount.Time() - starttime) < 30) {
            NullModem.Service();
        }
    }
}

/***************************************************************************
 * Test_Null_Modem -- Null-Modem test routine                              *
 *                                                                         *
 * INPUT:                                                                  *
 *		none.																						*
 *                                                                         *
 * OUTPUT:                                                                 *
 *		0 = failure to connect; 1 = I'm the game owner, 2 = I'm not				*
 *                                                                         *
 * WARNINGS:                                                               *
 *		none.																						*
 *                                                                         *
 * HISTORY:                                                                *
 *   04/29/1995 BRR : Created.                                             *
 *=========================================================================*/
int Test_Null_Modem(void)
{
    int factor = (SeenBuff.Get_Width() == 320) ? 1 : 2;
    /*........................................................................
	Button Enumerations
	........................................................................*/
    enum
    {
        BUTTON_CANCEL = 100,
    };

    /*........................................................................
	Dialog variables
	........................................................................*/
    bool process = true; // process while true
    KeyNumType input;

    int retval;
    unsigned long starttime;
    int packetlen;

    int x, y, width, height; // dialog dimensions
    char buffer[80 * 3];

    /*........................................................................
	Buttons
	........................................................................*/
    GadgetClass* commands; // button list

    /*
	**	Determine the dimensions of the text to be used for the dialog box.
	**	These dimensions will control how the dialog box looks.
	*/
    strcpy(buffer, Text_String(TXT_WAITING_CONNECT));
    Fancy_Text_Print(TXT_NONE, 0, 0, TBLACK, TBLACK, TPF_6PT_GRAD | TPF_NOSHADOW);
    Format_Window_String(buffer, 200 * factor, width, height);

    width = MAX(width, 50 * factor);
    width += 40 * factor;
    height += 60 * factor;

    x = (320 * factor - width) / 2;
    y = (200 * factor - height) / 2;

    TextButtonClass cancelbtn(BUTTON_CANCEL,
                              TXT_CANCEL,
                              TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                              x + ((width - (String_Pixel_Width(Text_String(TXT_CANCEL)) + 8 * factor)) >> 1),
                              y + height - (FontHeight + FontYSpacing + 2 * factor) - 5 * factor);

    /*
	------------------------------- Initialize -------------------------------
	*/
    Set_Logic_Page(SeenBuff);
    process = true;

    /*
	............................ Create the list .............................
	*/
    commands = &cancelbtn;

    commands->Flag_List_To_Redraw();

    /*
	............................ Draw the dialog .............................
	*/
    Hide_Mouse();
    Load_Title_Screen(TitlePicture, &HidPage, Palette);
    Blit_Hid_Page_To_Seen_Buff();

    Dialog_Box(x, y, width, height);
    Draw_Caption(TXT_NONE, x, y, width);

    Fancy_Text_Print(
        buffer, x + 20 * factor, y + 25 * factor, CC_GREEN, TBLACK, TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

    commands->Draw_All();
    while (Get_Mouse_State() > 0)
        Show_Mouse();


    /*------------------------------------------------------------------------
	Check for a packet.  If we detect one, the other system has already been
	started.  Wait 1/2 sec for him to receive my ACK, then exit with success.
	Note: The initial time must be a little longer than the resend delay.
		Just in case we just missed the packet.
	------------------------------------------------------------------------*/
    starttime = WinTickCount.Time();
    while (WinTickCount.Time() - starttime < 80) {
        NullModem.Service();
        if (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {
            if (ReceivePacket.Command == SERIAL_CONNECT) {
                //Smart_Printf( "Received SERIAL_CONNECT %d, ID %d \n", ReceivePacket.Seed, ReceivePacket.ID );
                starttime = WinTickCount.Time();
                while (WinTickCount.Time() - starttime < 30)
                    NullModem.Service();
                process = false;
                retval = 2;
                break;
            }
        }
    }

    /*------------------------------------------------------------------------
	Send a packet across.  As long as Num_Send() is non-zero, the other system
	hasn't received it yet.
	------------------------------------------------------------------------*/
    if (process) {
        memset(&SendPacket, 0, sizeof(SerialPacketType));
        SendPacket.Command = SERIAL_CONNECT;
        //
        // put time from start of game for determining the host in case of tie.
        //
        SendPacket.Seed = WinTickCount.Time();
        SendPacket.ID = (unsigned char)(uintptr_t)buffer; // address of buffer for more uniqueness.

        //Smart_Printf( "Sending SERIAL_CONNECT %d, ID %d \n", SendPacket.Seed, SendPacket.ID );
        NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);

        starttime = WinTickCount.Time();
        while (WinTickCount.Time() - starttime < 80) {
            NullModem.Service();
            if (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {
                if (ReceivePacket.Command == SERIAL_CONNECT) {
                    //Smart_Printf( "Received2 SERIAL_CONNECT %d, ID %d \n", ReceivePacket.Seed, ReceivePacket.ID );
                    starttime = WinTickCount.Time();
                    while (WinTickCount.Time() - starttime < 30)
                        NullModem.Service();

                    //
                    // whoever has the highest time is the host
                    //
                    if (ReceivePacket.Seed > SendPacket.Seed) {
                        process = false;
                        retval = 2;
                    } else {
                        if (ReceivePacket.Seed == SendPacket.Seed) {
                            if (ReceivePacket.ID > SendPacket.ID) {
                                process = false;
                                retval = 2;
                            } else
                                //
                                // if they are equal then it's a loopback cable or a modem
                                //
                                if (ReceivePacket.ID == SendPacket.ID) {
                                    process = false;
                                    retval = 3;
                                }
                        }
                    }

                    break;
                }
            }
        }
    }

    starttime = WinTickCount.Time();

    /*
	-------------------------- Main Processing Loop --------------------------
	*/
    while (process) {

        /*
		** If we have just received input focus again after running in the background then
		** we need to redraw.
		*/
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            commands->Draw_All();
        }

        /*
		........................ Invoke game callback .........................
		*/
        Call_Back();
        Frame_Limiter();

        /*
		........................... Get user input ............................
		*/
        input = commands->Input();

        /*
		............................ Process input ............................
		*/
        switch (input) {
        case (KN_ESC):
        case (BUTTON_CANCEL | KN_BUTTON):
            //Smart_Printf( "Canceled waiting for SERIAL_CONNECT\n" );
            retval = 0;
            process = false;
            break;

        default:
            break;
        }
        /*.....................................................................
		Service the connection.
		.....................................................................*/
        NullModem.Service();
        if (NullModem.Num_Send() == 0) {
            //Smart_Printf( "No more messages to send.\n" );
            if (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {
                if (ReceivePacket.Command == SERIAL_CONNECT) {
                    //Smart_Printf( "Received3 SERIAL_CONNECT %d, ID %d \n", ReceivePacket.Seed, ReceivePacket.ID );
                    starttime = WinTickCount.Time();
                    while (WinTickCount.Time() - starttime < 30)
                        NullModem.Service();

                    //
                    // whoever has the highest time is the host
                    //
                    if (ReceivePacket.Seed > SendPacket.Seed) {
                        process = false;
                        retval = 2;
                    } else {

                        if (ReceivePacket.Seed == SendPacket.Seed) {
                            if (ReceivePacket.ID > SendPacket.ID) {
                                process = false;
                                retval = 2;
                            } else {

                                //
                                // if they are equal then it's a loopback cable or a modem
                                //
                                if (ReceivePacket.ID == SendPacket.ID) {
                                    process = false;
                                    retval = 3;
                                }
                            }
                        }
                    }

                } else {
                    retval = 0;
                    process = false;
                }
            } else {
                retval = 1;
                process = false;
            }
        }

        if (WinTickCount.Time() - starttime > 3600) { // only wait 1 minute
            retval = 0;
            process = false;
        }
    } /* end of while */

    return (retval);
}

/***************************************************************************
 * Reconnect_Modem -- allows user to reconnect										*
 *                                                                         *
 * INPUT:                                                                  *
 *		none.																						*
 *                                                                         *
 * OUTPUT:                                                                 *
 *		0 = failure to connect; 1 = connect OK											*
 *                                                                         *
 * WARNINGS:                                                               *
 *		none.																						*
 *                                                                         *
 * HISTORY:                                                                *
 *   04/29/1995 BRR : Created.                                             *
 *=========================================================================*/
static int Serial_Host_Dialog(void)
{
    int factor = (SeenBuff.Get_Width() == 320) ? 1 : 2;
    /*........................................................................
	Dialog & button dimensions
	........................................................................*/
    int d_dialog_w = 290 * factor;                      // dialog width
    int d_dialog_h = 190 * factor;                      // dialog height
    int d_dialog_x = ((320 * factor - d_dialog_w) / 2); // dialog x-coord
    int d_dialog_y = ((200 * factor - d_dialog_h) / 2); // dialog y-coord
    int d_dialog_cx = d_dialog_x + (d_dialog_w / 2);    // center x-coord

    int d_txt6_h = 6 * factor + 1; // ht of 6-pt text
    int d_margin1 = 5 * factor;    // margin width/height
    int d_margin2 = 2 * factor;    // margin width/height

    int d_name_w = 70 * factor;
    int d_name_h = 9 * factor;
    int d_name_x = d_dialog_x + 108 * factor;
    int d_name_y = d_dialog_y + d_margin1 + d_txt6_h + d_txt6_h + d_margin1;

    int d_credits_w = ((CREDITSBUF_MAX - 1) * 6 * factor) + 3 * factor;
    int d_credits_h = 9 * factor;
    int d_credits_x = d_name_x;
    int d_credits_y = d_name_y + d_name_h + d_margin2;

    int d_gdi_w = 30 * factor;
    int d_gdi_h = 9 * factor;
    int d_gdi_x = d_dialog_cx + (d_dialog_w / 4);
    int d_gdi_y = d_dialog_y + d_margin1 + d_txt6_h + d_txt6_h + d_margin1;

    int d_nod_w = 30 * factor;
    int d_nod_h = 9 * factor;
    int d_nod_x = d_gdi_x + d_gdi_w + (d_margin1 / 2);
    int d_nod_y = d_gdi_y;

    int d_color_w = 10 * factor;
    int d_color_h = 9 * factor;
    int d_color_y = d_gdi_y + d_gdi_h + d_margin2;

    int d_opponent_x = d_name_x;
    int d_opponent_y = d_color_y + d_color_h + d_margin2;

    int d_scenariolist_w = 182 * factor;
    int d_scenariolist_h = 27 * factor;
    int d_scenariolist_x = d_dialog_cx - (d_scenariolist_w / 2);
    int d_scenariolist_y = d_opponent_y + d_txt6_h + 3 * factor + d_txt6_h;

    // d_count_x is calculated below after other enums
    int d_count_w = 25 * factor;
    int d_count_h = 7 * factor;
    int d_count_y = d_scenariolist_y + d_scenariolist_h + d_margin2;

    // d_level_x is calculated below after other enums
    int d_level_w = 25 * factor;
    int d_level_h = 7 * factor;
    int d_level_y = d_count_y;

#if (GERMAN | FRENCH)
    int d_bases_w = 120 * factor; //BGA:100;
#else
    int d_bases_w = 110 * factor;
#endif
    int d_bases_h = 9 * factor;
    int d_bases_x = d_dialog_cx - d_bases_w - d_margin2;
    int d_bases_y = d_count_y + d_count_h + d_margin2;

#if (GERMAN | FRENCH)
    int d_goodies_w = 120 * factor;
#else
    int d_goodies_w = 110 * factor;
#endif
    int d_goodies_h = 9 * factor;
    int d_goodies_x = d_dialog_cx + d_margin2;
    int d_goodies_y = d_bases_y;

    int d_count_x = d_dialog_cx - d_count_w - ((2 * 6 * factor) + 3 * factor)
                    - ((d_bases_w - ((13 * 6 * factor) + 3 * factor + d_count_w)) / 2) - d_margin2;

    int d_level_x = d_dialog_cx + (11 * 6 * factor) + ((d_goodies_w - ((13 * 6 * factor) + 3 * factor + d_level_w)) / 2)
                    + d_margin2;

#if (GERMAN | FRENCH)
    int d_tiberium_w = 120 * factor;
#else
    int d_tiberium_w = 110 * factor;
#endif
    int d_tiberium_h = 9 * factor;
    int d_tiberium_x = d_dialog_cx - d_bases_w - d_margin2;
    int d_tiberium_y = d_bases_y + d_bases_h + d_margin2;

#if (GERMAN | FRENCH)
    int d_ghosts_w = 120 * factor;
#else
    int d_ghosts_w = 110 * factor;
#endif
    int d_ghosts_h = 9 * factor;
    int d_ghosts_x = d_dialog_cx + d_margin2;
    int d_ghosts_y = d_tiberium_y;

    int d_ok_w = 45 * factor;
    int d_ok_h = 9 * factor;
    int d_ok_x = d_tiberium_x + (d_tiberium_w / 2) - (d_ok_w / 2);
    int d_ok_y = d_tiberium_y + d_tiberium_h + d_margin1;

    int d_cancel_w = 45 * factor;
    int d_cancel_h = 9 * factor;
    int d_cancel_x = d_ghosts_x + (d_ghosts_w / 2) - (d_cancel_w / 2);
    int d_cancel_y = d_tiberium_y + d_tiberium_h + d_margin1;

    int d_message_w = d_dialog_w - (d_margin1 * 2);
    int d_message_h = 34 * factor;
    int d_message_x = d_dialog_x + d_margin1;
    int d_message_y = d_cancel_y + d_cancel_h + d_margin1;

    int d_send_w = 80 * factor;
    int d_send_h = 9 * factor;
    int d_send_x = d_dialog_cx - (d_send_w / 2);
    int d_send_y = d_message_y + d_message_h + d_margin2;

    /*........................................................................
	Button Enumerations
	........................................................................*/
    enum
    {
        BUTTON_NAME = 100,
        BUTTON_GDI,
        BUTTON_NOD,
        BUTTON_CREDITS,
        BUTTON_SCENARIOLIST,
        BUTTON_COUNT,
        BUTTON_LEVEL,
        BUTTON_BASES,
        BUTTON_TIBERIUM,
        BUTTON_GOODIES,
        BUTTON_GHOSTS,
        BUTTON_OK,
        BUTTON_CANCEL,
        BUTTON_SEND,
    };

    /*........................................................................
	Redraw values: in order from "top" to "bottom" layer of the dialog
	........................................................................*/
    typedef enum
    {
        REDRAW_NONE = 0,
        REDRAW_MESSAGE,
        REDRAW_COLORS,
        REDRAW_BUTTONS,
        REDRAW_BACKGROUND,
        REDRAW_ALL = REDRAW_BACKGROUND
    } RedrawType;

    /*........................................................................
	Dialog variables
	........................................................................*/
    RedrawType display = REDRAW_ALL; // redraw level
    bool process = true;             // process while true
    KeyNumType input;

    char namebuf[MPLAYER_NAME_MAX] = {0}; // buffer for player's name
    char credbuf[CREDITSBUF_MAX];         // for credit edit box
    int old_cred;                         // old value in credits buffer
    int transmit;                         // 1 = re-transmit new game options
    int cbox_x[] = {d_gdi_x,
                    d_gdi_x + d_color_w,
                    d_gdi_x + (d_color_w * 2),
                    d_gdi_x + (d_color_w * 3),
                    d_gdi_x + (d_color_w * 4),
                    d_gdi_x + (d_color_w * 5)};
    int parms_received = 0; // 1 = game options received
    int changed = 0;        // 1 = user has changed an option

    int rc;
    int recsignedoff = false;
    int i;
    int version;
    char txt[80];
    unsigned long starttime;
    unsigned long timingtime;
    unsigned long lastmsgtime;
    unsigned long lastredrawtime;
    unsigned long transmittime = 0;
    unsigned long theirresponsetime;
    int packetlen;
    static int first_time = 1;
    bool oppscorescreen = false;
    bool gameoptions = false;
    EventClass* event;                // event ptr
    unsigned long msg_timeout = 1200; // init to 20 seconds

    int message_length;
    int sent_so_far;
    unsigned short magic_number;
    unsigned short crc;
    bool ready_to_go = false;
    CountDownTimerClass ready_time;

    void const* up_button;
    void const* down_button;

    if (InMainLoop) {
        up_button = Hires_Retrieve("BTN-UP.SHP");
        down_button = Hires_Retrieve("BTN-DN.SHP");
    } else {
        up_button = Hires_Retrieve("BTN-UP2.SHP");
        down_button = Hires_Retrieve("BTN-DN2.SHP");
    }

    /*........................................................................
	Buttons
	........................................................................*/
    GadgetClass* commands; // button list

    EditClass name_edt(BUTTON_NAME,
                       namebuf,
                       MPLAYER_NAME_MAX,
                       TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                       d_name_x,
                       d_name_y,
                       d_name_w,
                       d_name_h,
                       EditClass::ALPHANUMERIC);

    TextButtonClass gdibtn(BUTTON_GDI,
                           TXT_G_D_I,
                           TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                           d_gdi_x,
                           d_gdi_y,
                           d_gdi_w,
                           d_gdi_h);

    TextButtonClass nodbtn(BUTTON_NOD,
                           TXT_N_O_D,
                           TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                           d_nod_x,
                           d_nod_y,
                           d_nod_w,
                           d_nod_h);

    EditClass credit_edt(BUTTON_CREDITS,
                         credbuf,
                         CREDITSBUF_MAX,
                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                         d_credits_x,
                         d_credits_y,
                         d_credits_w,
                         d_credits_h,
                         EditClass::ALPHANUMERIC);

    ListClass scenariolist(BUTTON_SCENARIOLIST,
                           d_scenariolist_x,
                           d_scenariolist_y,
                           d_scenariolist_w,
                           d_scenariolist_h,
                           TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                           up_button,
                           down_button);

    GaugeClass countgauge(BUTTON_COUNT, d_count_x, d_count_y, d_count_w, d_count_h);

    GaugeClass levelgauge(BUTTON_LEVEL, d_level_x, d_level_y, d_level_w, d_level_h);

    TextButtonClass basesbtn(BUTTON_BASES,
                             TXT_BASES_OFF,
                             TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                             d_bases_x,
                             d_bases_y,
                             d_bases_w,
                             d_bases_h);

    TextButtonClass tiberiumbtn(BUTTON_TIBERIUM,
                                TXT_TIBERIUM_OFF,
                                TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                                d_tiberium_x,
                                d_tiberium_y,
                                d_tiberium_w,
                                d_tiberium_h);

    TextButtonClass goodiesbtn(BUTTON_GOODIES,
                               TXT_CRATES_OFF,
                               TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                               d_goodies_x,
                               d_goodies_y,
                               d_goodies_w,
                               d_goodies_h);

    TextButtonClass ghostsbtn(BUTTON_GHOSTS,
                              TXT_AI_PLAYERS_OFF,
                              TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                              d_ghosts_x,
                              d_ghosts_y,
                              d_ghosts_w,
                              d_ghosts_h);

    TextButtonClass okbtn(
        BUTTON_OK, TXT_OK, TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW, d_ok_x, d_ok_y, d_ok_w, d_ok_h);

    TextButtonClass cancelbtn(BUTTON_CANCEL,
                              TXT_CANCEL,
                              TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                              //#if (GERMAN | FRENCH)
                              //		d_cancel_x, d_cancel_y);
                              //#else
                              d_cancel_x,
                              d_cancel_y,
                              d_cancel_w,
                              d_cancel_h);
    //#endif

    TextButtonClass sendbtn(BUTTON_SEND,
                            TXT_SEND_MESSAGE,
                            TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                            //#if (GERMAN | FRENCH)
                            //		d_send_x, d_send_y);
                            //#else
                            d_send_x,
                            d_send_y,
                            d_send_w,
                            d_send_h);
    //#endif

    /*
	------------------------- Build the button list --------------------------
	*/
    commands = &name_edt;
    gdibtn.Add_Tail(*commands);
    nodbtn.Add_Tail(*commands);
    credit_edt.Add_Tail(*commands);
    scenariolist.Add_Tail(*commands);
    countgauge.Add_Tail(*commands);
    levelgauge.Add_Tail(*commands);
    basesbtn.Add_Tail(*commands);
    tiberiumbtn.Add_Tail(*commands);
    goodiesbtn.Add_Tail(*commands);
    ghostsbtn.Add_Tail(*commands);
    okbtn.Add_Tail(*commands);
    cancelbtn.Add_Tail(*commands);
    sendbtn.Add_Tail(*commands);

    /*
	----------------------------- Various Inits ------------------------------
	*/
    /*........................................................................
	Init player name & house
	........................................................................*/
    MPlayerColorIdx = MPlayerPrefColor; // init my preferred color
    strcpy(namebuf, MPlayerName);       // set my name
    name_edt.Set_Text(namebuf, MPLAYER_NAME_MAX);
    name_edt.Set_Color(MPlayerTColors[MPlayerColorIdx]);

    if (MPlayerHouse == HOUSE_GOOD) {
        gdibtn.Turn_On();
    } else {
        nodbtn.Turn_On();
    }

    /*........................................................................
	Init scenario values, only the first time through
	........................................................................*/
    if (first_time) {
        MPlayerCredits = 3000; // init credits & credit buffer
        MPlayerBases = 1;      // init scenario parameters
        MPlayerTiberium = 0;
        MPlayerGoodies = 0;
        MPlayerGhosts = 0;
        Special.IsCaptureTheFlag = 0;
        MPlayerUnitCount = (MPlayerCountMax[MPlayerBases] + MPlayerCountMin[MPlayerBases]) / 2;
        first_time = 0;
    }
    if (Null_Auto()) {
        MPlayerCredits = Null_Auto_Value("credits", MPlayerCredits);
        MPlayerBases = Null_Auto_Value("bases", MPlayerBases);
        MPlayerTiberium = Null_Auto_Value("tiberium", 1);
        MPlayerGoodies = Null_Auto_Value("crates", 1);
        MPlayerGhosts = Null_Auto_Value("ghosts", 0);
        MPlayerUnitCount = Null_Auto_Value("units", MPlayerUnitCount);
        Options.GameSpeed = Null_Auto_Value("speed", 0);
    }

    /*........................................................................
	Init button states
	........................................................................*/
    if (MPlayerBases) {
        basesbtn.Turn_On();
        basesbtn.Set_Text(TXT_BASES_ON);
    }
    if (MPlayerTiberium) {
        tiberiumbtn.Turn_On();
        tiberiumbtn.Set_Text(TXT_TIBERIUM_ON);
    }
    if (MPlayerGoodies) {
        goodiesbtn.Turn_On();
        goodiesbtn.Set_Text(TXT_CRATES_ON);
    }
    if (MPlayerGhosts) {
        ghostsbtn.Turn_On();
        ghostsbtn.Set_Text(TXT_AI_PLAYERS_ON);
    }
    if (Special.IsCaptureTheFlag) {
        MPlayerGhosts = 0;
        ghostsbtn.Turn_On();
        ghostsbtn.Set_Text(TXT_CAPTURE_THE_FLAG);
    }

    sprintf(credbuf, "%d", MPlayerCredits);
    credit_edt.Set_Text(credbuf, CREDITSBUF_MAX);
    old_cred = MPlayerCredits;

    levelgauge.Set_Maximum(MPLAYER_BUILD_LEVEL_MAX - 1);
    levelgauge.Set_Value(BuildLevel - 1);

    countgauge.Set_Maximum(MPlayerCountMax[MPlayerBases] - MPlayerCountMin[MPlayerBases]);
    countgauge.Set_Value(MPlayerUnitCount - MPlayerCountMin[MPlayerBases]);

    /*........................................................................
	Init other scenario parameters
	........................................................................*/
    Special.IsTGrowth = MPlayerTiberium;
    Special.IsTSpread = MPlayerTiberium;
    transmit = 1;

    /*........................................................................
	Init scenario description list box
	........................................................................*/
    for (i = 0; i < MPlayerScenarios.Count(); i++) {
        scenariolist.Add_Item(strupr(MPlayerScenarios[i]));
    }
    ScenarioIdx = 0; // 1st scenario is selected

    /*........................................................................
	Init random-number generator, & create a seed to be used for all random
	numbers from here on out
	........................................................................*/
    srand((unsigned)time(NULL));
    Seed = rand();
    Seed = Null_Auto_Value("seed", Seed);
    if (Null_Auto()) {
        ScenarioIdx = Null_Auto_Value("scen", 0) % MPlayerFilenum.Count();
    }

    /*........................................................................
	Init the message display system
	........................................................................*/
    Messages.Init(d_message_x + 2 * factor, d_message_y + 2 * factor, 4, MAX_MESSAGE_LENGTH, d_txt6_h);

    Load_Title_Screen(TitlePicture, &HidPage, Palette);
    Blit_Hid_Page_To_Seen_Buff();
    Set_Palette(Palette);


/*
	---------------------------- Init Mono Output ----------------------------
	*/
#if (SHOW_MONO)
    NullModem.Configure_Debug(sizeof(CommHeaderType), sizeof(SerialCommandType), SerialPacketNames, 106);
    NullModem.Mono_Debug_Print(1);
#endif

    /*
	---------------------------- Processing loop -----------------------------
	*/
    NullModem.Reset_Response_Time(); // clear response time
    theirresponsetime = 10000;       // initialize to an invalid value
    timingtime = lastmsgtime = lastredrawtime = WinTickCount.Time();
    while (Get_Mouse_State() > 0)
        Show_Mouse();

    while (process) {

        /*
		** If we have just received input focus again after running in the background then
		** we need to redraw.
		*/
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            display = REDRAW_ALL;
        }

#if (SHOW_MONO)
        NullModem.Mono_Debug_Print(0);
#endif

        /*
		........................ Invoke game callback .........................
		*/
        Call_Back();
        Frame_Limiter();

        /*
		...................... Refresh display if needed ......................
		*/
        if (display) {
            Hide_Mouse();
            /*
			.................. Redraw backgound & dialog box ...................
			*/
            if (display >= REDRAW_BACKGROUND) {
                Dialog_Box(d_dialog_x, d_dialog_y, d_dialog_w, d_dialog_h);

                // init font variables

                Fancy_Text_Print(
                    TXT_NONE, 0, 0, TBLACK, TBLACK, TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                /*...............................................................
				Dialog & Field labels
				...............................................................*/
                Draw_Caption(TXT_HOST_SERIAL_GAME, d_dialog_x, d_dialog_y, d_dialog_w);

                Fancy_Text_Print(TXT_YOUR_NAME,
                                 d_name_x - 5 * factor,
                                 d_name_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_SIDE_COLON,
                                 d_gdi_x - 5 * factor,
                                 d_gdi_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_START_CREDITS_COLON,
                                 d_credits_x - 5 * factor,
                                 d_credits_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_COLOR_COLON,
                                 cbox_x[0] - 5 * factor,
                                 d_color_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_SCENARIOS,
                                 d_scenariolist_x + (d_scenariolist_w / 2),
                                 d_scenariolist_y - d_txt6_h,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_COUNT,
                                 d_count_x - 3 * factor,
                                 d_count_y,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_NOSHADOW | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_RIGHT);

                Fancy_Text_Print(TXT_LEVEL,
                                 d_level_x - 3 * factor,
                                 d_level_y,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_NOSHADOW | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_RIGHT);
            }

            /*..................................................................
			Draw the color boxes
			..................................................................*/
            if (display >= REDRAW_COLORS) {
                for (i = 0; i < MAX_MPLAYER_COLORS; i++) {
                    LogicPage->Fill_Rect(cbox_x[i] + 1 * factor,
                                         d_color_y + 1 * factor,
                                         cbox_x[i] + 1 * factor + d_color_w - 2 * factor,
                                         d_color_y + 1 * factor + d_color_h - 2 * factor,
                                         MPlayerGColors[i]);

                    if (i == MPlayerColorIdx) {
                        Draw_Box(cbox_x[i], d_color_y, d_color_w, d_color_h, BOXSTYLE_GREEN_DOWN, false);
                    } else {
                        Draw_Box(cbox_x[i], d_color_y, d_color_w, d_color_h, BOXSTYLE_GREEN_RAISED, false);
                    }
                }
            }

            /*..................................................................
			Draw the message:
			- Erase an old message first
			..................................................................*/
            if (display >= REDRAW_MESSAGE) {
                Draw_Box(d_message_x, d_message_y, d_message_w, d_message_h, BOXSTYLE_GREEN_BORDER, true);
                Messages.Draw();

                LogicPage->Fill_Rect(d_dialog_x + 2 * factor,
                                     d_opponent_y,
                                     d_dialog_x + d_dialog_w - 4 * factor,
                                     d_opponent_y + d_txt6_h,
                                     BLACK);

                if (parms_received) {
                    if (oppscorescreen) {
                        sprintf(txt, "%s", Text_String(TXT_WAITING_FOR_OPPONENT));

                        int txtwidth = String_Pixel_Width(txt);

                        Fancy_Text_Print(txt,
                                         d_dialog_cx - (txtwidth / 2),
                                         d_opponent_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                    } else {
                        Fancy_Text_Print(TXT_OPPONENT_COLON,
                                         d_opponent_x - 3 * factor,
                                         d_opponent_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (TheirHouse == HOUSE_GOOD) {
                            sprintf(txt, "%s %s", TheirName, Text_String(TXT_G_D_I));
                        } else {
                            sprintf(txt, "%s %s", TheirName, Text_String(TXT_N_O_D));
                        }

                        Fancy_Text_Print(txt,
                                         d_opponent_x,
                                         d_opponent_y,
                                         MPlayerTColors[TheirColor],
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                    }
                }

                sprintf(txt, "%d ", MPlayerUnitCount);
                Fancy_Text_Print(txt,
                                 d_count_x + d_count_w + 3 * factor,
                                 d_count_y,
                                 CC_GREEN,
                                 BLACK,
                                 TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                if (BuildLevel <= MPLAYER_BUILD_LEVEL_MAX) {
                    sprintf(txt, "%d ", BuildLevel);
                } else {
                    sprintf(txt, "**");
                }
                Fancy_Text_Print(txt,
                                 d_level_x + d_level_w + 3 * factor,
                                 d_level_y,
                                 CC_GREEN,
                                 BLACK,
                                 TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
            }

            /*
			.......................... Redraw buttons ..........................
			*/
            if (display >= REDRAW_BUTTONS) {
                commands->Flag_List_To_Redraw();
            }

            Show_Mouse();
            display = REDRAW_NONE;
        }

        /*
		........................... Get user input ............................
		*/
        input = commands->Input();
        /* The automatic test: OK as soon as the other side has sent its options and timing. */
        if (Null_Auto() && input == KN_NONE && gameoptions && theirresponsetime != 10000) {
            input = (KeyNumType)(BUTTON_OK | KN_BUTTON);
        }

        /*
		---------------------------- Process input ----------------------------
		*/
        switch (input) {
        /*------------------------------------------------------------------
			User clicks on a color button
			------------------------------------------------------------------*/
        case KN_LMOUSE:
            if (Keyboard->MouseQX > cbox_x[0] && Keyboard->MouseQX < (cbox_x[MAX_MPLAYER_COLORS - 1] + d_color_w)
                && Keyboard->MouseQY > d_color_y && Keyboard->MouseQY < (d_color_y + d_color_h)) {
                if (!ready_to_go) {
                    MPlayerPrefColor = (Keyboard->MouseQX - cbox_x[0]) / d_color_w;
                    MPlayerColorIdx = MPlayerPrefColor;
                    display = REDRAW_COLORS;

                    name_edt.Set_Color(MPlayerTColors[MPlayerColorIdx]);
                    name_edt.Flag_To_Redraw();
                    MPlayerCredits = atoi(credbuf);
                    strcpy(MPlayerName, namebuf);
                    transmit = 1;
                    changed = 1;
                }
            }
            break;

        /*------------------------------------------------------------------
			User edits the name field; retransmit new game options
			------------------------------------------------------------------*/
        case (BUTTON_NAME | KN_BUTTON):
            if (!ready_to_go) {
                credit_edt.Clear_Focus();
                credit_edt.Flag_To_Redraw();
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
                changed = 1;
            }
            break;

        /*------------------------------------------------------------------
			House Buttons: set the player's desired House
			------------------------------------------------------------------*/
        case (BUTTON_GDI | KN_BUTTON):
            if (!ready_to_go) {
                MPlayerHouse = HOUSE_GOOD;
                gdibtn.Turn_On();
                nodbtn.Turn_Off();
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        case (BUTTON_NOD | KN_BUTTON):
            if (!ready_to_go) {
                MPlayerHouse = HOUSE_BAD;
                gdibtn.Turn_Off();
                nodbtn.Turn_On();
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			User edits the credits value; retransmit new game options
			------------------------------------------------------------------*/
        case (BUTTON_CREDITS | KN_BUTTON):
            if (!ready_to_go) {
                name_edt.Clear_Focus();
                name_edt.Flag_To_Redraw();
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			New Scenario selected.
			------------------------------------------------------------------*/
        case (BUTTON_SCENARIOLIST | KN_BUTTON):
            if (scenariolist.Current_Index() != ScenarioIdx && !ready_to_go) {
                ScenarioIdx = scenariolist.Current_Index();
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			User adjusts max # units
			------------------------------------------------------------------*/
        case (BUTTON_COUNT | KN_BUTTON):
            if (!ready_to_go) {
                MPlayerUnitCount = countgauge.Get_Value() + MPlayerCountMin[MPlayerBases];
                if (display < REDRAW_MESSAGE)
                    display = REDRAW_MESSAGE;
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			User adjusts build level
			------------------------------------------------------------------*/
        case (BUTTON_LEVEL | KN_BUTTON):
            if (!ready_to_go) {
                BuildLevel = levelgauge.Get_Value() + 1;
                if (BuildLevel > MPLAYER_BUILD_LEVEL_MAX) // if it's pegged, max it out
                    BuildLevel = MPLAYER_BUILD_LEVEL_MAX;
                if (display < REDRAW_MESSAGE)
                    display = REDRAW_MESSAGE;
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			Toggle bases
			------------------------------------------------------------------*/
        case (BUTTON_BASES | KN_BUTTON):
            if (!ready_to_go) {
                if (MPlayerBases) {
                    MPlayerBases = 0;
                    basesbtn.Turn_Off();
                    basesbtn.Set_Text(TXT_BASES_OFF);
                    MPlayerUnitCount = Fixed_To_Cardinal(MPlayerCountMax[0] - MPlayerCountMin[0],
                                                         Cardinal_To_Fixed(MPlayerCountMax[1] - MPlayerCountMin[1],
                                                                           MPlayerUnitCount - MPlayerCountMin[1]))
                                       + MPlayerCountMin[0];
                } else {
                    MPlayerBases = 1;
                    basesbtn.Turn_On();
                    basesbtn.Set_Text(TXT_BASES_ON);
                    MPlayerUnitCount = Fixed_To_Cardinal(MPlayerCountMax[1] - MPlayerCountMin[1],
                                                         Cardinal_To_Fixed(MPlayerCountMax[0] - MPlayerCountMin[0],
                                                                           MPlayerUnitCount - MPlayerCountMin[0]))
                                       + MPlayerCountMin[1];
                }
                MPlayerCredits = atoi(credbuf);
                countgauge.Set_Maximum(MPlayerCountMax[MPlayerBases] - MPlayerCountMin[MPlayerBases]);
                countgauge.Set_Value(MPlayerUnitCount - MPlayerCountMin[MPlayerBases]);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
                display = REDRAW_ALL;
            }
            break;

        /*------------------------------------------------------------------
			Toggle tiberium
			------------------------------------------------------------------*/
        case (BUTTON_TIBERIUM | KN_BUTTON):
            if (!ready_to_go) {
                if (MPlayerTiberium) {
                    MPlayerTiberium = 0;
                    Special.IsTGrowth = 0;
                    Special.IsTSpread = 0;
                    tiberiumbtn.Turn_Off();
                    tiberiumbtn.Set_Text(TXT_TIBERIUM_OFF);
                } else {
                    MPlayerTiberium = 1;
                    Special.IsTGrowth = 1;
                    Special.IsTSpread = 1;
                    tiberiumbtn.Turn_On();
                    tiberiumbtn.Set_Text(TXT_TIBERIUM_ON);
                }
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			Toggle goodies
			------------------------------------------------------------------*/
        case (BUTTON_GOODIES | KN_BUTTON):
            if (!ready_to_go) {
                if (MPlayerGoodies) {
                    MPlayerGoodies = 0;
                    goodiesbtn.Turn_Off();
                    goodiesbtn.Set_Text(TXT_CRATES_OFF);
                } else {
                    MPlayerGoodies = 1;
                    goodiesbtn.Turn_On();
                    goodiesbtn.Set_Text(TXT_CRATES_ON);
                }
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			Toggle ghosts
			------------------------------------------------------------------*/
        case (BUTTON_GHOSTS | KN_BUTTON):
            if (!ready_to_go) {
                if (!MPlayerGhosts && !Special.IsCaptureTheFlag) { // ghosts OFF => ghosts ON
                    MPlayerGhosts = 1;
                    Special.IsCaptureTheFlag = 0;
                    ghostsbtn.Turn_On();
                    ghostsbtn.Set_Text(TXT_AI_PLAYERS_ON);
                } else if (MPlayerGhosts) { // ghosts ON => capture-flag
                    MPlayerGhosts = 0;
                    Special.IsCaptureTheFlag = 1;
                    ghostsbtn.Turn_On();
                    ghostsbtn.Set_Text(TXT_CAPTURE_THE_FLAG);
                } else if (Special.IsCaptureTheFlag) { // capture-flag => AI OFF
                    MPlayerGhosts = 0;
                    Special.IsCaptureTheFlag = 0;
                    ghostsbtn.Turn_Off();
                    ghostsbtn.Set_Text(TXT_AI_PLAYERS_OFF);
                }
                MPlayerCredits = atoi(credbuf);
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			OK: exit loop with true status
			------------------------------------------------------------------*/
        case (BUTTON_OK | KN_BUTTON):
            if (!ready_to_go) {
                //
                // make sure we got a game options packet from the other player
                //
                if (gameoptions) {
                    /* DOS v1.22 has no READY_TO_GO: GO follows at once. */
                    rc = true;
                    process = false;

                } else {
                    WWMessageBox().Process(TXT_ONLY_ONE, TXT_OOPS, NULL);
                    display = REDRAW_ALL;
                }
            }
            break;

        /*------------------------------------------------------------------
			CANCEL: send a SIGN_OFF, bail out with error code
			------------------------------------------------------------------*/
        case (KN_ESC):
            if (!ready_to_go) {
                if (Messages.Get_Edit_Buf() != NULL) {
                    Messages.Input(input);
                    if (display < REDRAW_MESSAGE)
                        display = REDRAW_MESSAGE;
                    break;
                }
            }
        case (BUTTON_CANCEL | KN_BUTTON):
            if (!ready_to_go) {
                process = false;
                rc = false;
            }
            break;

        /*------------------------------------------------------------------
			Default: manage the inter-player messages
			------------------------------------------------------------------*/
        default:
            if (ready_to_go)
                break;

            /*...............................................................
				F4/SEND/'M' = send a message
				...............................................................*/
            if (Messages.Get_Edit_Buf() == NULL) {
                if (input == KN_M || input == (BUTTON_SEND | KN_BUTTON) || input == KN_F4) {
                    memset(txt, 0, 80);

                    strcpy(txt, Text_String(TXT_MESSAGE)); // "Message:"

                    Messages.Add_Edit(MPlayerTColors[MPlayerColorIdx],
                                      TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                      txt,
                                      d_message_w - 70 * factor);
                    if (display < REDRAW_MESSAGE)
                        display = REDRAW_MESSAGE;

                    credit_edt.Clear_Focus();
                    credit_edt.Flag_To_Redraw();
                    name_edt.Clear_Focus();
                    name_edt.Flag_To_Redraw();

                    break;
                }
            } else {
                if (input == (BUTTON_SEND | KN_BUTTON)) {
                    input = KN_RETURN;
                }
            }

            /*...............................................................
				Manage the message system (get rid of old messages)
				...............................................................*/
            if (Messages.Manage()) {
                if (display < REDRAW_MESSAGE)
                    display = REDRAW_MESSAGE;
            }

            /*...............................................................
				Service keyboard input for any message being edited.
				...............................................................*/
            i = Messages.Input(input);

            /*...............................................................
				If 'Input' returned 1, it means refresh the message display.
				...............................................................*/
            if (i == 1) {
                Messages.Draw();
            }

            /*...............................................................
				If 'Input' returned 2, it means redraw the message display.
				...............................................................*/
            else if (i == 2) {
                if (display < REDRAW_MESSAGE)
                    display = REDRAW_MESSAGE;
            }

            /*...............................................................
				If 'input' returned 3, it means send the current message.
				...............................................................*/
            else if (i == 3) {
                long actual_message_size;
                char* the_string;

                sent_so_far = 0;
                magic_number = MESSAGE_HEAD_MAGIC_NUMBER;
                message_length = strlen(Messages.Get_Edit_Buf());
                crc = (unsigned short)(Calculate_CRC(Messages.Get_Edit_Buf(), message_length) & 0xffff);

                while (sent_so_far < message_length) {

                    SendPacket.Command = SERIAL_MESSAGE;
                    strcpy(SendPacket.Name, MPlayerName);
                    SendPacket.ID = Build_MPlayerID(MPlayerColorIdx, MPlayerHouse);
                    memcpy(SendPacket.Message, Messages.Get_Edit_Buf() + sent_so_far, COMPAT_MESSAGE_LENGTH - 5);

                    /*
						** Steve I's stuff for splitting message on word boundries
						*/
                    actual_message_size = COMPAT_MESSAGE_LENGTH - 5;

                    /* Start at the end of the message and find a space with 10 chars. */
                    the_string = SendPacket.Message;
                    while ((COMPAT_MESSAGE_LENGTH - 5) - actual_message_size < 10
                           && the_string[actual_message_size] != ' ') {
                        --actual_message_size;
                    }
                    if (the_string[actual_message_size] == ' ') {

                        /* Now delete the extra characters after the space (they musnt print) */
                        for (int i = 0; i < (COMPAT_MESSAGE_LENGTH - 5) - actual_message_size; i++) {
                            the_string[i + actual_message_size] = 0xff;
                        }
                    } else {
                        actual_message_size = COMPAT_MESSAGE_LENGTH - 5;
                    }

                    *(SendPacket.Message + COMPAT_MESSAGE_LENGTH - 5) = 0;
                    *((unsigned short*)(SendPacket.Message + COMPAT_MESSAGE_LENGTH - 4)) = magic_number;
                    *((unsigned short*)(SendPacket.Message + COMPAT_MESSAGE_LENGTH - 2)) = crc;

                    /*..................................................................
						Send the message
						..................................................................*/
                    NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);
                    NullModem.Service();

                    /*..................................................................
						Add the message to our own screen
						..................................................................*/
                    sprintf(txt, Text_String(TXT_FROM), MPlayerName, SendPacket.Message);
                    Messages.Add_Message(txt,
                                         MPlayerTColors[MPlayerColorIdx],
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                         1200,
                                         magic_number,
                                         crc);

                    magic_number++;
                    sent_so_far += actual_message_size; //COMPAT_MESSAGE_LENGTH-5;
                }

                if (display < REDRAW_MESSAGE)
                    display = REDRAW_MESSAGE;
            } /* end of send message */

        } /* end of input processing */

        /*---------------------------------------------------------------------
		Detect editing of the credits buffer, transmit new values to players
		---------------------------------------------------------------------*/
        if (atoi(credbuf) != old_cred) {
            old_cred = Bound(atoi(credbuf), 0, 9999);
            MPlayerCredits = old_cred;
            transmit = 1;
            sprintf(credbuf, "%d", MPlayerCredits);
            credit_edt.Set_Text(credbuf, CREDITSBUF_MAX);
        }

        /*---------------------------------------------------------------------
		Detect editing of the name buffer, transmit new values to players
		---------------------------------------------------------------------*/
        if (strcmp(namebuf, MPlayerName)) {
            strcpy(MPlayerName, namebuf);
            transmit = 1;
            changed = 1;
        }

        /*---------------------------------------------------------------------
		If our Transmit flag is set, we need to send out a game option packet.
		This message requires an ACK.  The first time through the loop, transmit
		should be set, so we send out our default options; we'll then send
		any changes we make to the defaults.
		---------------------------------------------------------------------*/
        if (transmit && (WinTickCount.Time() - transmittime) > PACKET_RETRANS_TIME) {
            SendPacket.Command = SERIAL_GAME_OPTIONS;
            strcpy(SendPacket.Name, MPlayerName);
            SendPacket.Version = NULLMODEM_VERSION;
            SendPacket.House = MPlayerHouse;
            SendPacket.Color = MPlayerColorIdx;

            SendPacket.Scenario = MPlayerFilenum[ScenarioIdx];

            SendPacket.Credits = MPlayerCredits;
            SendPacket.IsBases = MPlayerBases;
            SendPacket.IsTiberium = MPlayerTiberium;
            SendPacket.IsGoodies = MPlayerGoodies;
            SendPacket.IsGhosties = MPlayerGhosts;
            SendPacket.BuildLevel = BuildLevel;
            SendPacket.UnitCount = MPlayerUnitCount;
            SendPacket.Seed = Seed;
            SendPacket.Special = Special;
            SendPacket.GameSpeed = Options.GameSpeed;
            SendPacket.ID = ModemGameToPlay;

            NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);

            transmittime = WinTickCount.Time();
            transmit = 0;

            starttime = WinTickCount.Time();
            while ((NullModem.Num_Send() && ((WinTickCount.Time() - starttime) < PACKET_SENDING_TIMEOUT))) {
#if (SHOW_MONO)
                NullModem.Mono_Debug_Print(0);
#endif

                NullModem.Service();
                Keyboard->Check(); //Make sure the message loop gets called
            }
        }

        //
        // send a timing packet if enough time has gone by.
        //
        if ((WinTickCount.Time() - timingtime) > PACKET_TIMING_TIMEOUT) {
            SendPacket.Command = SERIAL_TIMING;
            SendPacket.ResponseTime = NullModem.Response_Time();
            SendPacket.ID = ModemGameToPlay;

            NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 0);
            timingtime = WinTickCount.Time();
        }

        /*---------------------------------------------------------------------
		Check for an incoming message
		---------------------------------------------------------------------*/
        while (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {
            // Smart_Printf( "received packet of length %d\n", packetlen );

            lastmsgtime = WinTickCount.Time();
            msg_timeout = 600; // reset timeout value to 10 seconds
                               // (only the 1st time through is 20 seconds)

            // are we getting our own packets back??

            if (ReceivePacket.Command >= SERIAL_CONNECT && ReceivePacket.Command < SERIAL_LAST_COMMAND
                && ReceivePacket.Command != SERIAL_MESSAGE && ReceivePacket.ID == ModemGameToPlay) {

                WWMessageBox().Process(TXT_SYSTEM_NOT_RESPONDING);

                // to skip the other system not responding msg
                lastmsgtime = WinTickCount.Time();

                process = false;
                rc = false;

                // say we did receive sign off to keep from sending one
                recsignedoff = true;
                break;
            }

            event = (EventClass*)&ReceivePacket;
            if (Is_Event_Packet(&ReceivePacket)) {
                if ((WinTickCount.Time() - lastredrawtime) > PACKET_REDRAW_TIME) {
                    lastredrawtime = WinTickCount.Time();
                    oppscorescreen = true;

                    if (display != REDRAW_ALL) {
                        display = REDRAW_MESSAGE;
                    }

                    //					display = REDRAW_MESSAGE;
                    parms_received = 1;
                }
            } else {
                switch (ReceivePacket.Command) {
                /*..................................................................
					Sign-off: Give the other machine time to receive my ACK, display a
					message, and exit.
					..................................................................*/
                case (SERIAL_SIGN_OFF):
                    // Smart_Printf( "received sign off\n" );
                    starttime = WinTickCount.Time();
                    while (WinTickCount.Time() - starttime < 60)
                        NullModem.Service();
                    WWMessageBox().Process(TXT_USER_SIGNED_OFF);

                    // to skip the other system not responding msg
                    lastmsgtime = WinTickCount.Time();

                    process = false;
                    rc = false;
                    recsignedoff = true;
                    break;

                /*..................................................................
					Game Options:  Store the other machine's name, color & house;
					If they've picked the same color as myself, re-transmit my settings
					to force him to choose a different color.  (Com_Show_Scenario_Dialog
					is responsible for ensuring the colors are different.)
					..................................................................*/
                case (SERIAL_GAME_OPTIONS):
                    // Smart_Printf( "received game options\n" );
                    oppscorescreen = false;
                    gameoptions = true;
                    strcpy(TheirName, ReceivePacket.Name);
                    TheirColor = ReceivePacket.Color;
                    TheirHouse = ReceivePacket.House;
                    transmit = 1;

                    parms_received = 1;
                    if (display != REDRAW_ALL) {
                        display = REDRAW_MESSAGE;
                    }
                    //						display = REDRAW_MESSAGE;

                    /*...............................................................
						Check the version number of the other system.
						...............................................................*/
                    version = NULLMODEM_VERSION;
                    if (ReceivePacket.Version > version) {
                        WWMessageBox().Process(TXT_YOURGAME_OUTDATED);

                        // to skip the other system not responding msg
                        lastmsgtime = WinTickCount.Time();

                        process = false;
                        rc = false;
                    } else {
                        if (ReceivePacket.Version < version) {
                            WWMessageBox().Process(TXT_DESTGAME_OUTDATED);

                            // to skip the other system not responding msg
                            lastmsgtime = WinTickCount.Time();

                            process = false;
                            rc = false;
                        }
                    }
                    break;

                /*..................................................................
					Incoming message: add to our list
					..................................................................*/
                case (SERIAL_MESSAGE):
                    // Smart_Printf( "received serial message\n" );
                    oppscorescreen = false;
                    sprintf(txt, Text_String(TXT_FROM), ReceivePacket.Name, ReceivePacket.Message);
                    magic_number = *((unsigned short*)(ReceivePacket.Message + COMPAT_MESSAGE_LENGTH - 4));
                    crc = *((unsigned short*)(ReceivePacket.Message + COMPAT_MESSAGE_LENGTH - 2));
                    Messages.Add_Message(txt,
                                         MPlayerTColors[MPlayerID_To_ColorIndex(ReceivePacket.ID)],
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                         1200,
                                         magic_number,
                                         crc);
                    if (display != REDRAW_ALL) {
                        display = REDRAW_MESSAGE;
                    }
                    //						display = REDRAW_MESSAGE;
                    break;

                //
                // get their response time
                //
                case (SERIAL_TIMING):
                    // Smart_Printf( "received timing\n" );
                    oppscorescreen = false;
                    theirresponsetime = ReceivePacket.ResponseTime;

                    if (!gameoptions) {

                        // retransmit of game options packet again
                        transmit = 1;
                    }
                    break;

                //
                // print msg waiting for opponent
                //
                case (SERIAL_SCORE_SCREEN):
                    // Smart_Printf( "received score screen\n" );
                    oppscorescreen = true;
                    if (display != REDRAW_ALL) {
                        display = REDRAW_MESSAGE;
                    }
                    //						display = REDRAW_MESSAGE;
                    parms_received = 1;
                    break;

                default:
                    // Smart_Printf( "received unknown command %X\n", ReceivePacket.Command );
                    break;
                }
            }
        }

        // if we haven't received a msg for 10 seconds exit

        if ((WinTickCount.Time() - lastmsgtime) > msg_timeout) {
            WWMessageBox().Process(TXT_SYSTEM_NOT_RESPONDING);
            process = false;
            rc = false;

            // say we did receive sign off to keep from sending one
            recsignedoff = true;
        }

        /*---------------------------------------------------------------------
		Service the connection
		---------------------------------------------------------------------*/
        NullModem.Service();

        /*
		** If user has clicked 'GO' and the timeout has elapsed then quit the loop
		*/
        if (ready_to_go && ready_time.Time() == 0) {
            rc = 1;
            process = false;
        }

    } /* end of while */

    /*------------------------------------------------------------------------
	Sort player ID's, so we can execute commands in the same order on both
	machines.
	------------------------------------------------------------------------*/
    if (rc) {
        /*.....................................................................
		Set the number of players in this game, and my ID
		.....................................................................*/
        MPlayerCount = 2;
        MPlayerLocalID = Build_MPlayerID(MPlayerColorIdx, MPlayerHouse);

        TheirID = Build_MPlayerID(TheirColor, TheirHouse);

        /*.....................................................................
		Store every player's ID in the MPlayerID[] array.  This array will
		determine the order of event execution, so the ID's must be stored
		in the same order on all systems.
		.....................................................................*/
        if (TheirID < MPlayerLocalID) {
            MPlayerID[0] = TheirID;
            MPlayerID[1] = MPlayerLocalID;
            strcpy(MPlayerNames[0], TheirName);
            strcpy(MPlayerNames[1], MPlayerName);
        } else {
            MPlayerID[0] = MPlayerLocalID;
            MPlayerID[1] = TheirID;
            strcpy(MPlayerNames[0], MPlayerName);
            strcpy(MPlayerNames[1], TheirName);
        }

        /*.....................................................................
		Get the scenario filename
		.....................................................................*/
        Scen.Scenario = MPlayerFilenum[ScenarioIdx];

        /*.....................................................................
		Send all players the GO packet.
		.....................................................................*/
        SendPacket.Command = SERIAL_GO;
        SendPacket.ResponseTime = NullModem.Response_Time();
        if (theirresponsetime == 10000) {
            //			Mono_Clear_Screen();
            //			Smart_Printf( "Did not receive their response time!!!!!!!\n" );
            //			Get_Key();
        } else {
            if (SendPacket.ResponseTime < theirresponsetime) {
                SendPacket.ResponseTime = theirresponsetime;
            }
        }

        //
        // calculated one way delay for a packet and overall delay to execute
        // a packet
        //
        MPlayerMaxAhead = MAX((int)(SendPacket.ResponseTime / 8), 2);
        char flip[128];
        sprintf(flip, "C&C95 - MaxAhead set to %d frames\n", MPlayerMaxAhead);
        CCDebugString(flip);

        SendPacket.ID = ModemGameToPlay;

        NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);

        starttime = WinTickCount.Time();
        while ((NullModem.Num_Send() && ((WinTickCount.Time() - starttime) < PACKET_SENDING_TIMEOUT))) {
#if (SHOW_MONO)
            NullModem.Mono_Debug_Print(0);
#endif

            NullModem.Service();
            Keyboard->Check(); //Make sure the message loop gets called
        }

        // clear queue to keep from doing any resends
        NullModem.Init_Send_Queue();

    } else {
        if (!recsignedoff) {
            /*.....................................................................
			Broadcast my sign-off over my network
			.....................................................................*/
            SendPacket.Command = SERIAL_SIGN_OFF;
            SendPacket.Color = MPlayerLocalID; // use Color for ID
            SendPacket.ID = ModemGameToPlay;
            NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);

            starttime = WinTickCount.Time();
            while ((NullModem.Num_Send() && ((WinTickCount.Time() - starttime) < PACKET_CANCEL_TIMEOUT))) {
#if (SHOW_MONO)
                NullModem.Mono_Debug_Print(0);
#endif

                if (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {

                    // are we getting our own packets back??

                    if (ReceivePacket.Command == SERIAL_SIGN_OFF && ReceivePacket.ID == ModemGameToPlay) {

                        // exit while
                        break;
                    }
                }

                NullModem.Service();
            }
        }

        Shutdown_Modem();
    }

    /*------------------------------------------------------------------------
	Clear all lists
	------------------------------------------------------------------------*/
    while (scenariolist.Count()) {
        scenariolist.Remove_Item(scenariolist.Get_Item(0));
    }

    /*------------------------------------------------------------------------
	Restore screen
	------------------------------------------------------------------------*/
    Hide_Mouse();
    Load_Title_Screen(TitlePicture, &HidPage, Palette);
    Blit_Hid_Page_To_Seen_Buff();
    Show_Mouse();

    /*------------------------------------------------------------------------
	Save any changes made to our options
	------------------------------------------------------------------------*/
    if (changed) {
        Write_MultiPlayer_Settings();
    }

    return (rc);

} /* end of Com_Scenario_Dialog */

/***********************************************************************************************
 * Com_Show_Scenario_Dialog -- Serial game scenario selection dialog									  *
 *                                                                         						  *
 *                                                                         						  *
 *    ÚÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄ¿                      	  *
 *    ³                        Serial Game                         ³                       	  *
 *    ³                                                            ³                      	  *
 *    ³                   Your Name: __________                    ³     							  *
 *    ³                       House: [GDI] [NOD]                   ³									  *
 *    ³               Desired Color: [ ][ ][ ][ ]                  ³ 	   						  *
 *    ³                                                            ³                    	 	  *
 *    ³                     Opponent: Name                         ³                    	 	  *
 *    ³                     Scenario: Description                  ³   								  *
 *    ³                      Credits: xxxx                         ³   								  *
 *    ³                        Bases: ON                           ³                   	 	  *
 *    ³                       Crates: ON                           ³                   	 	  *
 *    ³                     Tiberium: ON                           ³                   	 	  *
 *    ³                       Ghosts: ON                           ³                   	 	  *
 *    ³                                                            ³                   	 	  *
 *    ³                         [Cancel]                           ³                    	 	  *
 *    ³                                                            ³                   	 	  *
 *    ³   ÚÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄ¿   ³                   	 	  *
 *    ³   ³                                                    ³   ³                   	 	  *
 *    ³   ³                                                    ³   ³                   	 	  *
 *    ³   ÀÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÙ   ³                   	 	  *
 *    ³                       [Send Message]                       ³                   	 	  *
 *    ÀÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÄÙ                      	  *
 *                                                                         						  *
 * INPUT:                                                                  						  *
 *		none.																												  *
 *                                                                         						  *
 * OUTPUT:                                                                 						  *
 *		true = success, false = cancel																			  *
 *                                                                         						  *
 * WARNINGS:                                                               						  *
 *		MPlayerName & MPlayerGameName must contain this player's name.									  *
 *                                                                         						  *
 * HISTORY:                                                                						  *
 *   02/14/1995 BR : Created.                                              						  *
 *=============================================================================================*/
static int Serial_Join_Dialog(void)
{
    int factor = (SeenBuff.Get_Width() == 320) ? 1 : 2;
    /*........................................................................
	Dialog & button dimensions
	........................................................................*/
    int d_dialog_w = 306 * factor;                      // dialog width
    int d_dialog_h = 187 * factor;                      // dialog height
    int d_dialog_x = ((320 * factor - d_dialog_w) / 2); // dialog x-coord
    int d_dialog_y = ((200 * factor - d_dialog_h) / 2); // dialog y-coord
    int d_dialog_cx = d_dialog_x + (d_dialog_w / 2);    // center x-coord

    int d_txt6_h = 6 * factor + 1; // ht of 6-pt text
    int d_margin1 = 5 * factor;    // margin width/height
    int d_margin2 = 2 * factor;    // margin width/height

    int d_name_w = 70 * factor;
    int d_name_h = 9 * factor;
    int d_name_x = d_dialog_cx;
    int d_name_y = d_dialog_y + d_margin1 + d_txt6_h + d_txt6_h;

    int d_gdi_w = 30 * factor;
    int d_gdi_h = 9 * factor;
    int d_gdi_x = d_dialog_cx;
    int d_gdi_y = d_name_y + d_name_h + d_margin2;

    int d_nod_w = 30 * factor;
    int d_nod_h = 9 * factor;
    int d_nod_x = d_gdi_x + d_gdi_w + d_margin2;
    int d_nod_y = d_gdi_y;

    int d_color_w = 10 * factor;
    int d_color_h = 9 * factor;
    int d_color_y = d_gdi_y + d_gdi_h + d_margin2;

    int d_opponent_y = d_color_y + d_color_h + d_margin1;
    int d_scenario_y = d_opponent_y + d_txt6_h;
    int d_credits_y = d_scenario_y + d_txt6_h;
    int d_count_y = d_credits_y + d_txt6_h;
    int d_level_y = d_count_y + d_txt6_h;
    int d_bases_y = d_level_y + d_txt6_h;
    int d_goodies_y = d_bases_y + d_txt6_h;
    int d_tiberium_y = d_goodies_y + d_txt6_h;
    int d_ghosts_y = d_tiberium_y + d_txt6_h;

    int d_cancel_w = 45 * factor;
    int d_cancel_h = 9 * factor;
    int d_cancel_x = d_dialog_cx - (d_cancel_w / 2);
    int d_cancel_y = d_ghosts_y + d_txt6_h + d_margin1;

    int d_message_w = d_dialog_w - (d_margin1 * 2);
    int d_message_h = 34 * factor;
    int d_message_x = d_dialog_x + d_margin1;
    int d_message_y = d_cancel_y + d_cancel_h + d_margin1;

    int d_send_w = 80 * factor;
    int d_send_h = 9 * factor;
    int d_send_x = d_dialog_cx - (d_send_w / 2);
    int d_send_y = d_message_y + d_message_h + d_margin2;

    /*........................................................................
	Button Enumerations
	........................................................................*/
    enum
    {
        BUTTON_NAME = 100,
        BUTTON_GDI,
        BUTTON_NOD,
        BUTTON_CANCEL,
        BUTTON_SEND,
    };

    /*........................................................................
	Redraw values: in order from "top" to "bottom" layer of the dialog
	........................................................................*/
    typedef enum
    {
        REDRAW_NONE = 0,
        REDRAW_MESSAGE,
        REDRAW_COLORS,
        REDRAW_BUTTONS,
        REDRAW_BACKGROUND,
        REDRAW_ALL = REDRAW_BACKGROUND
    } RedrawType;

    /*........................................................................
	Dialog variables
	........................................................................*/
    RedrawType display = REDRAW_ALL; // redraw level
    bool process = true;             // process while true
    KeyNumType input;

    char namebuf[MPLAYER_NAME_MAX] = {0}; // buffer for player's name
    int transmit;                         // 1 = re-transmit new game options
    int first;                            // 1 = no packets received yet
    int cbox_x[] = {d_dialog_cx,
                    d_dialog_cx + d_color_w,
                    d_dialog_cx + (d_color_w * 2),
                    d_dialog_cx + (d_color_w * 3),
                    d_dialog_cx + (d_color_w * 4),
                    d_dialog_cx + (d_color_w * 5)};
    int parms_received = 0; // 1 = game options received
    int changed = 0;        // 1 = user has changed an option

    int rc;
    int recsignedoff = 0;
    int i;
    int version;
    char txt[80];
    unsigned long starttime;
    unsigned long timingtime;
    unsigned long lastmsgtime;
    unsigned long lastredrawtime;
    unsigned long transmittime = 0;
    int packetlen;
    bool oppscorescreen = false;
    bool gameoptions = false;
    EventClass* event;                // event ptr
    unsigned long msg_timeout = 1200; // init to 20 seconds

    int message_length;
    int sent_so_far;
    unsigned short magic_number;
    unsigned short crc;
    bool ready_to_go = false;

    /*........................................................................
	Buttons
	........................................................................*/
    GadgetClass* commands; // button list

    EditClass name_edt(BUTTON_NAME,
                       namebuf,
                       MPLAYER_NAME_MAX,
                       TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                       d_name_x,
                       d_name_y,
                       d_name_w,
                       d_name_h,
                       EditClass::ALPHANUMERIC);

    TextButtonClass gdibtn(BUTTON_GDI,
                           TXT_G_D_I,
                           TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                           d_gdi_x,
                           d_gdi_y,
                           d_gdi_w,
                           d_gdi_h);

    TextButtonClass nodbtn(BUTTON_NOD,
                           TXT_N_O_D,
                           TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                           d_nod_x,
                           d_nod_y,
                           d_nod_w,
                           d_nod_h);

    TextButtonClass cancelbtn(BUTTON_CANCEL,
                              TXT_CANCEL,
                              TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                              //#if (GERMAN | FRENCH)
                              //		d_cancel_x, d_cancel_y);
                              //#else
                              d_cancel_x,
                              d_cancel_y,
                              d_cancel_w,
                              d_cancel_h);
    //#endif

    TextButtonClass sendbtn(BUTTON_SEND,
                            TXT_SEND_MESSAGE,
                            TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW,
                            //#if (GERMAN | FRENCH)
                            //		d_send_x, d_send_y);
                            //#else
                            d_send_x,
                            d_send_y,
                            d_send_w,
                            d_send_h);
    //#endif

    /*
	------------------------- Build the button list --------------------------
	*/
    commands = &name_edt;
    gdibtn.Add_Tail(*commands);
    nodbtn.Add_Tail(*commands);
    cancelbtn.Add_Tail(*commands);
    sendbtn.Add_Tail(*commands);

    /*
	----------------------------- Various Inits ------------------------------
	*/
    /*........................................................................
	Init player name & house
	........................................................................*/
    MPlayerColorIdx = MPlayerPrefColor; // init my preferred color
    strcpy(namebuf, MPlayerName);       // set my name
    name_edt.Set_Text(namebuf, MPLAYER_NAME_MAX);
    name_edt.Set_Color(MPlayerTColors[MPlayerColorIdx]);

    if (MPlayerHouse == HOUSE_GOOD) {
        gdibtn.Turn_On();
    } else {
        nodbtn.Turn_On();
    }

    Fancy_Text_Print("", 0, 0, CC_GREEN, TBLACK, TPF_CENTER | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

    transmit = 1;
    first = 1;

    /*........................................................................
	Init the message display system
	........................................................................*/
    Messages.Init(d_message_x + 2 * factor, d_message_y + 2 * factor, 4, MAX_MESSAGE_LENGTH, d_txt6_h);

    Load_Title_Screen(TitlePicture, &HidPage, Palette);
    Blit_Hid_Page_To_Seen_Buff();
    Set_Palette(Palette);


/*
	---------------------------- Init Mono Output ----------------------------
	*/
#if (SHOW_MONO)
    NullModem.Configure_Debug(sizeof(CommHeaderType), sizeof(SerialCommandType), SerialPacketNames, 106);
    NullModem.Mono_Debug_Print(1);
#endif

    /*
	---------------------------- Processing loop -----------------------------
	*/
    NullModem.Reset_Response_Time(); // clear response time
    timingtime = lastmsgtime = lastredrawtime = WinTickCount.Time();
    while (Get_Mouse_State() > 0)
        Show_Mouse();

    while (process) {

        /*
		** If we have just received input focus again after running in the background then
		** we need to redraw.
		*/
        if (AllSurfaces.SurfacesRestored) {
            AllSurfaces.SurfacesRestored = false;
            display = REDRAW_ALL;
        }

#if (SHOW_MONO)
        NullModem.Mono_Debug_Print(0);
#endif

        /*
		........................ Invoke game callback .........................
		*/
        Call_Back();
        Frame_Limiter();

        /*
		...................... Refresh display if needed ......................
		*/
        if (display) {
            Hide_Mouse();
            /*
			.................. Redraw backgound & dialog box ...................
			*/
            if (display >= REDRAW_BACKGROUND) {
                Dialog_Box(d_dialog_x, d_dialog_y, d_dialog_w, d_dialog_h);

                /*...............................................................
				Dialog & Field labels
				...............................................................*/
                Draw_Caption(TXT_JOIN_SERIAL_GAME, d_dialog_x, d_dialog_y, d_dialog_w);

                Fancy_Text_Print(TXT_YOUR_NAME,
                                 d_name_x - 5 * factor,
                                 d_name_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_SIDE_COLON,
                                 d_gdi_x - 5 * factor,
                                 d_gdi_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                Fancy_Text_Print(TXT_COLOR_COLON,
                                 cbox_x[0] - 5 * factor,
                                 d_color_y + 1 * factor,
                                 CC_GREEN,
                                 TBLACK,
                                 TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
            }

            /*..................................................................
			Draw the color boxes
			..................................................................*/
            if (display >= REDRAW_COLORS) {
                for (i = 0; i < MAX_MPLAYER_COLORS; i++) {
                    LogicPage->Fill_Rect(cbox_x[i] + 1 * factor,
                                         d_color_y + 1 * factor,
                                         cbox_x[i] + 1 * factor + d_color_w - 2 * factor,
                                         d_color_y + 1 * factor + d_color_h - 2 * factor,
                                         MPlayerGColors[i]);

                    if (i == MPlayerColorIdx) {
                        Draw_Box(cbox_x[i], d_color_y, d_color_w, d_color_h, BOXSTYLE_GREEN_DOWN, false);
                    } else {
                        Draw_Box(cbox_x[i], d_color_y, d_color_w, d_color_h, BOXSTYLE_GREEN_RAISED, false);
                    }
                }
            }

            /*..................................................................
			Draw the message:
			- Erase an old message first
			..................................................................*/
            if (display >= REDRAW_MESSAGE) {
                Draw_Box(d_message_x, d_message_y, d_message_w, d_message_h, BOXSTYLE_GREEN_BORDER, true);
                Messages.Draw();

                LogicPage->Fill_Rect(d_dialog_x + 2 * factor,
                                     d_opponent_y,
                                     d_dialog_x + d_dialog_w - 4 * factor,
                                     d_ghosts_y + d_txt6_h,
                                     BLACK);

                if (parms_received) {
                    if (oppscorescreen) {
                        sprintf(txt, "%s", Text_String(TXT_WAITING_FOR_OPPONENT));

                        int txtwidth = String_Pixel_Width(txt);

                        Fancy_Text_Print(txt,
                                         d_dialog_cx - (txtwidth / 2),
                                         d_opponent_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                    } else {
                        /*............................................................
						Opponent's name
						............................................................*/
                        Fancy_Text_Print(TXT_OPPONENT_COLON,
                                         d_dialog_cx - 3 * factor,
                                         d_opponent_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (TheirHouse == HOUSE_GOOD) {
                            sprintf(txt, "%s %s", TheirName, Text_String(TXT_G_D_I));
                        } else {
                            sprintf(txt, "%s %s", TheirName, Text_String(TXT_N_O_D));
                        }

                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_opponent_y,
                                         MPlayerTColors[TheirColor],
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Scenario description
						............................................................*/
                        Fancy_Text_Print(TXT_SCENARIO_COLON,
                                         d_dialog_cx - 3 * factor,
                                         d_scenario_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (ScenarioIdx != -1) {
                            sprintf(txt, "%s", MPlayerScenarios[ScenarioIdx]);

                            Fancy_Text_Print(txt,
                                             d_dialog_cx,
                                             d_scenario_y,
                                             CC_GREEN,
                                             TBLACK,
                                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                        } else {
                            strcpy(txt, Text_String(TXT_NOT_FOUND));

                            Fancy_Text_Print(txt,
                                             d_dialog_cx,
                                             d_scenario_y,
                                             RED,
                                             TBLACK,
                                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                        }

                        /*............................................................
						Credits
						............................................................*/
                        Fancy_Text_Print(TXT_START_CREDITS_COLON,
                                         d_dialog_cx - 3 * factor,
                                         d_credits_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        sprintf(txt, "%d", MPlayerCredits);
                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_credits_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Count
						............................................................*/

                        Fancy_Text_Print(TXT_COUNT,
                                         d_dialog_cx - 3 * factor,
                                         d_count_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        sprintf(txt, "%d ", MPlayerUnitCount);
                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_count_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Level
						............................................................*/

                        Fancy_Text_Print(TXT_LEVEL,
                                         d_dialog_cx - 3 * factor,
                                         d_level_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (BuildLevel <= MPLAYER_BUILD_LEVEL_MAX) {
                            sprintf(txt, "%d ", BuildLevel);
                        } else {
                            sprintf(txt, "**");
                        }
                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_level_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Bases status
						............................................................*/
                        Fancy_Text_Print(TXT_BASES_COLON,
                                         d_dialog_cx - 3 * factor,
                                         d_bases_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (MPlayerBases) {
                            strcpy(txt, Text_String(TXT_ON));
                        } else {
                            strcpy(txt, Text_String(TXT_OFF));
                        }
                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_bases_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Tiberium status
						............................................................*/
                        Fancy_Text_Print(TXT_TIBERIUM_COLON,
                                         d_dialog_cx - 3 * factor,
                                         d_tiberium_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (MPlayerTiberium) {
                            strcpy(txt, Text_String(TXT_ON));
                        } else {
                            strcpy(txt, Text_String(TXT_OFF));
                        }
                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_tiberium_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Goodies status
						............................................................*/
                        Fancy_Text_Print(TXT_CRATES_COLON,
                                         d_dialog_cx - 3 * factor,
                                         d_goodies_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        if (MPlayerGoodies) {
                            strcpy(txt, Text_String(TXT_ON));
                        } else {
                            strcpy(txt, Text_String(TXT_OFF));
                        }
                        Fancy_Text_Print(txt,
                                         d_dialog_cx,
                                         d_goodies_y,
                                         CC_GREEN,
                                         TBLACK,
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                        /*............................................................
						Capture the flag or AI player ON/OFF
						............................................................*/
                        if (Special.IsCaptureTheFlag) {
                            strcpy(txt, Text_String(TXT_CAPTURE_THE_FLAG));
                            strcat(txt, ":");
                            Fancy_Text_Print(txt,
                                             d_dialog_cx - 3 * factor,
                                             d_ghosts_y,
                                             CC_GREEN,
                                             TBLACK,
                                             TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                            strcpy(txt, Text_String(TXT_ON));
                            Fancy_Text_Print(txt,
                                             d_dialog_cx,
                                             d_ghosts_y,
                                             CC_GREEN,
                                             TBLACK,
                                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                        } else {
                            /*............................................................
							Ghost player status
							............................................................*/
                            Fancy_Text_Print(TXT_AI_PLAYERS_COLON,
                                             d_dialog_cx - 3 * factor,
                                             d_ghosts_y,
                                             CC_GREEN,
                                             TBLACK,
                                             TPF_RIGHT | TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);

                            if (MPlayerGhosts) {
                                strcpy(txt, Text_String(TXT_ON));
                            } else {
                                strcpy(txt, Text_String(TXT_OFF));
                            }
                            Fancy_Text_Print(txt,
                                             d_dialog_cx,
                                             d_ghosts_y,
                                             CC_GREEN,
                                             TBLACK,
                                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_NOSHADOW);
                        }
                    }
                }
            }

            /*
			.......................... Redraw buttons ..........................
			*/
            if (display >= REDRAW_BUTTONS) {
                commands->Flag_List_To_Redraw();
            }
            Show_Mouse();
            display = REDRAW_NONE;
        }

        /*
		........................... Get user input ............................
		*/
        input = commands->Input();

        /*
		---------------------------- Process input ----------------------------
		*/
        switch (input) {
        /*------------------------------------------------------------------
			User clicks on a color button
			------------------------------------------------------------------*/
        case KN_LMOUSE:
            if (Keyboard->MouseQX > cbox_x[0] && Keyboard->MouseQX < (cbox_x[MAX_MPLAYER_COLORS - 1] + d_color_w)
                && Keyboard->MouseQY > d_color_y && Keyboard->MouseQY < (d_color_y + d_color_h)) {
                if (!ready_to_go) {
                    /*.........................................................
							Compute my preferred color as the one I clicked on.
							.........................................................*/
                    MPlayerPrefColor = (Keyboard->MouseQX - cbox_x[0]) / d_color_w;
                    changed = 1;
                    /*.........................................................
							If 'TheirColor' is set to the other player's color, make
							sure we can't pick that color.
							.........................................................*/
                    if (parms_received) {
                        if (MPlayerPrefColor == TheirColor)
                            break;
                    }
                    MPlayerColorIdx = MPlayerPrefColor;

                    name_edt.Set_Color(MPlayerTColors[MPlayerColorIdx]);
                    name_edt.Flag_To_Redraw();
                    display = REDRAW_COLORS;
                    strcpy(MPlayerName, namebuf);
                    transmit = 1;
                }
            }
            break;

        /*------------------------------------------------------------------
			House Buttons: set the player's desired House
			------------------------------------------------------------------*/
        case (BUTTON_GDI | KN_BUTTON):
            if (!ready_to_go) {
                MPlayerHouse = HOUSE_GOOD;
                gdibtn.Turn_On();
                nodbtn.Turn_Off();
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        case (BUTTON_NOD | KN_BUTTON):
            if (!ready_to_go) {
                MPlayerHouse = HOUSE_BAD;
                gdibtn.Turn_Off();
                nodbtn.Turn_On();
                strcpy(MPlayerName, namebuf);
                transmit = 1;
            }
            break;

        /*------------------------------------------------------------------
			User edits the name value; retransmit
			------------------------------------------------------------------*/
        case (BUTTON_NAME | KN_BUTTON):
            if (!ready_to_go) {
                strcpy(MPlayerName, namebuf);
                transmit = 1;
                changed = 1;
            }
            break;

        /*------------------------------------------------------------------
			CANCEL: send a SIGN_OFF, bail out with error code
			------------------------------------------------------------------*/
        case (KN_ESC):
            if (!ready_to_go) {
                if (Messages.Get_Edit_Buf() != NULL) {
                    Messages.Input(input);
                    display = REDRAW_MESSAGE;
                    break;
                }
            }
        case (BUTTON_CANCEL | KN_BUTTON):
            if (!ready_to_go) {
                process = false;
                rc = false;
            }
            break;

        /*------------------------------------------------------------------
			Default: manage the inter-player messages
			------------------------------------------------------------------*/
        default:
            if (!ready_to_go) {

                /*...............................................................
					F4/SEND/'M' = send a message
					...............................................................*/
                if (Messages.Get_Edit_Buf() == NULL) {
                    if (input == KN_M || input == (BUTTON_SEND | KN_BUTTON) || input == KN_F4) {
                        memset(txt, 0, 80);

                        strcpy(txt, Text_String(TXT_MESSAGE)); // "Message:"

                        Messages.Add_Edit(MPlayerTColors[MPlayerColorIdx],
                                          TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                          txt,
                                          d_message_w - 70 * factor);
                        display = REDRAW_MESSAGE;

                        name_edt.Clear_Focus();
                        name_edt.Flag_To_Redraw();

                        break;
                    }
                } else {
                    if (input == (BUTTON_SEND | KN_BUTTON)) {
                        input = KN_RETURN;
                    }
                }

                /*...............................................................
					Manage the message system (get rid of old messages)
					...............................................................*/
                if (Messages.Manage()) {
                    display = REDRAW_MESSAGE;
                }

                /*...............................................................
					Re-draw the messages & service keyboard input for any message
					being edited.
					...............................................................*/
                i = Messages.Input(input);

                /*...............................................................
					If 'Input' returned 1, it means refresh the message display.
					...............................................................*/
                if (i == 1) {
                    Messages.Draw();
                } else {

                    /*...............................................................
						If 'Input' returned 2, it means redraw the message display.
						...............................................................*/
                    if (i == 2) {
                        display = REDRAW_MESSAGE;
                    } else {

                        /*...............................................................
							If 'input' returned 3, it means send the current message.
							...............................................................*/
                        if (i == 3) {
                            long actual_message_size;
                            char* the_string;

                            sent_so_far = 0;
                            magic_number = MESSAGE_HEAD_MAGIC_NUMBER;
                            message_length = strlen(Messages.Get_Edit_Buf());
                            crc = (unsigned short)(Calculate_CRC(Messages.Get_Edit_Buf(), message_length) & 0xffff);

                            while (sent_so_far < message_length) {
                                SendPacket.Command = SERIAL_MESSAGE;
                                strcpy(SendPacket.Name, MPlayerName);
                                SendPacket.ID = Build_MPlayerID(MPlayerColorIdx, MPlayerHouse);
                                memcpy(SendPacket.Message,
                                       Messages.Get_Edit_Buf() + sent_so_far,
                                       COMPAT_MESSAGE_LENGTH - 5);

                                /*
									** Steve I's stuff for splitting message on word boundries
									*/
                                actual_message_size = COMPAT_MESSAGE_LENGTH - 5;

                                /* Start at the end of the message and find a space with 10 chars. */
                                the_string = GPacket.Message.Buf;
                                while ((COMPAT_MESSAGE_LENGTH - 5) - actual_message_size < 10
                                       && the_string[actual_message_size] != ' ') {
                                    --actual_message_size;
                                }
                                if (the_string[actual_message_size] == ' ') {

                                    /* Now delete the extra characters after the space (they musnt print) */
                                    for (int i = 0; i < (COMPAT_MESSAGE_LENGTH - 5) - actual_message_size; i++) {
                                        the_string[i + actual_message_size] = 0xff;
                                    }
                                } else {
                                    actual_message_size = COMPAT_MESSAGE_LENGTH - 5;
                                }

                                *(SendPacket.Message + COMPAT_MESSAGE_LENGTH - 5) = 0;
                                *((unsigned short*)(SendPacket.Message + COMPAT_MESSAGE_LENGTH - 4)) = magic_number;
                                *((unsigned short*)(SendPacket.Message + COMPAT_MESSAGE_LENGTH - 2)) = crc;

                                /*..................................................................
									Send the message
									..................................................................*/
                                NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);
                                NullModem.Service();

                                /*..................................................................
									Add the message to our own screen
									..................................................................*/
                                sprintf(txt, Text_String(TXT_FROM), MPlayerName, SendPacket.Message);
                                Messages.Add_Message(txt,
                                                     MPlayerTColors[MPlayerColorIdx],
                                                     TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                                     1200,
                                                     magic_number,
                                                     crc);

                                magic_number++;
                                sent_so_far += actual_message_size; //COMPAT_MESSAGE_LENGTH-5;
                            }
                            display = REDRAW_MESSAGE;
                        }
                    }
                }
            }
            break;
        }

        /*---------------------------------------------------------------------
		Detect editing of the name buffer, transmit new values to players
		---------------------------------------------------------------------*/
        if (strcmp(namebuf, MPlayerName)) {
            strcpy(MPlayerName, namebuf);
            transmit = 1;
            changed = 1;
        }

        /*---------------------------------------------------------------------
		If our Transmit flag is set, we need to send out a game option packet
		---------------------------------------------------------------------*/
        if (transmit && (WinTickCount.Time() - transmittime) > PACKET_RETRANS_TIME) {
            SendPacket.Command = SERIAL_GAME_OPTIONS;
            strcpy(SendPacket.Name, MPlayerName);
            SendPacket.Version = NULLMODEM_VERSION;
            SendPacket.House = MPlayerHouse;
            SendPacket.Color = MPlayerColorIdx;
            SendPacket.ID = ModemGameToPlay;

            NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);

            transmittime = WinTickCount.Time();
            transmit = 0;
        }

        //
        // send a timing packet if enough time has gone by.
        //
        if ((WinTickCount.Time() - timingtime) > PACKET_TIMING_TIMEOUT) {
            SendPacket.Command = SERIAL_TIMING;
            SendPacket.ResponseTime = NullModem.Response_Time();
            SendPacket.ID = ModemGameToPlay;

            NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 0);
            timingtime = WinTickCount.Time();
        }

        /*---------------------------------------------------------------------
		Check for an incoming message
		---------------------------------------------------------------------*/
        if (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {
            // Smart_Printf( "received packet of length %d\n", packetlen );

            lastmsgtime = WinTickCount.Time();

            msg_timeout = 600;

            // are we getting our own packets back??

            if (ReceivePacket.Command >= SERIAL_CONNECT && ReceivePacket.Command < SERIAL_LAST_COMMAND
                && ReceivePacket.Command != SERIAL_MESSAGE && ReceivePacket.ID == ModemGameToPlay) {

                WWMessageBox().Process(TXT_SYSTEM_NOT_RESPONDING);

                // to skip the other system not responding msg
                lastmsgtime = WinTickCount.Time();

                process = false;
                rc = false;

                // say we did receive sign off to keep from sending one
                recsignedoff = true;
                break;
            }

            event = (EventClass*)&ReceivePacket;
            if (Is_Event_Packet(&ReceivePacket)) {
                if ((WinTickCount.Time() - lastredrawtime) > PACKET_REDRAW_TIME) {
                    lastredrawtime = WinTickCount.Time();
                    oppscorescreen = true;
                    display = REDRAW_MESSAGE;
                    parms_received = 1;
                }
            } else {
                switch (ReceivePacket.Command) {

                /*
					** Once the host is ready to go, we can no longer change game options.
					*/
                case SERIAL_READY_TO_GO:
                    ready_to_go = true;
                    break;

                /*..................................................................
					Other system signs off:  Give it time to receive my ACK, then show
					a message.
					..................................................................*/
                case (SERIAL_SIGN_OFF):
                    starttime = WinTickCount.Time();
                    while ((WinTickCount.Time() - starttime) < 60)
                        NullModem.Service();
                    WWMessageBox().Process(TXT_USER_SIGNED_OFF);

                    // to skip the other system not responding msg
                    lastmsgtime = WinTickCount.Time();

                    process = false;
                    rc = false;
                    recsignedoff = true;
                    break;

                /*..................................................................
					Game Options: Store all options; check my color & game version.
					..................................................................*/
                case (SERIAL_GAME_OPTIONS):
                    oppscorescreen = false;
                    gameoptions = true;
                    display = REDRAW_MESSAGE;
                    parms_received = 1;

                    strcpy(TheirName, ReceivePacket.Name);
                    TheirColor = ReceivePacket.Color;
                    TheirHouse = ReceivePacket.House;

                    /*...............................................................
						Make sure I don't have the same color as the other guy.
						...............................................................*/
                    if (MPlayerColorIdx == TheirColor) {

                        // force transmitting of game options packet

                        transmit = 1;
                        transmittime = 0;

                        MPlayerColorIdx = TheirColor + 1;
                        if (MPlayerColorIdx >= 6)
                            MPlayerColorIdx = 0;
                        name_edt.Set_Color(MPlayerTColors[MPlayerColorIdx]);
                        name_edt.Flag_To_Redraw();
                        display = REDRAW_COLORS;
                    }

                    /*...............................................................
						Save scenario settings.
						...............................................................*/
                    MPlayerCredits = ReceivePacket.Credits;
                    MPlayerBases = ReceivePacket.IsBases;
                    MPlayerTiberium = ReceivePacket.IsTiberium;
                    MPlayerGoodies = ReceivePacket.IsGoodies;
                    MPlayerGhosts = ReceivePacket.IsGhosties;
                    BuildLevel = ReceivePacket.BuildLevel;
                    MPlayerUnitCount = ReceivePacket.UnitCount;
                    Seed = ReceivePacket.Seed;
                    Special = ReceivePacket.Special;
                    Options.GameSpeed = ReceivePacket.GameSpeed;

                    if (MPlayerTiberium) {
                        Special.IsTGrowth = 1;
                        Special.IsTSpread = 1;
                    } else {
                        Special.IsTGrowth = 0;
                        Special.IsTSpread = 0;
                    }

                    /*...............................................................
						Find the index of the scenario number; if it's not found, leave
						it at -1.
						...............................................................*/
                    ScenarioIdx = -1;
                    for (i = 0; i < MPlayerFilenum.Count(); i++) {
                        if (ReceivePacket.Scenario == MPlayerFilenum[i])
                            ScenarioIdx = i;
                    }

                    /*...............................................................
						Check our version numbers; if they're incompatible, sign off.
						...............................................................*/
                    version = NULLMODEM_VERSION;
                    if (ReceivePacket.Version > version) {
                        WWMessageBox().Process(TXT_YOURGAME_OUTDATED);

                        // to skip the other system not responding msg
                        lastmsgtime = WinTickCount.Time();

                        process = false;
                        rc = false;
                    } else {
                        if (ReceivePacket.Version < version) {
                            WWMessageBox().Process(TXT_DESTGAME_OUTDATED);

                            // to skip the other system not responding msg
                            lastmsgtime = WinTickCount.Time();

                            process = false;
                            rc = false;
                        }
                    }

                    /*...............................................................
						If this is the first game-options packet we've received, transmit
						our options to him.
						...............................................................*/
                    if (first) {
                        first = 0;

                        // force transmitting of game options packet

                        transmit = 1;
                        transmittime = 0;
                    }
                    break;

                /*..................................................................
					GO: Exit this routine with a success code.
					..................................................................*/
                case (SERIAL_GO):
                    //
                    // calculated one way delay for a packet and overall delay
                    // to execute a packet
                    //
                    MPlayerMaxAhead = MAX((int)(ReceivePacket.ResponseTime / 8), 2);
                    char flip[128];
                    sprintf(flip, "C&C95 - MaxAhead set to %d frames\n", MPlayerMaxAhead);
                    CCDebugString(flip);

                    process = false;
                    rc = true;
                    break;

                /*..................................................................
					Incoming message: add to our list
					..................................................................*/
                case (SERIAL_MESSAGE):
                    oppscorescreen = false;
                    sprintf(txt, Text_String(TXT_FROM), ReceivePacket.Name, ReceivePacket.Message);
                    magic_number = *((unsigned short*)(ReceivePacket.Message + COMPAT_MESSAGE_LENGTH - 4));
                    crc = *((unsigned short*)(ReceivePacket.Message + COMPAT_MESSAGE_LENGTH - 2));
                    Messages.Add_Message(txt,
                                         MPlayerTColors[MPlayerID_To_ColorIndex(ReceivePacket.ID)],
                                         TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                         1200,
                                         magic_number,
                                         crc);
                    display = REDRAW_MESSAGE;
                    break;

                //
                // throw away timing packet
                //
                case (SERIAL_TIMING):
                    oppscorescreen = false;
                    break;

                //
                // print msg waiting for opponent
                //
                case (SERIAL_SCORE_SCREEN):
                    // Smart_Printf( "received score screen\n" );
                    oppscorescreen = true;
                    display = REDRAW_MESSAGE;
                    parms_received = 1;
                    break;

                default:
                    break;
                }
            }
        }

        // if we haven't received a msg for 10 seconds exit

        //if ( ((WinTickCount.Time() - lastmsgtime) > msg_timeout) ||
        //(Winsock.Get_Connected() && Winsock.Get_Connection_Status == TcpipManagerClass::CONNECTION_LOST)) {

        if ((WinTickCount.Time() - lastmsgtime) > msg_timeout) {
            WWMessageBox().Process(TXT_SYSTEM_NOT_RESPONDING);
            process = false;
            rc = false;

            // say we did receive sign off to keep from sending one
            recsignedoff = true;
        }

        /*---------------------------------------------------------------------
		Service the connection
		---------------------------------------------------------------------*/
        NullModem.Service();

    } /* end of while */

    /*------------------------------------------------------------------------
	Sort player ID's, so we can execute commands in the same order on both
	machines.
	------------------------------------------------------------------------*/
    if (rc) {
        /*.....................................................................
		Set the number of players in this game, and my ID
		.....................................................................*/
        MPlayerCount = 2;
        MPlayerLocalID = Build_MPlayerID(MPlayerColorIdx, MPlayerHouse);

        TheirID = Build_MPlayerID(TheirColor, TheirHouse);

        /*.....................................................................
		Store every player's ID in the MPlayerID[] array.  This array will
		determine the order of event execution, so the ID's must be stored
		in the same order on all systems.
		.....................................................................*/
        if (TheirID < MPlayerLocalID) {
            MPlayerID[0] = TheirID;
            MPlayerID[1] = MPlayerLocalID;
            strcpy(MPlayerNames[0], TheirName);
            strcpy(MPlayerNames[1], MPlayerName);
        } else {
            MPlayerID[0] = MPlayerLocalID;
            MPlayerID[1] = TheirID;
            strcpy(MPlayerNames[0], MPlayerName);
            strcpy(MPlayerNames[1], TheirName);
        }

        /*.....................................................................
		Get the scenario filename
		.....................................................................*/
        Scen.Scenario = MPlayerFilenum[ScenarioIdx];

        starttime = WinTickCount.Time();
        while ((NullModem.Num_Send() && ((WinTickCount.Time() - starttime) < PACKET_SENDING_TIMEOUT))) {
#if (SHOW_MONO)
            NullModem.Mono_Debug_Print(0);
#endif

            NullModem.Service();
            Keyboard->Check(); //Make sure the message loop gets called
        }

        // clear queue to keep from doing any resends
        NullModem.Init_Send_Queue();

    } else {
        if (!recsignedoff) {
            /*.....................................................................
			Broadcast my sign-off over my network
			.....................................................................*/
            SendPacket.Command = SERIAL_SIGN_OFF;
            SendPacket.Color = MPlayerLocalID; // use Color for ID
            SendPacket.ID = ModemGameToPlay;
            NullModem.Send_Message(&SendPacket, sizeof(SendPacket), 1);

            starttime = WinTickCount.Time();
            while ((NullModem.Num_Send() && ((WinTickCount.Time() - starttime) < PACKET_CANCEL_TIMEOUT))) {
#if (SHOW_MONO)
                NullModem.Mono_Debug_Print(0);
#endif

                if (NullModem.Get_Message(&ReceivePacket, &packetlen) > 0) {

                    // are we getting our own packets back??

                    if (ReceivePacket.Command == SERIAL_SIGN_OFF && ReceivePacket.ID == ModemGameToPlay) {

                        // exit while
                        break;
                    }
                }

                NullModem.Service();
            }
        }

        Shutdown_Modem();
    }

    /*------------------------------------------------------------------------
	Restore screen
	------------------------------------------------------------------------*/
    Hide_Mouse();
    Load_Title_Screen(TitlePicture, &HidPage, Palette);
    Blit_Hid_Page_To_Seen_Buff();
    Show_Mouse();

    /*------------------------------------------------------------------------
	Save any changes made to our options
	------------------------------------------------------------------------*/
    if (changed) {
        Write_MultiPlayer_Settings();
    }

    return (rc);

} /* end of Com_Show_Scenario_Dialog */

/***************************************************************************
 * Phone_Dialog -- Lets user edit phone directory & dial                   *
 *                                                                         *
 * INPUT:                                                                  *
 *		none.																						*
 *                                                                         *
 * OUTPUT:                                                                 *
 *		true = dial the current phone book entry, false = cancel.				*
 *                                                                         *
 * WARNINGS:                                                               *
 *		Serial options must have been read from CC.INI.								*
 *                                                                         *
 * HISTORY:                                                                *
 *   04/29/1995 BRR : Created.                                             *
 *=========================================================================*/

/***************************************************************************
 * Destroy_Null_Connection -- destroys the given connection                *
 *                                                                         *
 * INPUT:                                                                  *
 *		id			connection ID to destroy												*
 *		error		0 = user signed off; 1 = connection error; otherwise, 		*
 *					no error is shown.													*
 *=========================================================================*/
void Destroy_Null_Connection(int id, int error)
{
    int i, j, idx;
    HousesType house;
    HouseClass* housep;
    char txt[80];

    if (MPlayerCount == 1) {
        return;
    }

    idx = -1;
    for (i = 0; i < MPlayerCount; i++) {
        if (MPlayerID[i] == (unsigned char)id) {
            idx = i;
            break;
        }
    }
    if (idx == -1) {
        return;
    }

    txt[0] = '\0';
    if (error == 1) {
        sprintf(txt, Text_String(TXT_CONNECTION_LOST), MPlayerNames[idx]);
    } else if (error == 0) {
        sprintf(txt, Text_String(TXT_LEFT_GAME), MPlayerNames[idx]);
    } else if (error == -1) {
        NullModem.Delete_Connection();
    }

    if (strlen(txt)) {
        Messages.Add_Message(txt,
                             MPlayerTColors[MPlayerID_To_ColorIndex((unsigned char)id)],
                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                             600,
                             0,
                             0);
        Map.Flag_To_Redraw(false);
    }

    for (i = 0; i < MPlayerCount; i++) {
        if (MPlayerID[i] == (unsigned char)id) {
            house = MPlayerHouses[i];
            housep = HouseClass::As_Pointer(house);
            housep->IsHuman = false;
            for (j = i; j < MPlayerCount - 1; j++) {
                MPlayerID[j] = MPlayerID[j + 1];
                MPlayerHouses[j] = MPlayerHouses[j + 1];
                strcpy(MPlayerNames[j], MPlayerNames[j + 1]);
                TheirProcessTime[j] = TheirProcessTime[j + 1];
            }
        }
    }

    MPlayerCount--;

    if (MPlayerCount == 1) {
        sprintf(txt, "%s", Text_String(TXT_JUST_YOU_AND_ME));
        Messages.Add_Message(txt,
                             MPlayerTColors[MPlayerID_To_ColorIndex((unsigned char)id)],
                             TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                             600,
                             0,
                             0);
        Map.Flag_To_Redraw(false);
    }
}

/*
** The original offers to wait for the other side when the cable goes quiet in a game
** (Reconnect_Null_Modem). Not here yet: the game ends as if the other player had left.
*/
int Reconnect_Modem(void)
{
    return 0;
}

/*
** The automatic test, once a frame of the game (conquer.cpp): random orders for this side's
** units, from a generator of its own (the orders go over the line as any player's do), and
** the end of the test after "frames=" frames.
*/
void Null_Auto_Frame(void)
{
    if (!Null_Auto() || GameToPlay != GAME_NULL_MODEM) {
        return;
    }
    static unsigned long rng = 0;
    if (rng == 0) {
        rng = 0x9E3779B9UL ^ (unsigned long)(MPlayerLocalID * 7919 + Null_Auto_Value("seed", 1));
    }
    int frames = Null_Auto_Value("frames", 3000);
    if ((int)Frame >= frames) {
        printf("AUTOTEST done frame %d: %d units, %d infantry, %d buildings, %d aircraft\n",
               (int)Frame,
               Units.Count(),
               Infantry.Count(),
               Buildings.Count(),
               Aircraft.Count());
        fflush(stdout);
        _Exit(0);
    }
    /* "desync=<frame>": the host alone draws a random number then, to show that the test sees it. */
    if ((int)Frame == Null_Auto_Value("desync", -1) && ModemGameToPlay == MODEM_NULL_HOST) {
        Random_Pick(0, 99);
    }
    int every = Null_Auto_Value("every", 45);
    if (Frame < 15 || (Frame % every) != 0) {
        return;
    }

    /* A pick of this side's units and infantry, and of anything not ours. */
    TechnoClass* mine[200];
    int nmine = 0;
    TechnoClass* theirs[200];
    int ntheirs = 0;
    for (int i = 0; i < Units.Count(); i++) {
        TechnoClass* obj = Units.Ptr(i);
        if (obj->IsActive && !obj->IsInLimbo) {
            if (obj->House == PlayerPtr && nmine < 200) {
                mine[nmine++] = obj;
            } else if (obj->House != PlayerPtr && ntheirs < 200) {
                theirs[ntheirs++] = obj;
            }
        }
    }
    for (int i = 0; i < Infantry.Count(); i++) {
        TechnoClass* obj = Infantry.Ptr(i);
        if (obj->IsActive && !obj->IsInLimbo) {
            if (obj->House == PlayerPtr && nmine < 200) {
                mine[nmine++] = obj;
            } else if (obj->House != PlayerPtr && ntheirs < 200) {
                theirs[ntheirs++] = obj;
            }
        }
    }
    for (int i = 0; i < Buildings.Count(); i++) {
        TechnoClass* obj = Buildings.Ptr(i);
        if (obj->IsActive && !obj->IsInLimbo && obj->House != PlayerPtr && ntheirs < 200) {
            theirs[ntheirs++] = obj;
        }
    }

    for (int n = 0; n < 3 && nmine > 0; n++) {
        rng = rng * 1103515245UL + 12345UL;
        unsigned r = (unsigned)(rng >> 8);
        TechnoClass* obj = mine[r % nmine];
        if (obj->What_Am_I() == RTTI_UNIT && *(UnitClass*)obj == UNIT_MCV) {
            obj->Player_Assign_Mission(MISSION_UNLOAD);
        } else if (obj->What_Am_I() == RTTI_UNIT && *(UnitClass*)obj == UNIT_HARVESTER) {
            obj->Player_Assign_Mission(MISSION_HARVEST);
        } else if ((r >> 10) % 3 == 0 && ntheirs > 0) {
            TechnoClass* target = theirs[(r >> 12) % ntheirs];
            obj->Player_Assign_Mission(MISSION_ATTACK, target->As_Target());
        } else {
            int x = Map.MapCellX + (int)((r >> 4) % Map.MapCellWidth);
            int y = Map.MapCellY + (int)((r >> 14) % Map.MapCellHeight);
            obj->Player_Assign_Mission(MISSION_MOVE, TARGET_NONE, ::As_Target(XY_Cell(x, y)));
        }
    }
}
