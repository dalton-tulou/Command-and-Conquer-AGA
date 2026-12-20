# Inventory of the drawing layer for B2

Goal: the game believes the screen is 640×512 but draws into a buffer of 640×256.
Every write and read must go through adapted functions that divide Y by 2 and choose
the pre-blended version by Y parity. This applies to Tiberian Dawn in Vanilla Conquer
(`common`, `tiberiandawn`). The map editor (`maped*`) and the DLL interface (`dll*`) are
not built and are not counted.

## 1. Low-level functions (common/)

All normal drawing goes through `GraphicViewPortClass` (`common/graphicsviewport.h`)
and on to a small number of C functions. This is where the halving belongs.

| Function | File | Used for | B2 handling |
|---|---|---|---|
| `Buffer_Frame_To_Page` | keybuff.cpp:1245 | all SHP through `CC_Draw_Shape` (units, buildings, anims, sidebar) | choose the pre-blended frame by `y & 1`, draw at `y/2`. All effects (shadow, ghost, fading, predator, remap) are per-pixel table lookups and work unchanged |
| `Buffer_Draw_Stamp(_Clip)` | stamp.cpp:106/168 | terrain tiles 24×24 | always even Y → one version, draw 12 rows |
| `Buffer_Fill_Rect` | drawbuff.cpp:39 | boxes, dialogs, sidebar | `y0/2 .. y1/2`; gives the right height for even sizes |
| `Buffer_Draw_Line` | drawline.cpp:64 | selection frames, menus, radar | draw in halved Y (Bresenham on 256 rows). Horizontal lines on an odd row end up on the same row as the row above |
| `Buffer_Put_Pixel` / `Get_Pixel` | drawbuff.cpp:17/29 | radar, debug | `y/2` |
| `Buffer_Remap` | drawbuff.cpp:82 | darkening of cells, health bars | `y/2`, height `/2` |
| `Buffer_Clear` | drawbuff.cpp:71 | clearing | unchanged |
| `Buffer_Print` | font.cpp:316 | all text | pre-blended font, draw at `y/2` (see 6) |
| `Linear_Blit_To_Linear` | linear.cpp:17 | `Blit` between pages and scrolling | Y and height `/2`. An odd Y offset only occurs in the screen shake (see 3) |
| `Linear_Scale_To_Linear` | linear.cpp:105 | `Scale` – the radar, menus, intro | target height `/2`; the source can be a 1:1 picture from the game or an empty stage buffer (see 4) |
| `Buffer_To_Page` | drawbuff.cpp:129, buffer.cpp:142 | pictures (CPS/PCX) to the screen | pre-blended in advance as a whole picture |
| `Texture_Fill_Rect` | graphicsviewport | button texture in dialogs | `y/2`, pre-blended texture |
| `To_Buffer` | tobuff.cpp | reads back from the screen | `y/2` (see 2) |
| `WWMouseClass` | wwmouse.cpp | software pointer | replaced entirely by a hardware sprite |

`GraphicViewPortClass` also has `Get_Height()`, `Change()` and window clipping
(`WindowList`). They should keep answering in 512 coordinates so the game code does not
notice a difference; only the low-level functions know the real height.

## 2. Direct buffer access (past the drawing functions)

Searched for `Get_Offset()`, `Get_Buffer()`, `Get_Pitch()`, `Get_XAdd()` outside the
drawing layer. Everything that is not drawing (LCW/file buffers in load.cpp, jshell.cpp,
straw/pipe) is removed from the list.

| Place | What | Action |
|---|---|---|
| common/drawmisc.cpp:22 `Fat_Put_Pixel` | the radar's pixels (vehicles and map cells in the zoomed radar) | rewrite with halved Y, or draw through `Fill_Rect` |
| common/tobuff.cpp:47 `To_Buffer` | saves the background under message boxes (msgbox.cpp:230) | `y/2`, half the height |
| common/wsa.cpp:498/515 | WSA animations (intro, map selection, score) | outside the game → can be ignored or pre-blended |
| common/interpal.cpp:354 | `Interpolate_2X_Scale`, 320→640 for videos and some pictures | not used on the Amiga (no videos); pictures are pre-blended |
| common/filepcx.cpp | loads PCX into a buffer | pictures are pre-blended in advance |
| tiberiandawn/init.cpp:1585 | VQA picture buffer | not used (no videos) |
| tiberiandawn/conquer.cpp:2468 | `Build_Frame` to `SysMemPage` as a temporary buffer | no screen access, harmless |

