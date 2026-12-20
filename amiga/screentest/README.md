# Screen test for the Amiga

A small AGA program that shows a B2 picture from the Mac prototype on a real
(emulated) Amiga screen and measures the C2P conversion.

The program:

1. turns on AGA (`SetChipRev`) and opens a screen in PAL Hires 640×256 with 8 bitplanes;
2. reads a picture that the Mac prototype dumped with `AMIGA_DUMP` (the top 256 rows
   in B2 mode, and the palette);
3. converts the picture to bitplanes with a C2P for 32 pixels at a time and loads the palette;
4. checks the bitplanes against the original picture pixel by pixel;
5. times the C2P to chip RAM (the screen) and to fast RAM;
6. writes the result to `screentest.log` and shows the picture for a few seconds.

## Building and running

```bash
# B2 picture from the Mac prototype (game graphics: stays local in build-amiga/)
cd build-amiga && AMIGA_B2=1 AMIGA_START=1 AMIGA_SIDEBAR=1 AMIGA_DUMP=$PWD/b2.raw AMIGA_DUMP_FRAME=900 ./vanillatd

# The program (ends up in build-amiga/uae/boot)
make -C amiga/screentest

# Run in FS-UAE: A1200, Blizzard 1260, 32 MB, Kickstart 3.1
cd tools && npx tsx src/uae-screentest.ts ../build-amiga/b2.raw
```

`uae-screentest.ts` builds a minimal boot disk (`build-amiga/uae/boot`) with a
Startup-Sequence that only runs the test, starts FS-UAE and prints the log.

## Results 2026-12-09 (FS-UAE 3.2 on an Apple processor)

```
CPU flags $000F, chip 1968 KB, fast 32665 KB free
mode $00029000 available: yes
chip revision bits $1F (AGA Alice: yes)
screen 640x256, bitmap 8 planes, 80 bytes/row, planar
verify against chunky: 0 wrong pixels
c2p 640x256 to chip RAM: 9.71 ms (avg of 20)
c2p 640x256 to fast RAM: 6.27 ms (avg of 20)
```

The picture shows correctly with the right palette. The times are the emulator's and do not
say exactly how fast a real 060/50 is. `CPU flags` does not show 060 because 68060.library
is not loaded on the minimal boot disk.

## The compiler (amiga-gcc) on macOS 26

Bebbo's amiga-gcc (`https://franke.ms/git/bebbo/amiga-gcc`) is built with Apple's clang,
not Homebrew's `gcc-12`, whose headers clash with the macOS 26 SDK. Two fixes are needed in
the source:

- `projects/gcc/zlib/zutil.h`: `#if defined(MACOS) || defined(TARGET_OS_MAC)` →
  `#if defined(MACOS) || (defined(TARGET_OS_MAC) && !defined(__APPLE__))`
- `projects/gcc/gcc/fibonacci_heap.h`: `heapb->min->compare (heapa->min)` →
  `heapb->m_min->compare (heapa->m_min)`

```bash
gmake all -j8 SHELL=/opt/homebrew/bin/bash PREFIX=$HOME/dev/tools/amiga
```

The C compiler, binutils and libnix are finished, but the build of libstdc++ crashes
(internal compiler error in `dwarf2cfi.c`), and libgcc lacks the floating point routines for
the 68060. That is why the test uses integers for the timing and dos.library's `VPrintf` for
text (libnix's `vsnprintf` hung). The C++ part needs to be solved before the game can be
built.
