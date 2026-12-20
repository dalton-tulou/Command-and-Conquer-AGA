#ifndef COMMON_AMIGA_TRACE_H
#define COMMON_AMIGA_TRACE_H

/* Append a line to PROGDIR:trace.log (AmigaOS only; a no-op elsewhere). */
#ifdef __amigaos__
#ifdef __cplusplus
extern "C" {
#endif
void Amiga_Trace(const char* text);
#ifdef __cplusplus
}
#endif
#else
#define Amiga_Trace(text) ((void)0)
#endif

#endif
