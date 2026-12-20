/*
** Amiga_Trace: append a line to PROGDIR:trace.log with dos.library only.
**
** For finding where the game stops on the Amiga: it works before main() and does not
** depend on the C library's stdio. Each call opens, appends and closes the file, so the
** line is on disk even if the program hangs or crashes right after.
*/
#ifdef __amigaos__
#include <proto/dos.h>
#include <string.h>

#include "amiga_trace.h"

void Amiga_Trace(const char* text)
{
    BPTR file = Open((CONST_STRPTR) "PROGDIR:trace.log", MODE_READWRITE);
    if (!file) {
        return;
    }
    Seek(file, 0, OFFSET_END);
    Write(file, (APTR)text, strlen(text));
    Write(file, (APTR) "\n", 1);
    Close(file);
}

#ifdef AMIGA_TRACE_CTORS
typedef void (*Amiga_Func)(void);
extern Amiga_Func __CTOR_LIST__[];
#endif

/* Runs before the C++ static constructors: shows whether the program starts at all. */
__attribute__((constructor(101))) static void Amiga_Trace_Start(void)
{
    BPTR file = Open((CONST_STRPTR) "PROGDIR:trace.log", MODE_NEWFILE);
    if (file) {
        Close(file);
    }
    Amiga_Trace("start (before static constructors)");
#ifdef AMIGA_TRACE_CTORS
    /*
    ** Diagnosis only: run the constructors here, in libnix's order, with each address in
    ** the log first. libnix runs them again afterwards.
    */
    {
        Amiga_Func* p0 = __CTOR_LIST__ + 1;
        Amiga_Func* p = p0;
        static const char hex[] = "0123456789abcdef";
        while (*p) {
            p++;
        }
        {
            char line[] = "base 00000000";
            unsigned long v = (unsigned long)Amiga_Trace_Start;
            int i;
            for (i = 0; i < 8; i++) {
                line[12 - i] = hex[(v >> (i * 4)) & 15];
            }
            Amiga_Trace(line);
        }
        while (p > p0) {
            Amiga_Func f = *--p;
            char line[] = "ctor 00000000";
            unsigned long v = (unsigned long)f;
            int i;
            if (f == Amiga_Trace_Start) {
                continue;
            }
            for (i = 0; i < 8; i++) {
                line[12 - i] = hex[(v >> (i * 4)) & 15];
            }
            Amiga_Trace(line);
            f();
        }
        Amiga_Trace("all constructors done");
    }
#endif
}
#endif
