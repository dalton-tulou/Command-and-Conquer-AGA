COMMAND & CONQUER (TIBERIAN DAWN) FOR AGA AMIGA
===============================================
Version 0.3 (26.12.2026)

This is a port of Command & Conquer (1995) to the AGA Amiga. It is based on
Vanilla Conquer, which builds on the game's source code that EA released
under the GPL in 2020. It is the DOS game with the same missions, graphics
and sound, running natively on the Amiga.

The game data (graphics, sound, maps) is NOT included. You need the files
from the original game, see below. EA released C&C as freeware in 2007.


REQUIREMENTS
------------

- An AGA Amiga (A1200 or A4000)
- A 68060 with FPU and 68060.library installed (e.g. Blizzard 1260)
- AmigaOS 3.x
- About 32 MB of fast RAM
- About 62 MB free on a hard disk or card (about 900 MB with the videos)

Tested on an A1200 with a Blizzard 1260 (68060/50 MHz) and 32 MB.


FILES YOU NEED FROM THE ORIGINAL GAME
-------------------------------------

The files come from C&C for DOS, English version 1.22, disc 1 (GDI).
Copy them from the disc (or disc image) into the game's drawer:

  AUD.MIX         1,890,646 bytes   unit voices
  CONQUER.MIX     2,271,171 bytes   units, buildings and graphics
  DESERT.MIX        677,061 bytes   desert terrain
  GENERAL.MIX     3,409,291 bytes   missions and maps
  LOCAL.MIX         114,387 bytes   fonts and text
  SCORES.MIX     39,114,329 bytes   music
  SETUP.MIX       1,742,070 bytes   menu pictures
  SOUNDS.MIX      2,121,045 bytes   sound effects
  SPEECH.MIX        947,949 bytes   EVA's voice
  TEMPERAT.MIX      639,607 bytes   temperate terrain
  TRANSIT.MIX     4,105,646 bytes   transitions and score screen
  WINTER.MIX        667,385 bytes   winter terrain

The sizes tell you whether you have the right version. Upper or lower case
in the file names does not matter.

For the Nod campaign, also copy GENERAL.MIX from disc 2 (Nod) into a
drawer called disk2 inside the game's drawer. It has the Nod missions from
mission 2 on, and has the same name as the one from disc 1:

  disk2/GENERAL.MIX   3,374,492 bytes   Nod missions


VIDEOS (OPTIONAL)
-----------------

The videos are on the discs in MOVIES.MIX. Both discs have a file with
that name, so each goes in a drawer of its own inside the game's drawer:

  disk1/MOVIES.MIX   425,266,956 bytes   from disc 1 (GDI)
  disk2/MOVIES.MIX   408,722,240 bytes   from disc 2 (Nod)

The GDI campaign only needs disc 1's videos. A video the game cannot
find is skipped, and without the briefing video the mission briefing is
shown as text when the mission starts.

With the videos the game plays the Westwood logo at every start, and the
intro on the first start. Press Esc to skip a video.

The videos have been tried on an A1200 with a 68060 card: picture and
sound play at full speed (15 frames per second) from a CF/SD card.


INSTALLATION
------------

1. Copy the game's drawer (CONQUER, CONQUER.info and CONQUER.INI) to your
   hard disk.
2. Put the MIX files listed above in the same drawer as CONQUER.
3. Optional: put the videos in the drawers disk1 and disk2 (see above).


STARTING
--------

Double-click the CONQUER icon, or type in a Shell:

  CONQUER

By default the game runs in PAL, 320x256, which gives the map a little more
room than the DOS version, and the sidebar six rows of build icons instead of
four. For the original NTSC picture (320x200, 60 Hz)
type:

  CONQUER NTSC

From Workbench, choose the mode with the tool type DISPLAY=PAL or
DISPLAY=NTSC in the icon's information.

The game is controlled like the original, with mouse and keyboard.


WHAT WORKS
----------

- The GDI campaign
- Music, sound effects and speech
- Saving and loading. Saved games (savegame.000 and so on) go in the
  game's drawer.

Without the videos, the mission briefing is shown when a mission starts.
You can also see it at any time under "Options".


NOT YET SUPPORTED
-----------------

- The Nod campaign has so far only been tried in an emulator (FS-UAE):
  its missions load, but it has not been played through.
- Multiplayer (network and null-modem cable)


OTHER
-----

The game writes a log, debug.log, in its drawer. Please include it when
you report a problem, together with the version: it is shown at the bottom
right of the main menu, and in a Shell "Version CONQUER" prints it.

The source code is licensed under the GNU GPL version 3. You find it, and
can report problems, at:

  https://github.com/dalton-tulou/Command-and-Conquer-AGA

Command & Conquer and the game data belong to Electronic Arts.
