#ifndef AMIGA_VERSION_H
#define AMIGA_VERSION_H

/*
** Version of the Amiga port. Raise it for each release, and change the date (day.month.year,
** as the AmigaDOS Version command shows it) and the version in amiga/ReadMe.txt with it.
*/
#define AMIGA_VERSION      "0.3"
#define AMIGA_VERSION_DATE "26.12.2026"

#ifdef __cplusplus
extern "C" {
#endif

/* "$VER: CONQUER 0.3 (26.12.2026)", for the Version command and Workbench's Information. */
extern const char Amiga_Version_String[];

#ifdef __cplusplus
}
#endif

#endif
