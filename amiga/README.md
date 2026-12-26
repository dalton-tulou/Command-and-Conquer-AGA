# The Amiga build

The game is cross-compiled for AmigaOS (68060 with FPU, AGA) and runs in FS-UAE.

## Tools

- **Compiler:** m68k-amigaos-gcc 16.2 (AmigaDev 16.2-rc27) in `~/opt/amiga-gcc/16.2-rc27`.
  `-m68060 -mhard-float` selects the multilib `libm020/libm881` (built for `-m68020-60`).
  Its libgcc has no 64-bit `mulu.l`/`divu.l`, so 68060.library is not needed for them.
- **SDL 1.2 header files:** the game's key codes (`VK_`) are SDL 1.2's. The library is not linked.
  The headers are in `~/dev/tools/sdl12-gcc16/include/SDL`, built from amiga-gcc's
  `projects/libSDL12` with the same compiler.
- Other paths are set with `-DAMIGA_GCC_PREFIX=...` and `-DAMIGA_SDL_PREFIX=...`.

## Version

The port's version number is in `common/amiga_version.h` (`AMIGA_VERSION`, now 0.2, and the
date). Raise it for every release and change the version line at the top of the players'
`amiga/ReadMe.txt` at the same time. Each release is tagged `release/td/<version>` in git. The number shows:
- at the bottom right of the main menu and in the options menu, as `V0.2 R19 0589079`
  (`R` is the number of commits and last comes the commit; `~` before it means uncommitted changes),
- in the Shell with `Version CONQUER` (the string `$VER: CONQUER 0.2 (21.12.2026)` in
  `amiga_version.c`),
- at the start of `debug.log`.

## Building

```bash
cmake -S . -B build-m68k -DCMAKE_TOOLCHAIN_FILE=$PWD/amiga/cmake/m68k-amigaos.cmake -DSDL1=ON -DSDL2=OFF -DOPENAL=OFF -DNETWORKING=ON -DAMIGA_PROTO=ON -DBUILD_VANILLARA=OFF -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build-m68k -j8
```

## Running in FS-UAE

```bash
cd tools && npx tsx src/uae-game.ts
```

The script puts the game (stripped) in `build-m68k/uae/boot` and starts an A1200 with a
Blizzard 1260 and 32 MB, with the PAL chipset. DH1: is the game data, DH2: Workbench.

The game data is the DOS data in `data-dos/`, PAL 320×256. The game switches to DOS mode by
itself (LOCAL.MIX is there, CCLOCAL.MIX is not). `--ntsc` runs the NTSC chipset and starts the
game with `NTSC` (320×200). `--intro` writes `PlayIntro=yes`: the first start as in the package
with the videos (the intro, then straight to the side selection). `--wb` starts the game from
Workbench (through a project icon in `SYS:WBStartup`) instead of from the Shell, so that the tool
types are tried.

## Null modem

The multiplayer menu's "Null Modem" runs the game's IPX network game over the serial port
(`common/amiga_serial.cpp`). Both machines must use the same speed. Settings as arguments in the
Shell or tool types in the icon:

```
CONQUER BAUD=38400 SERIALDEVICE=serial.device SERIALUNIT=0 RTSCTS
```

The default is 38400 baud, `serial.device` unit 0 and no handshaking. `RTSCTS` turns on hardware
handshaking and needs a cable with RTS and CTS crossed. `debug.log` writes the port and speed,
and on closing the number of frames sent, received and broken.

Two machines in FS-UAE with a virtual cable:

```bash
cd tools && npx tsx src/uae-nullmodem.ts --dump
```

FS-UAE can only listen on TCP for the serial port, so machine A listens on 6001, B on 6002, and
the script connects them (`tools/src/cable.ts`). `--dump` prints every frame with its length and
CRC check. Other arguments go to `uae-game.ts` for both, e.g. `--arg BAUD=19200`.

### Two games against each other without windows

`tools/nullmodem-test.sh` runs two Mac builds against each other over a null-modem cable on TCP
and checks that they stay in sync (`amiga/NULLMODEM.md` section 5). The tools for playing
against the original in DOSBox are on the branch `nullmodem-dos`.

