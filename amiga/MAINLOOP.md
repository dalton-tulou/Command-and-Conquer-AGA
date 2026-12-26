# The game screen's main loop on the Amiga

This is what happens while the game shows the map: game ticks, drawing, C2P, waiting and
interrupts. It applies to the DOS data in 320×256 PAL (the main track). The figures come from the
A1200 log `run23` (Blizzard 1260, blitter scrolling, `AMIGA_AUTOSCROLL`) and are approximate.

![Timeline of one game tick](mainloop-timeline.svg)

## What runs

The game has a single task, the main task, which does both the logic and the drawing. The rest
is interrupts and hardware that run alongside it.

| Who | How often | What it does | Where |
|---|---|---|---|
| Main task | as often as it can | `Main_Loop`, then `Sync_Delay` | `conquer.cpp` |
| Timer (timer.device, `UNIT_MICROHZ`) | once per tick | wakes the main task when the tick is over | `Amiga_Sync_Wait` |
| VBlank interrupt (own server on `INTB_VERTB`) | 50 Hz | signals the main task; moves the pointer sprites in the side selection | `vbl_server` |
| Audio interrupt (`INTB_AUD0`) | about every 46 ms | points Paula at the next buffer and mixes the next 1024 samples | `soundio_amiga.cpp` |
| Blitter | when a move is started | moves the map picture between the bitmaps with DMA | `Amiga_Screen_Scroll` |
| Intuition / input.device | on every event | puts keys and buttons as IDCMP messages in the window's port | the system |

The main task sleeps in `Wait()` between its work. Everything the game does therefore happens in
one place at a time, and the interrupts do not touch the game's data. The only things they share
are the sound tracks' queues (the sound) and the pointer position (the side selection's sprites).

## Game tick

The game's pace is `Options.GameSpeed` in the game's 60ths of a second. The default is 4, that is
15 ticks per second and 66.7 ms per tick. `FrameTimer` counts down. The pace comes from the game's
own timer, not from VBlank, so PAL and NTSC run at the same speed.

A tick is one pass of `Main_Loop` (`conquer.cpp`):

1. **`Map.Input`** (0.4 ms): reads keys and mouse. Keys and buttons come from the window's IDCMP
   port through `Amiga_Screen_Event` when the keyboard class is filled
   (`wwkeyboard_amiga.cpp`). The mouse position is read straight from the screen.
2. **`Map.Render`** (20–35 ms): draws the map, the units and the sidebar in the game's chunky page
   (fast RAM, one byte per pixel). Only what has changed is redrawn.
   - When the map has scrolled, the game first moves the picture in the chunky page and calls
     `Amiga_Note_Scroll`. The blitter then starts the same move in the bitplanes (see below)
     and carries on by itself while the rest of the map is drawn.
3. **`Logic.AI`** (4–5 ms): units move, fire and build, the AI thinks.
4. **`Queue_AI`**: carries out the commands the player and the AI have queued.
5. **`Call_Back`**: the music (`Theme.AI`) and speech (`Speak_AI`) fill their sound queues, in
   the main task. The ADPCM decoding happens here, not in the audio interrupt.
6. **`Sync_Delay`**: waits out the rest of the tick and shows the picture. See the next section.

`Frame++` counts ticks. The game logic is deterministic per tick, and that is what makes
null-modem play possible.

## Waiting and showing: `Sync_Delay`

The original game spun and polled the timer. The Amiga version instead sleeps in `Wait()` on two
signals: VBlank and the tick's timer (`Amiga_Sync_Wait`).

- **When the VBlank signal comes:**
  - `Color_Cycle` (the color cycling of water and fire) and `Call_Back` (the sound queues).
  - Input again (`Map.Input`). The map is redrawn (`Map.Render`) only if something has happened
    since the tick: a key, the mouse moved, a button pressed or the map scrolled.
  - **`Video_Render_Frame`**: shows the chunky page on the screen (next section).
- **When the timer comes:** the loop ends and the next tick begins.

The VBlank signal is a signal bit, and it stays set until someone waits for it. If a VBlank comes
while `Map.Render` runs, `Wait()` returns at once when the tick is done, so the new picture is
shown immediately. The graph shows this: the VBlank at 28 ms makes the C2P run right after the
logic.

Normally there is one picture with C2P per tick and one or two VBlanks where nothing has changed.
Those are skipped (`skip` in the statistics). Frames per second (30–43 in run23) counts every
display, also when only the pointer has moved. If the tick is not finished before the timer, the
picture is still shown once before the next tick (`shown`).

