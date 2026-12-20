# C&C (Tiberian Dawn) for the AGA Amiga – plan

Goal: Amiga 1200, Blizzard 1260 (68060/50 MHz), 32 MB fast RAM, AGA, Lores 320×256 (PAL) or 320×200 (NTSC) in 256 colors.
Only the game itself: campaign and skirmish, with the DOS discs' VQA videos if they are there. No multiplayer, no map editor.

## Decisions

- **Track (decided 2026-12-10): the DOS version in 320×200.** Vanilla Conquer's DOS mode with
  the data of C&C DOS ENG v1.22 (`data-dos/`, see `amiga/ORIGINAL-FILES.md`). The reason: on the
  A1200, Map.Render took 60–130 ms per tick in hires and the game ran at 6–11 ticks/s; 320×200
  draws about a quarter of the area. Since 2026-12-20 the hires track (640×512, B2) is on the
  branch `hires` as a possible later path (see "The hires track" below).
- **Code base:** Vanilla Conquer (the TD part), GPLv3. The program on the Amiga is called `CONQUER`
  (like the original's `CONQUER.EXE`, named 2026-12-11); the build is still called `vanillatd`.
  The game data is not included – users fetch the freeware version's MIX files themselves.
- **Toolchain:** bebbo amiga-gcc (`-m68060 -O2`, libnix), vasm for C2P and hot routines.
  Built on the Mac through Docker. Performance is only measured on real hardware.
- **Tools:** written in TypeScript/Node.
- **Sidebar:** 6 visible icon rows instead of 4; in PAL 320×256 it extends down over the extra
  rows.
- **The hires track (this branch):** the decisions below on 640×512, B2, fonts and the sidebar
  apply to the hires track, which is kept as a possible later path.
  - **Coordinates:** the game believes the screen is 640×512. The mouse's Y is multiplied by 2.
    The game logic does not change.
  - **Halving (B2, chosen 2026-12-09):** everything is drawn directly in 640×256 with
    pre-blended graphics. The drawing layer (sprites, rectangles, lines, text, blit) divides Y
    by 2 and chooses the version by Y parity. The C2P becomes a normal one, without a table.
    - The TS tool blends row pairs through a 64 KB table per theater (color A + color B →
      nearest palette color) and makes two versions (even/odd row) of everything that moves
      freely: vehicles, infantry, aircraft, projectiles, explosions.
    - One version is enough for everything that sits in the grid: terrain, tiberium, walls,
      buildings. Needs even Y scrolling (see below).
    - **Edge rule "keep":** row pairs with a transparent row keep the unit's pixel. "Drop" makes
      the infantry too thin.
    - **Table rules:** the water (32–38) and color 255 cycle and are never a result; a pair that
      contains one of them keeps it. Player colors (176–191) are only blended with each other,
      so that they can be swapped per player.
    - Shadows (index 4) and the stealth tank change the already drawn background and work as
      usual in 640×256.
    - Tested in `tools/src/blendtest.ts`: 1,389 of 163,840 pixels differ from table-in-C2P
      (variant A), only in the units' outlines.
    - Variant A (table in the C2P) remains in the Mac prototype as a quality reference.
  - **Even Y scrolling:** the map's pixel Y is rounded to an even number, so the row pairs never
    change. The finished bitplane picture can then be moved with the blitter (horizontally and
    vertically) or the copper (vertically) instead of going through the C2P again.
  - **Sidebar:** C&C95's own layout with the original constants, 6 visible icon rows instead of
    4. Precomputed in one version since it does not scroll. The sidebar button is kept so that
    the battlefield can take the whole width.
  - **Fonts:** pre-blended versions like all other graphics. Text usually ends up at fixed
    positions, so one version is probably enough. Redrawn fonts are a possible improvement.
- **Mouse pointer:** AGA hardware sprite.
- **Sound (revised 2026-12-10):** everything is mixed in software into one mono stream at 22 kHz
  and played as 14 bits on Paula (all four channels: high/low byte on both sides). No conversion
  in advance and no resampling: music, speech and effects in the DOS data are 22,050 Hz mono IMA
  ADPCM (`.AUD`, comp. 99), except ten 8-bit WS-SND1 effects (22,050 Hz) and four effects at
  22,222 Hz (0.8 %, played as they are or resampled when loaded). The game never changes pitch;
  panning is only used for sounds off screen (and is ignored by Vanilla Conquer's mixer). Paula:
  period 161 (PAL, 22,030 Hz) or 162 (NTSC, 22,096 Hz).
  The music (`SCORES.MIX`, 23 tracks, 58 min, 39 MB, not yet taken out of the ISO) is streamed
  as in the PC version: 16 buffers of 8 KB of packed data, ~12 s.
  **Decoder: adpcm-68k** (https://github.com/Kalmalyzer/adpcm-68k, MIT, Mikael Kalms),
  `Decode68k/ADPCMDecoder68000.s` with state between calls (`_16Bit_Init`/`_16Bit_Decode`).
  Differences from Westwood's format: adpcm-68k takes the high nibble first, Westwood the low one
  first (`soscodec.cpp`) — swap the order in the decoder; the Westwood files have blocks with an
  8-byte header (packed/unpacked size, `0x0000DEAF`) and the state carries over the blocks. The
  source is in Devpac syntax: vasmm68k_mot is in the toolchain. The MIT notice must come along.
- **Endian:** headers and offset tables are rewritten to big-endian by the TS tool; LCW data is
  left untouched. Save files get their own format.

## Performance budget (estimate)

- Full-screen C2P: ~20–30 ms (the chip RAM bus). Hence only changed areas.
- With B2 no table is needed in the C2P, and drawing is done in half the number of pixels.
- Measured in the Mac prototype (GDI mission 1, per rendered frame, mostly black map): while
  scrolling 25–30 % of the screen changes, but with even Y scrolling and a moved bitplane
  picture only 2–3 % is left. With odd scrolling allowed it is ~15 %.
  Needs measuring again per game tick, on a revealed map and in battle.
- Goal: 15–20 fps in heavy missions; the game logic runs at 15 ticks/s.

## Phases

1. **Study / Mac prototype:** Vanilla Conquer in 640×512 with row halving and a palette LUT
   (the hires track, branch `hires`).
2. **Go/no-go on hardware:** toolchain, "hello AGA", C2P with LUT (full and partial), timing of
   a logic tick.
3. **Asset pipeline and endian:** TS converters and loaders.
4. **First start on the Amiga:** map, units, scrolling, without sound.
5. **Playable:** input, sidebar, menus without VQA, campaign and skirmish.
6. **Sound.**
7. **Optimization:** profiling, hot loops in assembler.
8. **Polish and release:** installer, documentation, possibly redrawn fonts.

## Open

- **Scrolling with the blitter** (2026-12-11, pays off on the A1200; double-buffered since 2026-12-14, no flicker):
  the map picture is moved in the bitplanes with one blit (all 8 planes as one tall picture) and
  in the C2P copy with `memmove`. A chain with one blit per plane through `QBlit` sometimes gave
  wrong planes in FS-UAE and was replaced. In FS-UAE it was a loss (`c2p` 15.4 against 2.6 ms;
  UAE's 68060 C2P is unrealistically fast).
  A1200, GDI 1, `AMIGA_UNSHROUD`, `AMIGA_AUTOSCROLL=40`, 5-second windows (2026-12-12):

  | | changed area | `c2p` per frame | frames/s | ticks/s | `render` per tick |
  |---|---|---|---|---|---|
  | without blitter (run22) | 49–97 % | 24–28 ms | 12–30 | 12.5–14.7 | 20–31 ms |
  | with blitter (run23) | 2–9 % (23 % in one window) | 7–13 ms | 30–43 | 14.9 in most | 17–38 ms |
  | with blitter to a hidden buffer (run24, 2026-12-14) | 2.5–5.2 % | 7–10 ms | 28–39 | 14.1–15.1 | 23–34 ms |

  The processor waited 0.43 ms per move on average (258 ms for 600 moves): the blit nearly always
  finishes during the rest of `Map.Render`. `render` got a few ms longer with the blitter (cause
  not investigated; the Blizzard's fast RAM does not share a bus with the blitter).
  But it moves the bitplanes being shown, and on the A1200 this shows as odd flicker (the picture
  half moved under the beam, edges and pointer fixed only in the C2P).
  **Swap buffers only when blitting (built 2026-12-13, works on the A1200 2026-12-14):**
  - The blitter copies the shown bitmap, shifted, to the hidden one. The C2P draws the rest there
    and swaps with `ChangeScreenBuffer`, and then drawing stays there.
  - Before the blitter writes, the processor waits for `dbi_SafeMessage`.
  - The sidebar's groups are written to both bitmaps. Partly covered groups only get the words
    outside the map in the shown bitmap.
  - The blit skips the edge groups that the C2P converts anyway.
  - The C2P's comparison runs while the blitter works.
  - The side selection uses the same two bitmaps.

  In FS-UAE: 123 dumped pictures, 0 differences from the bitplanes, 1800 moves and none dropped.
  **A1200 (run24, 2026-12-14):** 800 moves and none dropped; the game exited without errors.
  - Waiting for the blitter: 34.5 ms in total, so 0.04 ms per move. That is a tenth of run23,
    thanks to the narrower blit and the comparison running meanwhile.
  - Waiting for the swap: 427 ms in total, on average 0.5 ms per move. The wait is uneven: between
    100 and 200 moves it was 122 ms. It happens when the next move starts before the VBlank after
    the last swap has passed. Could be removed by letting the VBlank interrupt start the blit
    (see MAINLOOP.md).
  - The flicker is gone (confirmed by the user on the A1200).
  - Cost: the scrolled picture is shown up to 20 ms later, and it takes another 80 KB of chip
    memory.
- **The difficulty dialog's buttons** (fixed 2026-12-11): OK and Cancel had a fixed width of 30
  pixels, and "CANCEL" did not fit in the button font at 320×200 (Vanilla Conquer's
  `Fetch_Difficulty` in `special.cpp`). Now both buttons are widened to the wider text; OK keeps
  its right edge. Tried in UAE.
- **The mouse pointer as a hardware sprite** (paused 2026-12-10, to be taken up again). The
  pointer is drawn in software today when the game shows a picture, so it moves at the game's
  pace. The pointers in `MOUSE.SHP` are up to 25×24 pixels and have 3–32 colors per shape (144
  of 175 have at most 15). Borrowing the game's own color registers through the sprite banks gave
  too large color errors. Plan: rearrange the palette when the graphics are loaded so that a
  block of 16 registers becomes free, and use two attached sprites with 15 colors per shape,
  taken from the game's current palette. Fixed color indexes in the code must follow, and the
  menus will probably need the software pointer as a fallback. `AMIGA_CURSOR_LOG=1` logs the size
  and colors of all shapes.

  **Measured 2026-12-14** (DOS data; tool `npm run palette-banks` → `tools/out/palette-banks.html`):
  - **The fixed part of the palette:** 159 colors are the same in all three theaters: 0–47,
    112–170, 173–223 and 255.
  - **The pointers' colors:** 84 color numbers together, 82 of them in the fixed part. All except
    171–172 are fixed.
    - The scroll arrows (frames 1–8) have 23 colors and are almost only grey.
    - With the normal arrow and select it is 25 colors. The pointers share many colors, so they
      cannot be spread over 16-blocks of their own without copies.
  - **Bank 12 (192–207):** a pure grey scale (192–199: 54…6) and a blue-grey scale (200–207),
    entirely fixed and unlocked. No bank has black, white and grey at the same time, except bank
    0, which is the game's code colors.
  - **Layers of sprites without reordering:** AGA has one bank for even and one for odd sprites.
    - An attached pair gives 15 colors (slots 1–15) from one bank.
    - A single sprite gives 3 colors at fixed slots: pair p gets 4p+1…4p+3.
    - With the existing palette only enter, the radar pointer, ion cannon, nuke and air strike
      become exact. The color pointers (sell, repair, blocked arrows and others) get 9–44 of 63
      wrong.
  - **The greyscale pointers** (normal arrow, scroll arrows, select and the radar pointer; repair
    nearly) do with fewer levels. This was tested with drawn comparisons:
    - **5 levels, 3 sprites:** black 12, 13 (21), 195 (33), 193 (47) and white 15. Attached pair
      in bank 0 on sprites 2–7, and a single sprite 0/1 in bank 12.
    - **A, 5 sprites (chosen proposal):** attached pair in bank 0 (black, 21, 42, white) plus
      single ones in bank 12 (47, 40, 33, 20, 13, 6 and blue-grey). Light grey between 47 and 63
      is missing.
    - **B, 3 sprites:** attached pair in bank 12 plus a single one in bank 0. Light grey 55 is
      there, but black becomes 5–6.
    - **Black and light grey at the same time** needs a single move: a light grey (192 or 200)
      swaps places with a reachable slot (199 or 207).
  - **Plan:** the greyscale pointers become sprites (A, or B with one move), and the color
    pointers stay in software.
  - **To check on the hardware:** which bank an attached pair takes its colors from (even or
    odd), and 32-pixel-wide sprites (FMODE).

- **The DOS track in UAE** (2026-12-10). Test version in 320×200 on NTSC Lores (`$00011000`),
  1:1 without B2: `amiga-package.ts` and `uae-game.ts`
  (the Win95 data with `--hires` remains on the branch `hires`). Menu, side selection and the
  first GDI mission show correctly. The map was black at first: UAE does not capture the mouse,
  so the pointer was at (0,0) and the game edge-scrolled into the shroud. The pointer is now
  centred when the screen opens. Drawing error when scrolling down: the Amiga surface's `Blt`
  copied the rows from the top even when source and destination overlap in the same page (hires
  went through the B2 path, which already copies backwards). Fixed; the C2P checked against the
  bitplanes and without errors.
  First A1200 test (2026-12-10): plays well. Fixed afterwards: the name on the high-score list
  gave random characters (`To_ASCII` looked up SDL 1.2 symbols in SDL2's scan code table), and
  the text on the score screen was grey with a light green outline. DOS mode now uses the DOS
  data's `SCOREFNT.FNT` (as the original) with the colors moved 2,4,6,8,14 → 1–5, so that the
  Win95 palettes on the score, side selection and map selection screens color the letters. The
  screen opened in PAL despite NTSC support: probably NTSC is missing in `DEVS:Monitors`; the log
  now says why.
  The A1200 log (`build-m68k/a1200-logs/run6-dos`): the screen opened in NTSC Lores
  (`$00011000`), FMODE $0003. In the mission 11.5–12.5 ticks/s, Map.Render 3–8 ms and C2P 5–6 ms
  per frame (hires: 6–11 ticks/s, Map.Render 60–130 ms).
  FMODE is $0003 (4x) both in hires on the A1200 and in lores in UAE. The process now runs at
  priority 19 (`AMIGA_PRI`).
  Left: try on the A1200, measure Map.Render in 320×200. The Nod disc's GENERAL.MIX (Nod's
  missions 2–13) is packaged as `disk2/general.mix` and read by the game (2026-12-16); Nod mission
  2 starts in UAE. Left: play further into the Nod campaign.
- **Real build in UAE** (2026-12-10, see `amiga/README.md`). The game is built with
  m68k-amigaos-gcc 16.2 (AmigaDev 16.2-rc27) and an AGA driver of its own instead of SDL, and
  reaches the side selection screen in FS-UAE. Mouse and keyboard are not tried yet.
  - Exceptions (`throw`/`catch`) hang on AmigaOS with this compiler, also
    `new (std::nothrow)`, which catches `bad_alloc` internally. The mixfile cache uses `malloc`.
  - The game caches all `sc*.mix`, also the music in `scores.mix` (86 MB in this release). It
    does not fit in 32 MB and is read from disk instead.
- **Waiting on signals, 15.0 ticks/s** (2026-12-11): the 60 Hz timer is counted exactly on the
  Amiga (Vanilla Conquer's 16 ms gives 62.5 Hz and 15.6 ticks/s). `Sync_Delay` sleeps in `Wait()`
  on a VERTB signal (input, Map.Render, Show) and a timer.device request for the next tick;
  forced frames (menus) are shown at the vertical blank. UAE: 15.0 ticks/s, 50 frames/s,
  64 wake-ups/s. Logic in an interrupt or a task of its own was ruled out (shared game state, one
  core). No timed waits left in the frame pacing: `Frame_Limiter` waits for or checks VBlank, and
  the limit from `FrameLimit` is removed (the value is not used on the Amiga).
  Left: measure on the A1200.
  run18-dos (A1200): menus 49 frames/s, the game 13–14.7 ticks/s with the processor full; ~12 ms
  per VBlank in the wait loop and ~7 ms per `Show`. Now the loop's parts are measured (`cback`,
  `cycle`, `linput`, `lrendr`), and `Show` is skipped (`skip`) when the surface has not been
  written (lock, Blt, FillRect) and pointer and meter are unchanged. UAE: the menu skips
  everything when nothing moves, the game 175 of 250 (one conversion per tick).
  run19-dos (A1200): `lrendr` (Map.Render at every VBlank) took 8–18 ms, 19–37 % of the time, and
  locked the surface so that almost nothing was skipped. Now the wait loop only redraws the map
  after input, mouse movement, a held mouse button or when the view has scrolled; ticks draw as
  before. UAE: no redraws in the loop with the mouse still.
- **Game pace 15.6 ticks/s** (2026-12-11, replaced by the item above): the A1200 logs showed
  12.5 ticks/s with the processor 80–90 % idle. libnix's `usleep` (Delay) and `std::chrono` have
  20 ms steps, so ticks of 64 ms became 80 ms. Now clocks and waiting go through timer.device, the
  frame limit is 50/60 (not 120), and the waiting in `Frame_Limiter` is split into pieces of at
  most 4 ms. UAE: 15.5–15.7 ticks/s and 50 frames/s. Left: measure on the A1200; 50 displays/s
  at ~6 ms of C2P may mean that `Show` should be skipped when nothing has changed.
  run16-dos (A1200): the menus showed 105 frames/s and the game only one frame per tick (13–14
  ticks/s), since the cut-short wait after forced frames pushed `frame_start` forward. Now forced
  frames sleep all the way and only the game's loop sleeps in pieces. UAE: menu 50, game
  15.5 ticks/s and 50 frames/s. One pass of the game's wait loop (Call_Back, input, Map.Render)
  took ~12 ms on the A1200, which also makes ticks be found late.
- **Frame time meter** (2026-12-11): `AMIGA_FPS=1` or Help shows `NOW` and `PEAK` (sliding window,
  `AMIGA_FPS_WINDOW` ms) at the bottom left. In UAE on the map about 79 ms, so the game's
  12.5 ticks/s. Help (End in FS-UAE) turns it on and off. Left: try on the A1200.
- **Display window of 200 rows** (2026-12-10): in PAL the bitplane DMA also read the 56 black
  rows around menus and full-screen pictures. Now the viewport is shrunk to 200 rows (DIWSTRT
  $4881, DIWSTOP $10C1) and grows to 256 in the game ($2C81/$2CC1). Tried in UAE: menu, side
  selection and map are in the same place as before. Left: is it noticeable on the A1200?
  On the A1200 (run12-dos), mission 2 started with DIWSTRT $4881 but DIWSTOP $2CC1: the top 28
  rows were missing. Now the map screen always rebuilds its window through Intuition
  (MakeScreen + RethinkDisplay), and the window is read back from the copper list; the log writes
  the number of builds. In UAE: mission 1 → score → map selection → mission 2 gives $2C81/$2CC1.
  Left: try on the A1200.
  run14-dos: all swaps were built right at once (1 builds), but at the map selection for mission
  2 one frame showed the window taller with the start unchanged. The list was swapped in the
  middle of a frame. Now it is merged and loaded right after WaitTOF, before the window's start.
  run20-dos: on the main menu and the side selection the window started right but went too far,
  although the copper list was built right ($4881/$10C1). Probably Intuition rebuilt the display
  later. Now the window is checked at every frame (the viewport's height and position,
  DIWSTRT/DIWSTOP in the shown list) and rebuilt if it has changed; the log writes "changed
  outside the game". UAE: a forced RemakeDisplay in the middle of the menu was detected and
  fixed. The log also shows the list's DIWSTRT, DIWSTOP, DIWHIGH and BPLCON0. Left: see if the
  line shows up on the A1200.
  Removed (2026-12-11): the window is no longer shrunk. Changing Intuition's viewport directly
  and building the copper list ourselves, without Intuition knowing and without LockIBase, was
  the wrong way, and the gain was never measured. A right way would be a copper list of our own
  (UCopList) that turns off the bitplanes on the black rows, if it turns out to be needed.
- **Side selection, the noise** (2026-12-10, see `amiga/README.md` "Screen and input"):
  sluggish on the A1200, since `CHOOSE.WSA` was read from disk (4 seeks and ~52 KB per frame).
  Now the file is read once, and the frames are turned into planar in advance and copied
  directly to the bitplanes. 18.7 frames/s in UAE, where the ceiling is 20. Left: measure on the
  A1200.
  On the A1200 the pointer flickered, since the frame wrote over it in the bitplanes. Now
  `Put_Planar` leaves the pointer's box untouched, and the next `Show` redoes it from chunky with
  the pointer. In UAE the pointer shows in every screen picture and the noise under it moves.
  Left: try on the A1200.
  Rebuilt (2026-12-11): pure planar rendering. The noise pictures are copied into a second
  bitplane buffer that is swapped in with ChangeScreenBuffer every third VBlank (16.7 frames/s in
  PAL); the text is converted per changed 32-pixel column with c2p_rect to both buffers; the
  pointer is sprites 2-5 (two attached pairs, 15 colors) in a color bank that the noise has left,
  moved by the VBlank server at 50 Hz. The A1200 had 11-13 frames/s (run18-20). UAE:
  16.5-16.6 frames/s, the pointer shows and follows the mouse, both sides can be chosen and the
  game goes on as usual. Left: try on the A1200.
- **Kalms c2p_rect** (2026-12-10): the default for C2P, the C version remains (`AMIGA_C2P=c`).
  The routine reads its arguments from the stack (no inline asm wrapper). adpcm-68k is redone
  the same way (ADPCMDecoder68000.h), still bit-exact (2,500 blocks in UAE). Bit-exact in UAE:
  the benchmark, 147 frames while scrolling and the main menu. Left: `AMIGA_C2P_BENCH=1` and game
  pace/frames per second with `AMIGA_C2P=c` against the default on the A1200.
- **Save/load** (2026-12-10): saving worked, but the load dialog was empty. `Find_First`
  (file_posix.cpp) only split the path at `/`, so `PROGDIR:SAVEGAME.*` was compared whole against
  the names in the current directory. Now it also splits at `:` (the pattern goes through libnix's
  `fnmatch`, not AmigaDOS, so `*` applies and not `#?`). `Load_Game` turns on the full PAL height.
  Tried in UAE: a saved game shows and loads from the menu.
- **PAL 320×256** (2026-12-10, see `amiga/README.md` "Display mode"): the user's screen shows NTSC
  rows as tall as PAL, so NTSC only gave a black band at the bottom. PAL is now the default: the
  map gets all 256 rows (the sidebar grows by itself to six cells per column), menus and
  full-screen pictures are shown 320×200 centred. NTSC 320×200 is chosen with `vanillatd NTSC`
  or the tool type `DISPLAY=NTSC`; starting from Workbench now works (tried in UAE through
  WBStartup). Left: measure the cost of the 28 % more pixels on the A1200, move the dialogs inside
  the game to the middle of 256 rows. A split main menu (space between the menu and the logo,
  14/28/14 rows) was tried and removed: it did not look good.
  **The load dialog in the main menu** (fixed 2026-12-14): it was centred on 256 rows but only 200
  are shown in the menus, so it was 28 rows too low and the bottom edge with the buttons was
  clipped. The dialogs are now centred on the shown height (`DIALOG_SCREEN_H()`). Tried in UAE.
- **Mission start** (2026-12-14): on the A1200 `Read_Scenario` took 6.1 s (run24).
  `Amiga_Build_Blend_Table` computed 8.4 million color distances for the hires track's row
  blending (B2) at every theater load, also in DOS mode, where it is never used. It is now only
  built when the screen is 640 wide (and since 2026-12-20 only on the branch `hires`). Estimated
  2–3 s shorter start, not measured. `debug.log` gets lines "Scenario load: …" with a time stamp
  after each step (theater files, color tables, map, objects).
  **A1200 (run25):** the first mission 2.2 s in `Read_Scenario` (was 6.1 s). Breakdown:
  teams/houses/triggers 0.34 s, theater files 0.58 s, color tables 0.19 s, the map's binary file
  0.73 s, objects 0.06 s, the rest 0.3 s. A later mission took 3.9 s, of which 2.25 s before
  "teams, houses and triggers read" (reading the scenario's INI and teams/houses/triggers); the
  cause is unknown, maybe disk reads while music is streamed. Worth measuring more closely.
- **The mission briefing instead of the video** (2026-12-14): a new mission opens with the game's
  briefing dialog (`Restate_Mission`, the same as in the options menu) on top of the map once it
  has been shown (`Amiga_Briefing_Pending`, `Main_Loop`). Not after restarting the mission or a
  loaded game. `AMIGA_START` skips it unless `AMIGA_BRIEFING=1`. Tried in UAE: the dialog shows,
  OK closes it and the game goes on. Works on the A1200 (run25, confirmed by the user).
- **Sound, first version** (2026-12-10, see `amiga/README.md`): software mixing, 14 bits on
  Paula, adpcm-68k. Music, effects, speech and unit responses play in UAE; in a mission up to
  five sounds at once and at most 0.07 % clipped samples. The DOS package now has the sound
  archives (56.8 MB with the music). First A1200 test: a long pause at "Reading game data" and an
  "out of memory" dialog. Cause: init.cpp reads in the expansion archives with the pattern
  `sc*.mix`, and on the Amiga's case-insensitive file system it also hits `scores.mix` (39 MB),
  which was then read in whole. The music is now skipped there (it is streamed anyway). Left:
  listen on the A1200, measure the time for decoding and mixing, a calibration table for 14 bits
  (like CyberSound), the sound while loading (the game loop feeds the sound, so it goes quiet
  when the loop stands still).
- **Video sequences** (VQA, 2026-12-15, replaces the postponement of 2026-12-10): played on the
  DOS track if `disk1/MOVIES.MIX` (the GDI disc) or `disk2/MOVIES.MIX` (the Nod disc) is there,
  otherwise skipped as before. Both archives are registered, so no disc swapping. Westwood's queue
  of 6 frames is kept (the user's choice); the sound goes to a mixer track of its own with a long
  queue, and the video's clock follows the mixed samples. The logo video at every start and the
  intro at the first start are played (the user: don't skip any videos if the files are there).
  The queue (6 frames) holds decoded frames: decoding is done when the frame is read in.
  The frames go through Kalms' full-screen C2P (`c2p1x1_8_c5_040`) straight to a hidden bitmap
  that is swapped in at the vertical blank (the user's suggestion, 2026-12-15).
  Details in `amiga/README.md` ("Videos"). Tried in FS-UAE (all frames, right timing).
  **A1200** (2026-12-16): full pace (14.8 frames/s), no skipped frames, decoding ~7 ms and C2P
  12–16 ms per frame of 67 ms; the sound was good.
  **Left:** play a video to the end on the A1200 (all so far stopped with Esc), and log the
  video's name also for the side selection's briefing (`intro.cpp`).
- **Multiplayer** was postponed 2026-12-10 but is not to be forgotten.
  **Decision 2026-12-19:** play against DOS C&C 1.22 is put on the branch `nullmodem-dos` to
  return to. The working branch runs Vanilla Conquer's normal game code and null modem works only
  Amiga against Amiga. The cable, frames and dialogs remain. Sync is tested automatically with two
  Mac builds over TCP (`tools/nullmodem-test.sh`, see `amiga/NULLMODEM.md` section 5). Left:
  Amiga against Amiga in FS-UAE and on real hardware.
  **Null modem, first version (2026-12-16):** instead of porting EA's Win32 code (the steps below)
  the game's own IPX network game (`netdlg.cpp`, `IPXManagerClass`) runs over the serial port.
  `SerialInterfaceClass` (`common/amiga_serial.cpp`) replaces the UDP socket: frames with SLIP
  escapes and CRC-16, asynchronous writes from a ring buffer and reads only of what
  `serial.device` already has (`SDCMD_QUERY`). There is only one other side, so a broadcast and a
  packet to an address are sent the same way, and everything that comes in gets a fixed address
  for the other side. The build now has `NETWORKING=ON` (without `wspudp.cpp`, without
  bsdsocket). The "Network" button is called "Null Modem" on the Amiga. Settings as arguments or
  tool types: `BAUD=` (default 38400), `SERIALDEVICE=`, `SERIALUNIT=`, `RTSCTS`. If the port does
  not open, a box shows the reason.
  - Tried in FS-UAE: the menu shows Null Modem, the port opens, the Join dialog shows and the
    machine sends on the cable (560 bytes in ~20 s). **Not tried:** two machines finding each
    other and playing. My desktop tools cannot drive two FS-UAE windows at once (same app id), so
    that test is done by hand: `cd tools && npx tsx src/uae-nullmodem.ts --dump` starts two
    machines (A port 6001, B port 6002) and a bridge that connects their serial ports and prints
    every frame with a CRC check.
  - To look into: the bandwidth at 38400 baud with the IPX protocol's acknowledgements, and the
    resend times (`Set_Timing`), which are set for a LAN.

  **Goal (2026-12-16): play against a PC with the original DOS 1.22 over a cable.** Then
  Westwood's own protocol must be used, not the IPX-over-serial above. What must match:
  1. *The frames on the cable:* EA's `NULLMGR.CPP` (disabled with `#if (0)`, built for Win32 in
     C&C95) has them: a header with a start code, a length (short) and a check code, the payload,
     a 32-bit checksum (rotate left 1 and add) and a `'\r'`. On top of that `NullModemConnClass`
     (acknowledgements, resending) and `SerialPacketType` for the game settings. The Greenleaf
     library that the DOS version used only did byte I/O and is replaced by `serial.device`.
  2. *Byte order and layout:* the PC is little-endian, the Amiga big-endian. Every field in the
     frame header, `CommHeaderType`, `SerialPacketType` and `EventClass` must be written and read
     in the DOS version's layout (Watcom, packing, bit fields). The remaster code has changed some
     types, so the layout is confirmed by recording what the DOS game actually sends.
  3. *The same simulation:* the games run in step and compare checksums; every difference in the
     game logic between Vanilla Conquer (the Win95/Gold code) and DOS 1.22 gives "out of sync".
     The biggest risk.
  4. *The version number* in `SerialPacketType.Version` must be accepted by the DOS game.
  Test: DOSBox (`serial1=nullmodem`) with the DOS game installed, connected to FS-UAE through the
  bridge in `uae-nullmodem.ts`, which also records the traffic.

  **Westwood's protocol, read in EA's source code (2026-12-16).** The files are in
  `ref/ea-td-nullmodem/` (ignored by git, with `LICENSE.md`): TD's `NULLMGR`, `NULLCONN`,
  `NULLDLG`, `COMBUF`, `COMQUEUE`, `CONNECT`, `EVENT`, `QUEUE` and more, and `ra/NOSEQCON.*` (the
  acknowledgement layer, which is missing in the TD folder but which `NULLCONN.H` builds on). The
  file headers are dated October 1995, so it is the DOS era's code.
  - *Frame:* `SerialHeaderType` = start code `0xDABD`, length (u16), check code `0xDEAF`; then
    the payload; then the checksum (int32: for each byte the sum is rotated 1 bit left and the
    byte is added); last a `'\r'` that the receiver does not count. On the PC cable everything is
    little-endian: `BD DA`, length, `AF DE`, data, sum, `0D`. The receiver looks for the start
    code, checks the check code, the length (≤ MaxLen) and the sum, and drops two bytes on an
    error. One frame is parsed per call of `Service`.
  - *Connection layer* (`NonSequencedConnClass`): each packet starts with `CommHeaderType`
    (`MagicNumber` u16 = 0x1234 for null modem, `Code` u8: DATA_ACK, DATA_NOACK, ACK, `PacketID`
    u32). DATA_ACK is numbered and acknowledged with an ACK packet with the same ID and resent
    until the acknowledgement comes; DATA_NOACK has its own numbering. The packing (7 or 8 bytes)
    must be confirmed by a recording.
  - *Game settings:* `SerialPacketType` (SERIAL_CONNECT, GAME_OPTIONS, GO, SIGN_OFF, MESSAGE,
    TIMING, SCORE_SCREEN …) is sent in `NULLDLG.CPP`. During the game `EventClass` is sent (type
    u8, bit field Frame:27/ID:4/IsExecuted:1, MPlayerID, union with the data). The remaster has
    added fields (e.g. `Visible` in the animation event), so the DOS layout cannot be read from
    the source; it is worked out from recordings.
  - *Next steps:*
    1. ~~Install DOS 1.22 in DOSBox~~ (2026-12-16): `dos-pc/a` and `dos-pc/b`, started with
       `tools/src/dos-nullmodem.ts`. The game starts in DOSBox 0.74. The cable and the decoder
       (`tools/src/cable.ts`) are not tried against real DOS traffic yet.
    2. ~~Record two DOS machines~~ (2026-12-16): the recording is in `dos-pc/capture.log` and the
       layout (frame, 7-byte connection header, 75-byte settings packet, 13-byte events with
       16-bit `TARGET`) is in `amiga/NULLMODEM.md`. DOSBox must run without `transparent:1`,
       otherwise the games never make contact.
    3. Write the Amiga's `NullModemClass` on `serial.device` with explicit serialization to the
       DOS layout (byte order, packing, bit fields), and the null-modem dialogs from
       `NULLDLG.CPP`.
    4. Play the Amiga against DOSBox and see if the simulation stays in step (the checksums in
       FRAMEINFO).

  Original plan (2026-12-11), replaced by the above:
  Status: `nulldlg.cpp` (the dialogs) is compiled in; the branch for `GAME_NULL_MODEM` in
  `queue.cpp` and `NullModem`/the serial settings in `globals.cpp` are disabled (`#if (0)`,
  `PG_TO_FIX`). The transfer itself (`NullModemClass` in `nullmgr.cpp`, `NullModemConnClass` in
  `nullconn.cpp`: packet frames, CRC, acknowledgements, resending) is removed from Vanilla
  Conquer. EA's CnC_Remastered_Collection (GPL v3 with EA's additions) has `NULLMGR.CPP` (~90 KB),
  `NULLCONN`, `COMBUF`, `COMQUEUE`, `CONNECT`, `DIAL8`, but disabled and built on Win32
  (`HANDLE`, `WinModemClass`); the DOS version's Greenleaf library was never released. Steps:
  1. Fetch `NULLMGR`/`NULLCONN` and what they need from EA's repository, with the license (a
     download: ask first).
  2. Replace the Win32 calls with `serial.device`: open the port, set the speed, read and write
     asynchronously so that the game is never blocked.
  3. Hook up the branch in `queue.cpp` and let the dialogs in `nulldlg.cpp` start a null-modem
     game. Modem and dialing are skipped, only a cable.
  4. Try with two FS-UAE instances whose serial ports are connected over local TCP, then with a
     real cable between the A1200 and another Amiga.
- **First run on a real A1200** (Blizzard 1260, 2026-12-10): the game starts and goes to the side
  selection screen and back out without errors, but is very slow. Timing is now in `debug.log`
  (see `amiga/README.md`). First measurement in FS-UAE (not real hardware), in mission 1:
  - Game ticks 11.7/s. `sync` (waiting for the next tick) takes 98 % of the time, logic and
    drawing only 1–2 ms per tick.
  - While waiting 50–70 frames/s are shown, each with a full C2P (5.5 ms in UAE). On real
    hardware the writes to chip memory are probably much slower. More frames than ticks gives
    nothing.
  - libnix's clocks (`gettimeofday`, so `std::chrono`) only have 1/50 s resolution
    (`DateStamp`). The game's tick timer and frame limiting then become jerky.
  - **Measurement on a real A1200** (Blizzard 1260, 2026-12-10, GDI mission 1, logs in
    `build-m68k/a1200-logs/run2`):
    - Game ticks 6–8/s (the goal is about 15). A tick costs about 155 ms: `render`
      (Map.Render) 50–80 ms, `logic` 6–12 ms, `input` 1 ms, and in `sync` one frame to the
      screen at 56 ms.
    - **C2P takes 56 ms per frame**, so about 3 MB/s to chip memory for 160 KB. In the menus it
      is 17 frames/s with 97 % of the time in C2P.
    - Fetch mode: graphics.library chooses it itself (there is no API for the bitplanes' FMODE).
      The screen logs the value from the copper list: in FS-UAE `FMODE $0003` (4x), all 8 planes
      64-bit aligned and 80 bytes/row. To be confirmed in the log from the A1200.
    - Actions in order: C2P only for changed parts of the screen (compare with the previous
      picture in fast RAM), measure what costs in Map.Render, and an exact clock.
  - **Partial C2P** (2026-12-10): a copy of the last shown picture in fast RAM, and only 32-pixel
    groups (one longword per plane) that differ are converted and written. In FS-UAE 0.1–5 % of
    the screen changes per frame in mission 1, even with the sidebar open and scrolling. C2P went
    from 5.5 to 1.4 ms (mostly the comparison). On the A1200 (the menu, 0–0.3 % changed): 11 ms
    against 56 ms. The 11 ms are the comparison of 2 x 160 KB in fast RAM; letting the game say
    which rows have been redrawn would be the next step.
  - **Startup** (2026-12-10): a loading box with text and a bar is drawn with graphics.library in
    its own palette on a black screen (`Amiga_Loading`), and the game's pictures and palette are
    held back until it is removed. Time stamps in debug.log showed that
    `Read_Scenario_Descriptions` (the multiplayer maps' names, 100 file names) took 5.2 of 5.7 s
    in FS-UAE; it now runs only when a multiplayer dialog opens. The log is flushed at most once a
    second (each flush took ~50 ms) and is not written to the console when the file is open.
    Start to menu: 0.6 s in FS-UAE. Not measured on the A1200 yet.
- Measuring changes per game tick, on a revealed map and in battle.

## The hires track (640×512 in B2, branch `hires`)

Paused 2026-12-10 for the DOS track and moved from `main` to this branch, `hires`, on
2026-12-20. Here you find the B2 mode (`amiga_b2.cpp`, `amiga_blend.cpp` and the halved paths in the drawing
routines), the Hires screen 640×256 in `amiga_screen.c`, the Mac preview in
`video_sdl1.cpp`/`video_sdl2.cpp`, even Y scrolling, `--hires` in `amiga-package.ts` and
`uae-game.ts`, `amiga/screentest`, the tools `blend.ts`, `blendtest.ts`, `font.ts`, `fonttest.ts`
and `uae-screentest.ts`, `docs/drawing-layer.md` and `mockup.html`. The decisions on coordinates,
halving, edge rules and fonts are there too.

- **Came along to the DOS track:** own AGA screen (`amiga_screen.c`), merge C2P, partial C2P
  against a copy in fast RAM (A1200: 56 ms full screen, 11–12 ms in the game), FMODE 4x with
  64-bit aligned planes, the loading box, keyboard and mouse, the E-clock and timing
  (`amiga_stats`), getenv through GetVar, own stack through StackSwap, malloc instead of a
  throwing `new`, the debug switches (`AMIGA_START` and others) and 6 rows in the sidebar.
- **Startup:** `Read_Scenario_Descriptions` is postponed (5 s), the log is flushed at most once a
  second. Left: `sc-*.mix` is cached whole at start (5 s on the A1200) and `Read_Scenario` takes
  6 s without a loading box.
- **Why paused:** Map.Render dominated on the A1200 (60–130 ms per tick). A hires version needs
  faster map drawing, for example redrawing only changed cells.
- **Open in the hires track:**
  - **The fonts must be looked at** (decided 2026-12-09). In B2 the text gets bolder: the dot of
    the i runs into the stem and "a" looks like "e" in the 6-point font. On the Amiga the fonts
    must also be pre-blended in their color indexes (see `docs/drawing-layer.md`, section 6).
    Alternative: redrawn fonts in half height.
    Comparison (2026-12-09, `tools/src/fonttest.ts`, pictures in `tools/out/fonttest`):
    - Half-height fonts where each character keeps the rows that best cover the row pairs ("best
      rows") give a normal weight and are best on a plain background.
    - Text with a black outline over the map: choose rows on the ink only and redraw the outline
      around the halved character. All other halvings become hard to read there.
    - 3POINT (4 rows) cannot be halved: it must be drawn in full height.
    - Proposal: precomputed half-height fonts with the same character widths as a starting point,
      hand-polishing the most used characters.
  - **The mouse pointers have wrong proportions** (2026-12-10). `video_amiga.cpp` draws the game's
    pointers 1:1 in the 640×256 rows, but a PAL Hires pixel is twice as tall as it is wide, so the
    pointers become stretched vertically. They need halving: row-pair blending as in B2,
    precomputed half-height pointers (compare the fonts) or a hardware sprite.
  - **Test 640×200 NTSC** (wish 2026-12-09). The original game is 640×400, so NTSC Hires is an
    exact halving: menus and layout fit without empty space. Compare with PAL 640×256 (more
    visible rows, 50 Hz).
  - The menus are built for 400 rows and end up at the top of 512.
  - **The side selection** (2026-12-10): `Interpolate_2X_Scale` (320x200 to 640x400) wrote 400 full
    rows straight into the B2 page, so the picture became twice as tall and the emblems ended up
    below the click areas (a side could not be chosen on the A1200). On a halved page each source
    row now becomes one row: interpolated in x, and blended with the middle row (mode 2) through
    the blend table. Also applies to the map selection, the score screen and the ending, which
    use the same function (not tried). The click is not tried in FS-UAE (the pointer cannot be
    controlled there), but the emblems are now within the click areas.

## Earlier attempts (reference)

- Arcziii, Vanilla Conquer Amiga port (Vampire/PiStorm, RTG, SAGA sound).
- Duncan Bowring, SDL2 version (040 + RTG).