## Display mode: PAL or NTSC

The DOS game can be shown in two ways:

- **PAL 320×256** (default): the map uses all 256 rows, a little over two cells more than in the
  original DOS, and the sidebar extends to six build slots per column. The menus, score screen,
  map selection and other full-screen pictures are 320×200 and are shown centred with 28 black
  rows above and below. The display window is always 256 rows. (Shrinking it to 200 rows to save
  bitplane DMA was tried but removed: it needed Intuition's viewport to be changed behind its
  back, and Intuition put the screen's size back when it rebuilt the display.)
  The pixels become almost square, so about 20 % flatter than on a 4:3 screen with the original
  DOS.
- **NTSC 320×200**: the original picture, 60 Hz. Gives the original proportions on screens that
  stretch NTSC's 200 rows over the full height; many scalers and scandoublers do not.

The choice is made with an argument in the Shell or a tool type in the icon:

```
CONQUER PAL
CONQUER NTSC
```

In the icon (`CONQUER.info`, which the package creates): `DISPLAY=PAL` or `DISPLAY=NTSC` (also
just `PAL` or `NTSC`). The package's icon has `DISPLAY=PAL` and `(DISPLAY=NTSC)` as a disabled
alternative. A project icon that starts the game can also have the tool type, and it then wins
over the program's. `debug.log` writes which mode was chosen.

The icon's picture, the logo from the title screen, is read by `amiga-package.ts`, `uae-game.ts` and
`pages.ts` from `ref/icon/conquer-logo-200x100-magicwb.png` (made with `logo-icon.ts`, see the installer
page below; gitignored, not in the repository): a PNG with a palette in Workbench 3.x's four colors (grey 170,170,170, black,
white, blue 102,136,187) or in the 8 MagicWB colors (those and 123,123,123, 175,175,175,
170,144,124, 255,169,151; the icon then gets 3 bitplanes), any size (the current one is 200×100).
A transparent color becomes the grey background, and other colors give an error. If the file is missing, a small "C&C" is drawn.

Technically: `ScreenHeight` becomes 256 in PAL. `AMIGA_GAME_VIEW` (externs.h) switches the screen
display: the whole picture once a mission has started (end of `Start_Scenario`), only the top
200 rows centred in the menus (`Select_Game`), Red Alert's startup (`Init_Game`), the score screen, the map selection and Red
Alert's text briefing (`BGMessageBox`, which puts the previous display back afterwards). The
mouse's y coordinate is shifted the same way. Dialogs that are centred on the screen height
(load/save, the message box, options, sound, visual and game settings) use `DIALOG_SCREEN_H()`
(externs.h), which is the shown height: 200 rows in the menus and 256 in the game. Otherwise, for
example, the load dialog in the main menu ended up 28 rows too low and was clipped. Dialogs with
fixed coordinates for 200 rows still end up a little above the middle in the game.

Without the mission's briefing video, the mission briefing (the same dialog as "Mission
briefing" in the options menu) opens when a new mission has started and the map is shown. It is
not shown after a restart or a loaded game. With `AMIGA_START` it is only shown with
`AMIGA_BRIEFING=1`. `debug.log` has lines "Scenario load: …" with the time of every step in
loading a mission.

Logs in `build-m68k/uae/boot`:

- `debug.log`: the game's log (`AMIGA_LOG`).
- `trace.log`: trace lines from `Amiga_Trace` (`common/amiga_trace.h`), written directly with
  dos.library. Works even before `main` and when the rest of the program hangs.

Debug switches (`AMIGA_START`, `AMIGA_SIDEBAR` and others) are set with `--env NAME=VALUE`.
`AMIGA_START=1` starts GDI mission 1; `AMIGA_SIDE=nod` gives Nod and `AMIGA_MISSION=<n>`
mission n (variant A, east).