No game code files (units, buildings, map, sidebar) write directly into picture memory.
All game graphics go through the functions in section 1.

## 3. Assumptions about size and offset

- **Screen shake** (conquer.cpp:4020, `Shake_The_Screen`, called from anim, building, unit,
  score): blits with ±2 rows → ±1 row in 256. Works, and on the Amiga it is best replaced by a
  copper offset of the picture start.
- **`SeenBuff.Get_Height()`** is used in display.cpp (tactical height), sidebar.cpp (the
  sidebar's height) and dialog centring. Should keep answering 512.
- **Scrolling** (display.cpp ~2152, `Draw_It`) blits the hidden page by `oldx/oldy` pixels.
  With even Y scrolling `oldy` is always even → `oldy/2` whole rows. That line is already in
  the prototype (`Amiga_Note_Scroll`).
- **Rubber-band selection** (display.cpp:2413) draws a rectangle with the mouse's Y, which can
  be odd; the line drawing rounds, which is enough.

## 4. Special cases

- **The radar** (radar.cpp, works in B2 without changes): draws map cells by scaling
  `_TileStage` (24×24) to `ZoomFactor` pixels, plots units with `Put_Pixel`/`Fat_Put_Pixel`
  and scales icons with `_IconStage`. The radar area has its own resolution per map pixel. The
  simplest is to draw the radar in half height directly (1 pixel per cell becomes 1×0.5 → merge
  two rows per radar row, or choose a zoom level so that each cell becomes 2 pixels high).
  It is the largest single special case.
- **The stealth tank and shadows** read the background pixel by pixel in
  `Buffer_Frame_To_Page`. The background is already halved, so it works.
- **Cell markers** (cell.cpp:977/989, `Remap` + `Draw_Rect`) when placing buildings: a 24×24
  cell at even Y → 12 rows.
- **Health bars and selection corners** (techno.cpp:1080–1119): rectangles and lines 3–4 pixels
  high at the unit's Y, which can be odd. Need no pre-blending, but become 1–2 rows high. Tested
  visually.
- **Old pixel loops** in conquer.cpp:2538 are commented out (`#if 0`).

## 5. Y parity for grid-bound graphics

`Coord_To_Pixel` subtracts `CELL_PIXEL_H * 2 = 48` (even) and the map's Y is even with even
scrolling. Graphics drawn with `SHAPE_CENTER` end up at `y − height/2` (keybuff.cpp:1288), so
the parity depends on the picture's height.

Checked in the game data (height/2 must be even to land on an even row):

| Group | Heights | Parity |
|---|---|---|
| Buildings (27) | 24, 48, 72 | always even |
| Trees and rocks (TEM) | 24, 48, 72 | always even |
| Tiberium, walls, fences | 24 | always even |
| Crates (SCRATE, WCRATE) | 11 | **odd** → two versions (or move one row) |

Buildings are drawn from `Center_Coord`, which is at the cell's middle in whole pixels, so
`center − height/2` becomes the cell's top edge. Animations on buildings (fire, smoke, the
factory's door) have their own offsets and need checking when they are drawn.

Everything that moves freely (units, infantry, aircraft, projectiles, explosions, muzzle
flashes) can end up on any row and gets two versions.

## 6. Text

`Buffer_Print` draws characters from the font files (6PT, 8PT, SCOREFNT and others) at a pixel
position. Text in the sidebar, dialogs and menus is almost always at constant positions, but
`Fancy_Text_Print` is called from ~200 places with a computed Y. The fonts are small, so two
pre-blended versions per font are cheap. Then the position does not matter.

The color is set when printing through `Set_Font_Palette_Range` (a color table per font). That
means the characters cannot be pre-blended to final colors in advance: the picture must be
pre-blended in the font's *color indexes* (0–15) and the result looked up in the table when
printing. Blended edge pixels then need their own indexes, so an extended color table per font
(e.g. 16 + 16·15/2 pairs, in practice few). This is the only place where pre-blending is not
enough as it is.

## 7. Estimated scope

| Part | Size |
|---|---|
| The low-level functions in section 1 (halve Y, choose version) | ~10 functions, small |
| Pre-blended SHP with two versions, loading and selection | medium (the TS tool exists) |
| Fonts with index pre-blending | medium |
| The radar | medium |
| `Fat_Put_Pixel`, `To_Buffer` | small |
| Pictures and menus (CPS/PCX, fully pre-blended) | small |
| Intro, map selection, score (WSA/VQA) | out of scope or later |

No game code outside the radar and a few single places needs to change. Most of B2 is in
`common/` and in the TS tool.

## 8. Status in the Mac prototype (2026-12-09)

B2 is built behind the environment variable `AMIGA_B2=1` (the same binary runs variant A
without it). The halving is in `common/amiga_b2.{h,cpp}` and in the low-level functions above:
pictures, cells, text, rectangles, lines, pixels, remap, blit (page↔page, buffer→page,
page→buffer), scaling, `To_Buffer` and `Fat_Put_Pixel`. Hardware blits are turned off for
halved pages, both blit and fill (`Fill_Rect` fills boxes over 32×32 with the hardware). The
blend table has got the player color rule (176–191).

The pictures are blended when drawn with the same rules as the TS tool; on the Amiga they are
loaded pre-blended. Text is also blended when drawn; the index pre-blending in section 6 is
still not done.

Run in GDI mission 1 with and without scrolling: terrain, units, sidebar, tabs and help texts
look as in variant A, except that thin details get bolder with "keep edge". No tears when
scrolling.

The radar is tested with the test switches `AMIGA_RADAR=1` (radar without a radar building) and
`AMIGA_REVEAL=1` (reveals the map): map cells, unit dots, corner markers and frame look as in
variant A. So the radar needed no change of its own; the scaling and `Fat_Put_Pixel` were
enough. Zoomed mode: see below.

The build icons are tested with `AMIGA_BASE=1` (gives the player a construction yard, power
plant, barracks and factory, money and build level 7, and starts producing a power plant, an
infantryman and a jeep): icon pictures, greyed icons, the countdown sector, "Ready" and the icon
texts look as in variant A. The icon texts get a little bolder.

The player colors are tested in Nod mission 1 (the desert palette) with `AMIGA_SIDE=nod` and
`AMIGA_BASE=1`: the Nod buildings get red stripes in both modes and no GDI colors leak through,
so the rule for 176–191 works. In B2 the stripes get a little stronger, since a player color
wins over a normal color instead of being blended.

The stealth tank is tested with `AMIGA_STANK=1` (three of the player's stealth tanks in the
middle of the picture, Nod mission 1): the fading and the shimmer in stealth mode look as in
variant A. The shimmer reads the background sideways, so the halving does not affect it; in B2
the silhouette gets a little more dotted and sharp-edged.

The message boxes are tested with `AMIGA_MSGBOX=1` (first a box without buttons that closes
itself after 4 seconds and restores the background with `To_Buffer` and `Buffer_To_Page`, then
one with an OK button that stays): frame, corner symbols, text and button look as in variant A,
and the background is restored without leftovers. The text gets a stronger green in B2, since it
is not blended with the black background. The box without buttons never shows in the SDL window
(the game waits without updating the screen, in both modes), but the restoring after it is
checked anyway.

The menus are tested: the main menu (without autostart) and the options menu in the game
(`AMIGA_OPTIONS=1`, opens it as the Options tab does). Background picture, logo, buttons, frame
and text look as in variant A; the text gets a stronger green in B2. The menus are still in the
top 400 rows (see PLAN.md).

The radar's zoomed mode is tested with `AMIGA_RADAR_ZOOM=1` (toggles the zoom once, as the Map
button does): the map cells are scaled into the radar by a factor of 6 through the halved
scaling and look as in variant A, as do units and corner markers.

The options menu's sub-menus are tested with `AMIGA_DIALOG=load|save|delete|controls|
visual|sound`: lists, the selected row, text fields, sliders, scroll buttons and buttons look as
in variant A. Load and delete only show the box "No saved games available" since there are no
saved games, so their lists are not tested (the same list as in Save).

Free graphics on an odd row are tested with `AMIGA_FX=1`: every twelfth frame the same explosion
twice next to each other, the right one a pixel lower (even and odd row), plus tanks from both
sides and an Orca and an Apache hunting enemies. The explosions come out whole in both parity
versions and look as in variant A, a little fuller with more sparks left at the edge.
Helicopters with shadows, tanks, hits, smoke and debris look right, without half figures or
leftovers. Small projectiles barely show in either version.

All drawing cases from the inventory have now been run in B2. Left: the fonts.
