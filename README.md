# C&C (Tiberian Dawn) for the AGA Amiga

A port of Command & Conquer: Tiberian Dawn to the Amiga 1200 with AGA. The port is based on
[Vanilla Conquer](https://github.com/Vanilla-Conquer/Vanilla-Conquer), and this repository is a fork of it. Vanilla Conquer's
own README is in [README-VanillaConquer.md](README-VanillaConquer.md).

The target machine is an A1200 with a Blizzard 1260 (68060/50 MHz) and 32 MB of fast RAM. The game
uses the data of the DOS version and is shown in 320×256 (PAL) or 320×200 (NTSC) with 256 colors.
The program on the Amiga is called `CONQUER`.

| PAL, 320×256: six rows of build icons | NTSC, 320×200: four rows, as on the PC |
|---|---|
| ![GDI mission 1 on PAL](web/install/screen-pal.png) | ![GDI mission 1 on NTSC](web/install/screen-ntsc.png) |

GDI's first mission in FS-UAE, with a small base added for the picture (the debug switch
`AMIGA_BASE`). Both pictures are scaled to 4:3, as on a monitor, so the pixels have different
shapes.

## Status

The campaign can be played on the A1200:

- 14–15 ticks/s and 30–40 frames/s in the game.
- Sound on Paula (14 bits): music, effects and speech.
- Saving and loading games.
- The mission briefing is shown when a mission starts.
- The VQA videos from the DOS discs, when their MOVIES.MIX files are next to the game.

The map scrolls with the blitter in two buffers, without flicker. The picture is drawn in chunky
and converted to bitplanes (Kalms C2P), and only the parts of the screen that have changed are
converted.

Not included:

- multiplayer, except null modem Amiga against Amiga (see [amiga/NULLMODEM.md](amiga/NULLMODEM.md)),
- the map editor.

The hires track (the Win95 data in 640×512, halved to 640×256) is on the branch `hires`.

## Game data

EA's game data is not included. The game needs the MIX files of C&C for DOS (v1.22). They go in
`data-dos/`, which git ignores. [amiga/ORIGINAL-FILES.md](amiga/ORIGINAL-FILES.md) lists every file with its size and
SHA-256, so you can check your copy.

## Quick start

Needs amiga-gcc 16.2 and the SDL 1.2 header files. The exact paths are in
[amiga/README.md](amiga/README.md).

```bash
cmake -S . -B build-m68k -DCMAKE_TOOLCHAIN_FILE=$PWD/amiga/cmake/m68k-amigaos.cmake -DSDL1=ON -DSDL2=OFF -DOPENAL=OFF -DNETWORKING=OFF -DAMIGA_PROTO=ON -DBUILD_VANILLARA=OFF -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build-m68k -j8
```

Run in FS-UAE (needs Kickstart 3.1 and a Workbench installation):

```bash
cd tools && npm install && npx tsx src/uae-game.ts
```

Package for a real Amiga. The result ends up in `build-m68k/package/CnC`:

```bash
cd tools && npx tsx src/amiga-package.ts
```

Players can make the same package from their own discs on the installer page (`web/install/`,
for GitHub Pages; see [amiga/README.md](amiga/README.md), "The installer page"):

```bash
cd tools && npx tsx src/pages.ts
```

## Documents

- [amiga/README.md](amiga/README.md): building, running in FS-UAE and on a real Amiga,
  PAL and NTSC, debug switches (`AMIGA_*`), screen, input and sound.
- [amiga/MAINLOOP.md](amiga/MAINLOOP.md): the game screen's main loop, interrupts and what
  happens during a tick, with a timeline.
- [amiga/NULLMODEM.md](amiga/NULLMODEM.md): the original game's null-modem protocol and
  how two games are tested against each other.
- [PLAN.md](PLAN.md): decisions, measurements from the A1200 and remaining work.
- [amiga/ORIGINAL-FILES.md](amiga/ORIGINAL-FILES.md): the original files that are used.

## Directories

| Directory | Contents |
|---|---|
| `common/`, `tiberiandawn/`, `redalert/`, `cmake/` … | Vanilla Conquer with the Amiga changes (`common/amiga_*`, `video_amiga.cpp`) |
| `amiga/` | CMake toolchain and the Amiga documentation |
| `tools/` | Vanilla Conquer's tools (`mixtool`, `miniposix`) and the port's TypeScript tools in `tools/src`: FS-UAE launcher, packaging, icons, MIX/SHP readers, palette analysis |

## License

Vanilla Conquer and the changes in this port are covered by GPLv3 with Electronic Arts'
additional terms; see [License.txt](License.txt).
The game data belongs to Electronic Arts and is not included.

Code by others with its own license:

- [adpcm-68k](common/adpcm68k/LICENSE.md) by Mikael Kalms: MIT.
- [kalms-c2p](common/kalmsc2p/LEGAL.txt) by Mikael Kalms: public domain.
