#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#endif

#ifdef __amigaos__
extern "C" unsigned long Amiga_Timer_Us(void);
#endif

static class DebugStateClass
{
public:
    DebugStateClass()
        : File(nullptr)
    {
        /* Windows doesn't attach to the console by default so printing to stderr does nothing. */
#if defined(_WIN32) && _WIN32_WINNT >= 0x0501
        /* Attach to the console that started us if any */
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            /* We attached successfully, lets redirect IO to the consoles handles if not already redirected */
            if (_fileno(stdout) == -2 || _get_osfhandle(fileno(stdout)) == -2) {
                freopen("CONOUT$", "w", stdout);
            }

            if (_fileno(stderr) == -2 || _get_osfhandle(fileno(stderr)) == -2) {
                freopen("CONOUT$", "w", stderr);
            }

            if (_fileno(stdin) == -2 || _get_osfhandle(fileno(stdin)) == -2) {
                freopen("CONIN$", "r", stdin);
            }
        }
#endif
    }

    ~DebugStateClass()
    {
        if (File != nullptr) {
            fclose(File);
        }

        File = nullptr;
    }

    FILE* File;
} DebugState;

/**
 * Main log function, intended to be used from behind macros that pass in file and line details.
 */
void Debug_String_Log(unsigned level, const char* file, int line, const char* fmt, ...)
{
    static const char* levels[] = {"NONE", "FATAL", "ERROR", "WARN", "INFO", "DEBUG", "TRACE"};
    assert(level <= 6);

    /* If we have a file pointer set we are logging to a file */
    if (DebugState.File != nullptr) {
        va_list args;
#ifdef __amigaos__
        /* Seconds since the first log line, from the E-clock. */
        static unsigned long start = Amiga_Timer_Us();
        unsigned long ms = (Amiga_Timer_Us() - start) / 1000;
        fprintf(DebugState.File, "%4lu.%03lu ", ms / 1000, ms % 1000);
#endif
        fprintf(DebugState.File, "%-5s %s:%d: ", levels[level], file, line);
        va_start(args, fmt);
        vfprintf(DebugState.File, fmt, args);
        fprintf(DebugState.File, "\n");
        va_end(args);
#ifdef __amigaos__
        /* Each flush is a DOS write (about 50 ms in UAE), so at most once a second. */
        static unsigned long last_flush;
        unsigned long now = Amiga_Timer_Us();
        if (level <= 3 /* WARN */ || now - last_flush >= 1000000UL) {
            fflush(DebugState.File);
            last_flush = now;
        }
#else
        fflush(DebugState.File);
#endif
    }

#ifdef __amigaos__
    /* Amiga: the console window is slow and hidden behind the game screen; the file is enough. */
    if (DebugState.File != nullptr) {
        return;
    }
#endif
    /* Don't print file and line numbers to stderr to avoid clogging it up with too much info */
    va_list args;
    fprintf(stderr, "%-5s: ", levels[level]);
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
    fflush(stderr);
}

void Debug_String_File(const char* file)
{
    if (DebugState.File != nullptr) {
        fclose(DebugState.File);
    }

    DebugState.File = fopen(file, "w");
}