**Nod's missions.** The DOS release's `GENERAL.MIX` is on both discs with different contents: the
GDI disc's has the GDI missions (`SCG*`), the Nod disc's the Nod missions from 2 on (`SCB*`);
mission 1 for both sides is in both. The game reads the GDI disc's next to the game and the Nod
disc's as `disk2/general.mix` (registered after it, so shared files come from the GDI disc's).
Tried in FS-UAE: Nod mission 2 loads and starts (`AMIGA_MISSION=2`).
`AMIGA_LOADING_DELAY=<ms>` holds each step in the loading box, so it can be seen.
`AMIGA_DUMP=PROGDIR:frame.raw` saves the shown picture once, at frame `AMIGA_DUMP_FRAME` (300 if
not given): width and height (16 bits LE), the rows, then the palette of 768 bytes. Next to it
goes `<name>.planes` in the same format, read back from the bitplanes, to check the C2P.
`AMIGA_DUMP_EVERY=<n>` instead saves a series, `<name>.<frame>` every nth frame.
`AMIGA_UNSHROUD=1` draws the whole map without shroud. `AMIGA_WIN=<frame>` wins the mission at
that frame, to reach the score screen.
The lines in `debug.log` have time stamps in seconds from the first line; the file is flushed at
most once a second (always on warnings and errors).
On the Amiga they are read with dos.library `GetVar` (`common/amiga_env.c`). libnix's own
`getenv` does not read `ENV:`. Each variable is read once.

## Timing

Every five seconds the game writes a report in `debug.log` (`common/amiga_stats.h`). It shows game
ticks and shown frames per second, and for each measured part its share of the time and the mean
time per call:

- `input`, `render` and `logic` in the main loop (`Map.Input`, `Map.Render`, `Logic.AI`)
- `sync`: waiting for the next game tick, with frames shown meanwhile
- `show` and `c2p`: one frame to the screen, and the C2P part of it
- `sleep`: sleep in `Frame_Limiter`

The time is measured with the E-clock (timer.device `ReadEClock`).

## Running on a real Amiga

```bash
cd tools && npx tsx src/amiga-package.ts
```

The script makes `build-m68k/package/CONQUER` with the game, a `CONQUER.INI` (data in
`PROGDIR:`), the players' readme (`ReadMe.txt`, from `amiga/ReadMe.txt`) and the MIX files of the
DOS data with sound and music, about 60 MB, the Nod disc's `GENERAL.MIX` in `disk2/` (Nod's
missions from 2 on, see above), plus the videos in `disk1/` and `disk2/` (about 830 MB) if they
are in `data-dos/` (`--no-movies` leaves them out). Other languages are not included (`--all`
takes everything). Copy the directory to the Amiga and start `CONQUER` from the Shell.
The program is called `CONQUER` like the original's `CONQUER.EXE` (the build in `build-m68k` is
still called `vanillatd`, Vanilla Conquer's name; the packaging renames it).
The program sets its own stack of 1 MB (libnix `__stack`), so `Stack` is not needed.
It runs at priority 19, above all normal processes but below input.device (20): the game does not
sleep when it is behind, and above 20 the mouse and keyboard would stop responding.
`AMIGA_PRI=<n>` changes the value. The old priority is restored when the game exits.
Clocks and waiting go through timer.device (the E-clock and `UNIT_MICROHZ`): libnix's `usleep` and
`std::chrono` only move in steps of 20 ms. The game's 60 Hz timer is counted exactly
(`time × 60 / 1000`; Vanilla Conquer's `1000 / 60` = 16 ms gives 62.5 Hz), so normal speed is
15 ticks/s as in DOS.
Between ticks the main task sleeps in `Wait()` (`Sync_Delay` in `conquer.cpp`,
`Amiga_Sync_Wait`): a VERTB interrupt server signals every vertical blank, and then input is
read, the map is drawn and the picture is shown; a timer.device request signals when the next
tick is to begin. The logic still runs in the main task. Menus and dialogs show their pictures at
the vertical blank. No waiting is counted in milliseconds, and `FrameLimit` in `CONQUER.INI` is
not used on the Amiga. A frame where nothing has changed (the surface not locked or written,
pointer and meter unchanged) skips the C2P, which otherwise compares the whole picture (~5.5 ms
on the A1200); `debug.log` counts them as `skip`. The wait loop only redraws the map
(`Map.Render`) after input, mouse movement or when the view has scrolled: the units only move in
ticks, and the map is drawn then anyway.

Requirements: AGA, a 68060 with FPU and 68060.library installed (common with a Blizzard 1260),
AmigaOS 3.x and about 32 MB of fast RAM.

### The installer page (GitHub Pages)

`web/install/` is a page where players drop the two DOS discs (ISO images, or RAR, ZIP or 7-Zip
archives holding them), choose "Minimal" or "With the videos" and PAL or NTSC, and get `conquer.lha`: the same
drawer as `amiga-package.ts` makes. Everything runs in the browser and nothing is uploaded.

```bash
cd tools && npx tsx src/pages.ts
```

builds the page in `build-m68k/pages`: the page, libarchive.js (RAR, ZIP and 7-Zip, from
`tools/node_modules`), `base.lha` (the stripped game and `ReadMe.txt`, compressed with `lha`, which must be
installed), the game's icon in two versions, `icon-pal.info` and `icon-ntsc.info` (the logo
from the title screen in the 8 MagicWB colors, `ref/icon/conquer-logo-200x100-magicwb.png`, made with
`npx tsx src/logo-icon.ts --magicwb ../ref/icon/conquer-logo-200x100-magicwb.png 100 200`, with the tool
type `DISPLAY=PAL` or `DISPLAY=NTSC`), and `build.json` (the version, and the size and SHA-256 of every
disc file, read from `amiga/ORIGINAL-FILES.md`). To look at it, run the preview configuration
`installer` or `node tools/serve.mjs build-m68k/pages`. `--publish` also copies the page to `docs/`
on the current branch (main) and commits only that; GitHub Pages serves the branch `main`,
folder `/docs`. Pushing is done by hand.