Menus and dialogs do not use `Sync_Delay`. There `Frame_Limiter` (`framelimit.cpp`) draws: a forced
frame waits for the next VBlank, and other frames are drawn only if a VBlank has passed since the
last one.

## From chunky to screen: `Video_Render_Frame`

`RenderSurface` (`video_amiga.cpp`):

1. **Skip** if nothing has been written since the last picture and the pointer has not moved.
   The comparison would otherwise cost about 5.5 ms.
2. **The pointer is drawn into the chunky page** (software pointer). The meter (the Help key) is
   drawn in too if it is on.
3. **`Amiga_Screen_Show`**, the partial C2P (`amiga_screen.c`):
   - Pass 1 (fast RAM only): each row is compared in groups of 32 pixels against a copy of the
     last picture. The blitter can finish its work meanwhile.
   - Pass 2: rows with the same changed groups are merged into rectangles, and each one is
     converted with Kalms' `c2p_rect` into the 8 bitplanes in chip memory (7–13 ms).
4. **The pointer is removed** from the chunky page again.

### Two bitmaps when scrolling

The screen has two bitmaps, A and B. Normally everything is drawn in the one that is shown.

- **When the map scrolls:**
  1. The blitter copies the shown bitmap, shifted, to the hidden one.
  2. The C2P draws the edges and whatever has moved there.
  3. The bitmap is shown with `ChangeScreenBuffer`, which queues the swap for the next VBlank. The
     processor does not wait for it.
- **After the swap:** drawing stays in the new bitmap until the map scrolls again.
- **Before the next move:** the blitter does not write to the old bitmap until Intuition has
  reported that it is no longer shown (`dbi_SafeMessage`). The wait is in the log.
- **The sidebar** is written to both bitmaps and never needs to be copied.

The details are in [README.md](README.md) under C2P.

### Latency

The picture on screen shows the state at the start of the tick. It is shown at the first VBlank
after the C2P, in the example 48 ms after the start of the tick. If the C2P finishes just after a
VBlank, it takes up to 20 ms more. The pointer is redrawn at every VBlank where the mouse has
moved, so up to 50 times per second, but it too goes through the C2P.

## The sound

Paula plays three buffers in chip memory in turn (14 bits: channels 0 and 3 on the left, 1 and 2
on the right). When a buffer has started playing, the audio interrupt comes. It points the
channels at the next buffer and mixes the game's sound tracks into the third buffer.

The game fills the tracks' queues (two chunks per track) from the main task in `Call_Back`. That
happens at every tick and every VBlank. The music therefore stops when the main task stands still
for a long time, for example while loading and saving (see PLAN).

## The statistics in `debug.log`

`AMIGA_STATS=1` writes a five-second window with the time per part. The names match the steps
above:

| Name | What |
|---|---|
| `input` | `Map.Input` in the tick |
| `render` | `Map.Render` in the tick |
| `logic` | `Logic.AI` |
| `sync` | all of `Sync_Delay` |
| `sleep` | sleep in `Wait()` |
| `cycle`, `cback` | `Color_Cycle`, `Call_Back` at VBlank |
| `linput`, `lrendr` | input and redraw at VBlank |
| `show` | `Video_Render_Frame` (with C2P) |
| `c2p` | `Amiga_Screen_Show` itself |
| `skip` | frames that were skipped |

`Map.Render` is divided further. These parts count both `render` and `lrendr`, in both games:

| Name | What |
|---|---|
| `rdraw` | all of `Draw_It`: the map, the sidebar, the radar and the tabs |
| `rmap` | the map alone; `rdraw` minus `rmap` is the sidebar and the rest |
| `rscrol` | scrolling: the picture is moved in the chunky page |
| `rnote` | scrolling: `Amiga_Note_Scroll` (waits, the move in the comparison copy, the blit's start) |
| `ricons` | terrain, smudges and overlays |
| `robjs` | units, buildings and animations (two calls per redraw in Red Alert) |
| `rshrou` | the shroud (two calls per redraw in Tiberian Dawn) |
| `rpage` | HidPage copied to SeenBuff |
| `shapes` | every shape drawn, in all the parts above, without the unpacking of new frames |

`shapes` is only measured with `AMIGA_STATS=2`, since the clock is read twice for every shape. Use
`AMIGA_STATS=1` to compare the other times. The parts from `rscrol` to `rshrou` are inside `rmap`.

Example from run23: 14.9 ticks/s, 32 frames/s, `render` 30–35 ms, `logic` 4–5 ms, `c2p`
10–11 ms per tick, `sleep` 25–40 % of the time.
