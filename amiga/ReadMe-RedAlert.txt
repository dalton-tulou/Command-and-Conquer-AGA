COMMAND & CONQUER: RED ALERT FOR AGA AMIGA
==========================================
Early test version

This is a port of Command & Conquer: Red Alert (1996) to the AGA Amiga. It
is based on Vanilla Conquer, which builds on the game's source code that EA
released under the GPL in 2020. It is the DOS game's 320x200 mode with the
same missions, graphics and sound, running natively on the Amiga.

This is an early test version. Little has been played through yet: expect
problems, and please report them.

The game data (graphics, sound, maps, videos) is NOT included. You need the
files from the original discs, see below. EA released Red Alert as
freeware in 2008.


REQUIREMENTS
------------

- An AGA Amiga (A1200 or A4000)
- A 68060 with FPU and 68060.library installed (e.g. Blizzard 1260)
- AmigaOS 3.x
- About 32 MB of fast RAM
- About 940 MB free on a hard disk or card (460 MB with disc 1 only)


FILES YOU NEED FROM THE ORIGINAL GAME
-------------------------------------

The files come from Red Alert, EA's 1999 re-release (the freeware discs):
disc 1 (Allied, volume CD1) and disc 2 (Soviet, volume CD2). Each disc's
MAIN.MIX has that side's data and videos, and both have the same name, so
each goes in a drawer of its own inside the game's drawer:

  REDALERT.MIX         25,046,328 bytes   from INSTALL on either disc
  disk1/MAIN.MIX      454,605,294 bytes   from disc 1 (Allied)
  disk2/MAIN.MIX      500,577,414 bytes   from disc 2 (Soviet)

The sizes tell you whether you have the right version. Upper or lower case
in the file names does not matter. The installer page makes the archive
with these files from your discs.


STARTING
--------

Double-click the Allied or the Soviet icon in the game's drawer. Each starts
the game as if that disc were in the drive: the first start plays that
side's intro. Press Esc to skip a video.

From a Shell, type REDALERT DISC=1 or REDALERT DISC=2 (or ALLIED, SOVIET).

By default the game runs in PAL, 320x256, which gives the map a little more
room than the DOS version, and the sidebar six rows of build icons. For the
NTSC picture (320x200, 60 Hz) choose the tool type DISPLAY=NTSC in the
icon's information, or add NTSC in the Shell.


WHAT WORKS
----------

Tried so far, mostly in an emulator (FS-UAE):

- The intro videos, also at full speed on an A1200 with a 68060
- The first Allied missions start and can be played
- A Soviet briefing video and mission start


OTHER
-----

The game writes a log, debug.log, in its drawer. Please include it when
you report a problem, together with the version: in a Shell
"Version REDALERT" prints it.

The source code is licensed under the GNU GPL version 3. You find it, and
can report problems, at:

  https://github.com/dalton-tulou/Command-and-Conquer-AGA

Command & Conquer: Red Alert and the game data belong to Electronic Arts.
