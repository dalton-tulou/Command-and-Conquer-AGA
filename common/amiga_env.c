/*
** getenv for the Amiga build.
**
** libnix's getenv only looks in an environment inherited from a parent process, not at
** AmigaOS variables, so the AMIGA_* switches set with SetEnv were never seen. This one
** reads them with dos.library GetVar (local variables first, then ENV:). It replaces
** libnix's getenv at link time. Values are kept until exit, so the pointers stay valid.
*/
#ifdef __amigaos__

#include <dos/var.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/icon.h>
#include <stdlib.h>
#include <string.h>

struct EnvValue
{
    struct EnvValue* Next;
    char* Name;
    char* Value; /* NULL if the variable does not exist */
};

static struct EnvValue* values;

char* getenv(const char* name)
{
    struct EnvValue* v;
    char buffer[256];

    if (name == NULL || *name == '\0') {
        return NULL;
    }
    for (v = values; v != NULL; v = v->Next) {
        if (strcmp(v->Name, name) == 0) {
            return v->Value;
        }
    }

    v = (struct EnvValue*)malloc(sizeof(*v) + strlen(name) + 1);
    if (v == NULL) {
        return NULL;
    }
    v->Name = (char*)(v + 1);
    strcpy(v->Name, name);
    v->Value = NULL;
    if (GetVar((STRPTR)name, (STRPTR)buffer, sizeof(buffer), 0) >= 0) {
        v->Value = strdup(buffer);
    }
    v->Next = values;
    values = v;
    return v->Value;
}

/*
** Run the game above every ordinary task, but below input.device (20): the game does not
** sleep when it is behind, and above 20 it would starve mouse and keyboard input.
** AMIGA_PRI overrides the value. The old priority is restored at exit, since a program
** started from a Shell runs in the Shell's own process.
*/
static int old_priority;

static void restore_priority(void)
{
    SetTaskPri(FindTask(NULL), old_priority);
}

int Amiga_Set_Priority(void)
{
    const char* s = getenv("AMIGA_PRI");
    int pri = s ? atoi(s) : 19;
    if (pri > 127) {
        pri = 127;
    }
    if (pri < -128) {
        pri = -128;
    }
    old_priority = SetTaskPri(FindTask(NULL), pri);
    atexit(restore_priority);
    return pri;
}


/*
** Display choice for the DOS game: PAL 320x256 (the map uses all 256 rows; menus are
** 320x200 with black borders) or NTSC 320x200 (the original picture).
**
**   Shell:      vanillatd PAL | NTSC   (also DISPLAY=PAL, DISPLAY=NTSC, -pal, -ntsc)
**   Workbench:  tool type DISPLAY=PAL or DISPLAY=NTSC (or just PAL / NTSC), in the
**               program's icon or a project icon that starts it
**
** PAL is the default. Shell arguments are taken out of argv before the game parses it.
** Started from Workbench, argc is 0 and argv is the WBStartup message: it is replaced by
** a plain argv with the program name.
*/
int Amiga_Pal = 1;

/*
** Null-modem play (amiga_serial.cpp), from the same Shell arguments and tool types:
**   BAUD=38400            line speed (both machines must use the same)
**   SERIALDEVICE=name     device, default serial.device
**   SERIALUNIT=n          unit, default 0
**   RTSCTS                hardware handshake, for a cable with RTS and CTS wired
*/
char Amiga_Serial_Device[64] = "serial.device";
int Amiga_Serial_Unit = 0;
int Amiga_Serial_Baud = 38400;
int Amiga_Serial_RtsCts = 0;