On the page:

- An ISO image is read in place (`iso.js`, ISO 9660 without Joliet); each file is a slice of
  the dropped file. An archive is opened with libarchive.js, which holds the whole archive and
  the unpacked image in memory, about 1–1.5 GB per disc.
- The disc is told by its volume label (`GDI`, `NOD`) or the size of `GENERAL.MIX`. Every MIX
  file is checked against `build.json` (SHA-256; the videos by size only). A file with another
  size or hash is marked as not the known v1.22 file, but can still be used.
- `lha.js` writes level-2 headers and stores the MIX files without compression (`-lh0-`): they
  hardly shrink, and the archive can refer to the dropped files instead of copying them. The
  game's own files come first, as they are in `base.lha`, then `CONQUER.info` for the chosen
  display mode, `CONQUER.INI` (`PlayIntro=yes` with the videos) and the MIX files.
- Where the browser has `showSaveFilePicker` (Chrome, Edge) the file is chosen first and
  written in 16 MB pieces; elsewhere the archive is a Blob that is downloaded.

Tested in the browser pane (Chromium) with the v1.22 ISO images, a ZIP holding the GDI image
and a RAR with another game's ISO image: the archives pass `lha t` and unpack to the same files
as `data-dos/`. LhA on Workbench 3.1 in FS-UAE unpacked the minimal archive ("all files OK"),
and the game started from the drawer. Not yet tried: Firefox and Safari, a RAR of the C&C
discs, and a real Amiga.

Each page has tabs at the top for the two games. Red Alert's page is `web/redalert`, with the
same scripts, which read what differs between the games from `build.json`:

```bash
cd tools && GAME_BUILD=../build-m68k-ra npx tsx src/pages.ts --ra
```

