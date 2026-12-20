#include "amiga_version.h"

/* The AmigaDOS version string: Version CONQUER finds it by the "$VER: " prefix. */
__attribute__((used)) const char Amiga_Version_String[] =
    "$VER: CONQUER " AMIGA_VERSION " (" AMIGA_VERSION_DATE ")";