/* 1 if s is one of the serial settings (and takes it), else 0. */
static int serial_word(const char* s)
{
    while (*s == '-') {
        s++;
    }
    if (strnicmp(s, "BAUD=", 5) == 0) {
        int baud = atoi(s + 5);
        if (baud >= 110 && baud <= 1000000) {
            Amiga_Serial_Baud = baud;
        }
        return 1;
    }
    if (strnicmp(s, "SERIALDEVICE=", 13) == 0) {
        strncpy(Amiga_Serial_Device, s + 13, sizeof(Amiga_Serial_Device) - 1);
        Amiga_Serial_Device[sizeof(Amiga_Serial_Device) - 1] = '\0';
        return 1;
    }
    if (strnicmp(s, "SERIALUNIT=", 11) == 0) {
        Amiga_Serial_Unit = atoi(s + 11);
        return 1;
    }
    if (stricmp(s, "RTSCTS") == 0) {
        Amiga_Serial_RtsCts = 1;
        return 1;
    }
    return 0;
}

/*
** Red Alert: which disc's data the game starts with, as the CD that was in the drive
** (disk1/ or allied/: Allied, disk2/ or soviet/: Soviet). It decides the first start's
** intro and campaign. 0: not given (the game takes disc 1).
**   DISC=1, DISC=2, ALLIED, SOVIET (Shell argument or tool type)
** Tiberian Dawn ignores it.
*/
int Amiga_Disc = 0;

/* 1 if s chooses the disc (and takes it), else 0. */
static int disc_word(const char* s)
{
    while (*s == '-') {
        s++;
    }
    if (strnicmp(s, "DISC=", 5) == 0 || strnicmp(s, "DISK=", 5) == 0) {
        int d = atoi(s + 5);
        if (d == 1 || d == 2) {
            Amiga_Disc = d;
        }
        return 1;
    }
    if (stricmp(s, "ALLIED") == 0 || stricmp(s, "ALLIES") == 0) {
        Amiga_Disc = 1;
        return 1;
    }
    if (stricmp(s, "SOVIET") == 0) {
        Amiga_Disc = 2;
        return 1;
    }
    return 0;
}

struct Library* IconBase;
extern struct WBStartup* _WBenchMsg;

/* 1: PAL, 0: NTSC, -1: something else. */
static int display_word(const char* s)
{
    if (s == NULL) {
        return -1;
    }
    while (*s == '-') {
        s++;
    }
    if (strnicmp(s, "DISPLAY=", 8) == 0) {
        s += 8;
    }
    if (stricmp(s, "PAL") == 0) {
        return 1;
    }
    if (stricmp(s, "NTSC") == 0) {
        return 0;
    }
    return -1;
}

static void read_tool_types(struct WBArg* arg)
{
    if (arg->wa_Name == NULL || *arg->wa_Name == '\0') {
        return;
    }
    BPTR old = CurrentDir(arg->wa_Lock);
    struct DiskObject* icon = GetDiskObject((STRPTR)arg->wa_Name);
    if (icon) {
        for (char** tt = (char**)icon->do_ToolTypes; tt && *tt; tt++) {
            int d = display_word(*tt);
            if (d >= 0) {
                Amiga_Pal = d;
            } else if (!disc_word(*tt)) {
                serial_word(*tt);
            }
        }
        FreeDiskObject(icon);
    }
    CurrentDir(old);
}

void Amiga_Parse_Display(int* argc, char*** argv)
{
    static char* wb_argv[] = {(char*)"vanillatd", NULL};

    if (*argc == 0) {
        /* Workbench: the tool's icon first, then project icons, which win. */
        struct WBStartup* wb = _WBenchMsg;
        *argc = 1;
        *argv = wb_argv;
        if (wb == NULL) {
            return;
        }
        IconBase = OpenLibrary((CONST_STRPTR) "icon.library", 36);
        if (IconBase == NULL) {
            return;
        }
        for (LONG i = 0; i < wb->sm_NumArgs; i++) {
            read_tool_types(&wb->sm_ArgList[i]);
        }
        CloseLibrary(IconBase);
        IconBase = NULL;
        return;
    }

    int out = 1;
    for (int i = 1; i < *argc; i++) {
        int d = display_word((*argv)[i]);
        if (d >= 0) {
            Amiga_Pal = d;
        } else if (!disc_word((*argv)[i]) && !serial_word((*argv)[i])) {
            (*argv)[out++] = (*argv)[i];
        }
    }
    (*argv)[out] = NULL;
    *argc = out;
}

#endif