builds it in `build-m68k-ra/pages` from the Red Alert build
(`GAME_BUILD` points at it). `--publish` puts it in `docs/redalert/`, and Tiberian
Dawn's page leaves that folder in place. The archive `redalert.lha` holds the drawer `REDALERT`
with `REDALERT`, `ReadMe.txt` (`amiga/ReadMe-RedAlert.txt`), the project icons `Allied.info`
and `Soviet.info` (tool types `DISC=1` or `DISC=2` and `DISPLAY`; the sides' emblems from
`ref/icon/ra-candidates/emblems-v3/allied-1.png` and `soviet-1.png`), `REDALERT.INI`
(`DOSMode=yes`, both intros on with the videos, off without) and `REDALERT.MIX` from either
disc. Each disc (Allied in `disk1/`, volume `CD1`; Soviet in `disk2/`, `CD2`) has one
encrypted `MAIN.MIX` with everything else; the page takes it apart (`web/install/ramix.js`:
the header's Blowfish key is RSA-encrypted with the game's public key, as `common/pkstraw.cpp`)
and writes the archives in it as they are: `ALLIES`, `CONQUER`, `GENERAL`, `INTERIOR`,
`RUSSIAN`, `SCORES`, `SNOW`, `SOUNDS` and `TEMPERAT.MIX` (85 MB, byte for byte the same on both
discs) once in `REDALERT/`, and with "With the videos" `MOVIES1.MIX` (369 MB) in `disk1/` and
`MOVIES2.MIX` (415 MB) in `disk2/`. The scenario editor's `EDHI` and `EDLO.MIX` are left out.
In place of `MAIN.MIX` each disc's drawer gets an empty archive of 10 bytes: the game looks for
a `MAIN.MIX` to know that a disc's data is there (`Change_Local_Dir`), and finds the archives
loose before it looks inside one. `ORIGINAL-FILES.md` lists the archives inside `MAIN.MIX`
(`tools/src/ramix.ts list` shows them, `extract` writes them out). `REDALERT.MIX` is checked by
SHA-256, `MAIN.MIX` by size. Without disc 2 the Soviet icon is left out.

Tested in the browser pane with the two ISO images of EA's 1999 re-release (2026-12-21): both
discs were recognised; "Minimal" gave a 106 MB archive ("With the videos" would be 855 MB, not
written) that `lha t` passes, with the archives' SHA-256 as in `ORIGINAL-FILES.md` and both intros
off. Unpacked and run in FS-UAE with the `redalert` branch's build (the game is not on `main`
yet: build the page with `GAME_BUILD` pointing at that build): the Allied icon starts at the main
menu, and Allied mission 1 shows its briefing as text (it waits for OK, also with
`AMIGA_START`) and runs at 20 ticks/s, the same as with the whole `MAIN.MIX`. With `MOVIES1.MIX`
loose in `disk1/` the briefing videos play. Not yet tried on an Amiga.

## Screen and input

The main loop, the ticks, VBlank and what happens over time are described in
[MAINLOOP.md](MAINLOOP.md), with a timeline.

`common/amiga_screen.c` opens a Lores screen with 8 bitplanes, PAL 320×256 or NTSC 320×200, and
a borderless window for mouse and keyboard. The pointer is moved to the middle of the screen when
it opens (input.device): otherwise it stays in a corner and the game scrolls the map there. If
PAL or NTSC cannot be opened (usually the monitor is missing in `DEVS:Monitors`), the default
monitor is used, and `debug.log` gets a warning with OpenScreen's error code.
Keys are translated with the US layout; `To_ASCII` works out the character straight from the
SDL 1.2 symbol (`sdl_keymap.h` is for SDL2's scan codes and does not fit). `video_amiga.cpp`
keeps the game's pages as chunky buffers in fast RAM. Every frame the visible page is converted
to bitplanes with C2P directly in chip memory. Only the 32-pixel groups that have changed since
the last frame are converted (a copy of the picture is kept in fast RAM), since the writes to
chip memory are what costs. The mouse pointer is drawn by the program into the page before the
conversion and removed afterwards.

By default the conversion is done by Mikael Kalms' `c2p_rect` (`common/kalmsc2p`, public domain,
from kalms-c2p). It does the same merge steps as the C version but spreads the writes to chip
memory between the calculations, so that the 68060 computes while the chip bus takes the data.
The routine is changed so that it reads its arguments from the stack and is called as a normal C
function. First each row is compared against the copy, which gives a mask of changed groups. Rows
with the same mask are merged into rectangles, and each contiguous run of groups in them becomes
one call. The routine needs the bitplanes to follow each other at the same distance. That is
checked when the screen opens, and otherwise the C version is used.
`debug.log` writes `C2P: ...` with the chosen variant.

When the map scrolls, the game moves the map picture in its chunky page and draws only the new
edges. The same move is then made with the blitter and in the copy with `memmove`
(`Amiga_Screen_Scroll`), so that the C2P only sees the edges as changed.

The screen has two bitmaps (Intuition's `ScreenBuffer`, shared with the side selection). The
blitter copies the shown bitmap, shifted, to the hidden one. The C2P draws the rest there, and the
bitmap is shown with `ChangeScreenBuffer` from the next VBlank. After that everything is drawn in
it until the map scrolls again. So the shown picture is never changed by the blitter, which gave
flicker when the map was moved in place. Before the blitter writes to the old bitmap, the
processor waits for Intuition's word that it is no longer shown (`dbi_SafeMessage`).

The 8 bitplanes follow each other and are moved with a single blit, as a picture 8 screens high
(AGA's `BLTSIZV`/`BLTSIZH`). The processor starts it and carries on. The C2P compares against the
copy while it runs and waits for it only before it writes.

Only the map columns that the C2P does not convert anyway are blitted. What is converted again
from chunky is:
- the rows outside the moved ones (the tab row, the new edge rows);
- the new columns, rounded to 32-pixel groups.

When shifting, the blit starts one word into the edge groups, since the first word of each row
gets garbage bits. It is an ascending blit when moving right and a descending one when moving
left.

The C2P writes the groups outside the map (the sidebar) into both bitmaps, so they never need to
be copied. While a scrolled picture waits to be shown, a group that lies partly on the map only
gets its words outside the map in the shown bitmap. After a full conversion, the loading box or
the side selection the bitmaps differ, and the next scroll converts those groups in the full
height.

A chain with one blit per bitplane from the `QBlit` interrupt sometimes gave wrong bitplanes in
FS-UAE and is not used. Every hundredth move `debug.log` writes `Scroll blits N, not moved N,
CPU waited N us for the blitter and N us for the buffer swap`.

- `AMIGA_SCROLL_BLIT=0` turns off the blitter move, for comparison. `AMIGA_DBUF_OFF=1` removes
  the second bitmap (then there is neither a blitter move nor a double-buffered side selection).

- `AMIGA_C2P=c` selects the C version, for comparison.
- `AMIGA_C2P_BENCH=1` converts a random full-screen picture 20 times with each variant when the
  screen opens, logs the time per screen and checks that the bitplanes are identical. UAE's times
  say nothing about the chip bus; measure on real hardware.
- `AMIGA_FPS=1`, or the Help key (End in FS-UAE), shows a meter at the bottom left: `NOW` is the
  time since the last frame that changed the screen, `PEAK` the longest frame in the last
  `AMIGA_FPS_WINDOW` ms (default 2000), both in tenths of a ms. Frames where only the meter
  itself changed are not counted. It is drawn in chunky like the pointer, so only its few 32-pixel
  groups are converted.

The noise on the screen where you choose a side (`CHOOSE.WSA`, 30 frames of 320×156) changes
almost every pixel in every frame. The original read the animation from `TRANSIT.MIX` on disk,
with four seeks and about 52 KB per frame. On the Amiga the whole file is read at once, and all
frames are decoded and converted to planar in fast RAM when the screen opens (about 3 MB,
~240 ms in UAE).

The screen is then shown entirely without the normal C2P (`Amiga_Side_*` in `amiga_screen.c`):
- **Double buffering:** Intuition allocates a second bitplane buffer (`AllocScreenBuffer`). Each
  noise picture is copied straight into the hidden buffer, which is swapped in with
  `ChangeScreenBuffer`. A new picture every third VBlank: 16.7 frames/s in PAL (the original waits
  3 ticks of 1/60 s, so 20 frames/s; NTSC gives 20).
- **The text** under the noise (rows 180–199) is drawn in chunky as in the original; the
  32-pixel-wide columns that have changed are converted with `c2p_rect` into both buffers.
- **The pointer** is two attached sprite pairs (sprites 2+3 and 4+5, 32 pixels wide, 15 colors)
  that the VBlank server moves to the mouse position, 50 times per second. The colors are in one
  of the palette's 16-color banks (`VideoControl` with `VTAG_SPODD_BASE_SET`): the bank the noise
  uses least is chosen when the frames are loaded, and the noise's pixels in it are moved to the
  nearest other color (in UAE bank 15, 6,148 of 1.5 million pixels). The bank's registers get the
  pointer's colors; afterwards the game's palette is put back.

`debug.log` writes the chosen bank, `double buffer on` and the frame rate (`Side selection: ...`).
`AMIGA_SIDE_DBUF_OFF=1` gives the old path (the frames into the bitplanes with
`Amiga_Screen_Put_Planar`, the pointer in software), `AMIGA_SIDE_SPRITE_OFF=1` double buffering
without the sprite pointer (the pointer is then not shown), and `AMIGA_SIDE_PLANAR_OFF=1` decodes
the WSA file for every frame as before, but from memory.

`wwkeyboard_amiga.cpp` translates the Amiga's raw key codes to the game's.

## Sound

`common/soundio_amiga.cpp` is the sound driver for Vanilla Conquer's `soundio_common.cpp`. The
game decodes the sounds in blocks and queues them per sound track (at most five at once). The
driver mixes them in software into one mono stream and plays it as 14 bits on all four Paula
channels: channels 0 and 1 with the high 8 bits at volume 64, channels 3 and 2 with the low
6 bits at volume 1. The channels are allocated through audio.device and then driven directly.
Three buffers of 1024 samples in chip memory rotate; the mixing happens in the interrupt for
channel 0. The period is 161 (PAL, 22,030 Hz) or 162 (NTSC, 22,096 Hz), and all sounds are
22,050 Hz, so nothing is resampled. The music is streamed from `scores.mix` as in the PC version.

IMA ADPCM is decoded by adpcm-68k (`common/adpcm68k`, MIT, Mikael Kalms), changed to Westwood's
nibble order, and so that all entry points read their arguments from the stack and are called as
normal C functions (`adpcm68k/ADPCMDecoder68000.h`). It is assembled with vasm (`vasmm68k_mot` in
the toolchain).
The result is bit-exact against the C decoder (`AMIGA_ADPCM_CHECK`, 2,500 blocks in UAE).
WS-SND1 (ten 8-bit effects) is decoded by the existing C code.

Switches: `AMIGA_SOUND=0` turns the sound off, `AMIGA_SOUND_STATS=1` logs buffers per second,
the number of simultaneous sounds, peak level and clipped samples every five seconds,
`AMIGA_ADPCM_CHECK=1` also decodes every block with the C code and compares.

Debugging saved games: `AMIGA_SAVE=<frame>` saves to slot 1 in a mission, lists the save files as
the load dialog does and loads slot 1 again, and logs every step. The save files are called
`savegame.NNN` and are next to the game (`PROGDIR:`).

## Videos

The DOS discs' videos are in `disk1/MOVIES.MIX` (GDI, 64 videos, 425 MB) and `disk2/MOVIES.MIX`
(Nod, 60 videos, 409 MB, 21 of them the same as on disc 1) next to the game, locally in
`data-dos/disk1/` and `data-dos/disk2/` (taken out of the ISOs, see `amiga/ORIGINAL-FILES.md`).
`init.cpp` registers both archives if they are there, so each video is found on the disc that has
it, without swapping discs. A missing video is skipped: `Play_Movie` first asks
`Amiga_Movie_Available`, so the screen is not even faded out.

The videos are 320×156 (one 320×200) at 15 frames/s with 22,050 Hz IMA ADPCM sound (one in
stereo, mixed down), on average 147 KB/s and at most 183 KB/s from disk. Westwood's player
(`vqaloader`, `vqadrawer`, `vqatask`) reads ahead into a queue of 6 frames (`NumFrameBufs`), and
the picture is drawn 1:1 in `SysMemPage`. Changes for the Amiga:

- **The queue holds decoded frames**: each queue slot has its own picture (320×156, about 49 KB,
  6 slots ≈ 300 KB of fast RAM). The loader decodes the frame (codebook, pointers, `UnVQ`) as
  soon as it has been read (`VQA_DecodeFrame` in `vqadrawer.cpp`), so a frame that is expensive
  to decode is absorbed by the queue just like a slow disk read. The drawing step only does the
  palette, the C2P and the buffer swap. `debug.log`: "Video decoding: n frames, x ms per frame"
  (the first ~6 frames are already read in `VQA_Open` and are not counted). In FS-UAE about 1 ms
  per frame, on the A1200 7 ms.
- **Own C2P for video** (`Amiga_Video_*` in `amiga_screen.c`): the video's rows (156 of 200) go
  with Kalms' full-screen routine `c2p1x1_8_c5_040` (`common/kalmsc2p`, public domain, for
  040/060, changed to stack arguments) straight from the queue's decoded frame to the hidden
  bitmap, which is shown from the next vertical blank (ChangeScreenBuffer, as in the side
  selection). No comparison with the last frame, no copy to `SeenBuff`, no pointer. The normal
  display stands still during the video; afterwards `SeenBuff` gets the last frame. Needs a width
  of 320, bitplanes after each other without row padding, and two bitmaps; otherwise the frames
  go the normal way. `AMIGA_VIDEO_C2P_OFF=1` turns it off. `debug.log`: "Video C2P: n frames,
  x ms C2P and y ms waiting for the bitmap per frame". In FS-UAE 1.6–1.8 ms per frame, on the
  A1200 12–16 ms.

- **The sound** (`vqaaudio_amiga.cpp`): the sound from the queue is moved in blocks of 1024
  samples to a track of its own in the Paula mixer with up to 48 blocks
  (`Amiga_Sound_Set_Queue`), so it keeps playing in the audio interrupt while the player reads
  from disk. The video's clock is the number of samples mixed from the track, minus the mixer's
  latency (1.5 buffers). If the queue runs out, the clock stops with the sound, and the frames
  wait instead of drifting apart. Without sound (`AMIGA_SOUND=0`) the clock runs on a 60 Hz
  timer.
- **Skipping:** `VQACFGF_NOSKIP` is off, so frames are skipped if they fall behind the sound.
- **The loading box:** the logo video plays while the game loads, and as long as the loading box
  is shown no frames go to the screen (black picture, but sound). If the box was shown again after
  the video, the menu became black: the box's palette was left. When the video archives are there,
  the box is therefore turned off completely when they are registered (`Amiga_Loading_Off`); the
  steps are still logged.
- **The end of the video:** `VQA_Play` ended when reading reached the end of the file and dropped
  the frames in the queue. On the Amiga they are drawn first.
- **The log:** after each video `debug.log` writes "Video X.VQA: n frames, n drawn, n skipped,
  t ms", and every time frames are skipped "Video: skipped n frames (a-b), wanted frame c at
  t/60 s" (`vqadrawer.cpp`).

The logo video plays at every start and the intro at the first start (the package writes
`PlayIntro=yes` when the videos are included; the game writes back `no` itself). `uae-game.ts`
writes `PlayIntro=no`. With `AMIGA_START` the videos only play with `AMIGA_VIDEO=1`.
Tried in FS-UAE: LOGO 418 of 418 frames in 27.9 s, LANDING 156 of 156, none skipped; the
pictures are right.

**A1200** (2026-12-16, Blizzard 1260, data on an SD card, `build-m68k/a1200-logs/run-video1`):
LOGO, the side selection's briefing and LANDING at 14.8 frames/s without skipped frames (stopped
with Esc). Decoding 6.8–7.5 ms and C2P 12.3–15.7 ms per frame (about 50 KB to chip RAM, roughly
4 MB/s), waiting for the bitmap under 0.1 ms: about 20 of 67 ms per frame. The sound was good
(the user's judgement).
