# The original game's null-modem protocol (C&C DOS v1.22)

Worked out on 2026-12-16 from a recording of two DOS machines (DOSBox 0.74, `dos-pc/a` and
`dos-pc/b`) playing against each other through `tools/src/dos-nullmodem.ts`, and compared with
EA's source code in `ref/ea-td-nullmodem/` (`NULLCONN`, `NULLMGR`, `ra/NOSEQCON`, `EVENT.H`).
The recording (`dos-pc/capture.log`, 8,638 lines, ~4,300 frames) had no frame with a bad
checksum.

Everything is **little-endian** (PC). The Amiga must swap the byte order of every field larger
than a byte, and write and read the fields one at a time (not with a `memcpy` of structs).

## 1. Frame on the cable (`NullModemConnClass::Send`)

| Byte | Contents |
|---|---|
| 0–1 | start code `0xDABD` (`BD DA`) |
| 2–3 | length *n* of the data (u16) |
| 4–5 | check code `0xDEAF` (`AF DE`) |
| 6 … 6+*n*−1 | data (section 2) |
| 6+*n* … +3 | checksum (u32): `sum = rotl(sum, 1) + byte` for each data byte, starting at 0 |
| 6+*n*+4 | `0D` (`'\r'`), not counted by the receiver |

The receiver looks for the start code, checks the check code, the length and the sum, and drops
two bytes and searches on if something is wrong. No escape characters.

## 2. The connection layer (`CommHeaderType`, 7 bytes, packed)

| Byte | Field |
|---|---|
| 0–1 | `MagicNumber` = `0x1234` (`34 12`) |
| 2 | `Code`: 0 = DATA_ACK (needs an acknowledgement), 1 = DATA_NOACK, 2 = ACK |
| 3–6 | `PacketID` (u32) |

An ACK frame is just those 7 bytes, with the same `PacketID` as the packet it acknowledges.
DATA_ACK and DATA_NOACK are numbered separately. While connecting, packets are resent about once
a second until the acknowledgement comes.

The numbering continues from the menu into the game. When the dialog closes, both sides only
empty the send queue (`Init_Send_Queue`), and the receiver remembers the last number. In DOS
against DOS, the first acknowledged packet in the game had id 6. The Amiga at first started over
at 0 when the game started. DOS then acknowledged the order but threw it away as old, and both
got a connection error after about 390 ticks, with the same CRC in every tick until then. Now the
numbering is reset only when a new connection is made (`Reset_Connection`).

**DOSBox:** without `transparent:1`, DOSBox sends the line state (RTS/DTR) in the data stream
(`FF` + state byte, data `FF` as `FF FF`). With `transparent:1` the games never made contact:
both sent their SERIAL_CONNECT but neither acknowledged. So the game wants to see the other
side's line signals (DSR/CTS/DCD). A real cable provides them.

## 3. Settings packet (`SerialPacketType`, 75 bytes)

Sent as DATA_ACK while connecting and setting up.

| Byte | Field | Example |
|---|---|---|
| 0 | `Command` (u8) | 100 CONNECT, 101 GAME_OPTIONS, 103 GO, 105 TIMING |
| 1–12 | `Name[12]` | `Noname`, `foo` |
| 13–16 | `Version` (i32) | 2 |
| 17 | `House` (u8) | 0 = GDI |
| 18 | `Color` (u8) | 0, 1, 2 |
| 19 | `Scenario` (u8) | 1, 2 |
| 20–23 | `Credits` (u32) | 3000 |
| 24–27 | bit field, least significant bit first: IsBases, IsTiberium, IsGoodies, IsGhosties | `01 00 00 00` |
| 28 | `BuildLevel` (u8) | 3 |
| 29 | `UnitCount` (u8) | 6 |
| 30–33 | `Seed` (i32) | `0x7591` |
| 34–37 | `Special` (`SpecialClass`, bit field) | `00 21 00 20` |
| 38–41 | `GameSpeed` (u32) | 4 |
| 42–45 | `ResponseTime` (u32) | 3 (after TIMING) |
| 46–73 | `Message[28]` | |
| 74 | `ID` (u8) | 0 host, 1 the other; 0x40 in CONNECT |

The order in the recording: the host (A) sends CONNECT until B answers, then GAME_OPTIONS from
both, TIMING from both, new GAME_OPTIONS on every change (name, color, map) and finally GO from
the host.

The remaster's `SerialPacketType` in Vanilla Conquer (`defines.h`) has the same field order, but
`SerialCommandType` and `HousesType` are larger there. That is why the packet is written field by
field.

## 4. Game events (`EventClass`, always 13 bytes)

During the game the data is one or more events of 13 bytes each (frames of 20, 33 and 46 bytes =
7 + 1, 2, 3 events). FRAMEINFO is sent as DATA_NOACK every game tick; frames with commands
(movement, animation) go as DATA_ACK.

| Byte | Field |
|---|---|
| 0 | `Type` (u8): 2 MEGAMISSION, 16 ANIMATION, 20 FRAMESYNC, 23 FRAMEINFO, … (the same order as `EventType` in `EVENT.H`) |
| 1–4 | u32 bit field: `Frame` bits 0–26, `ID` bits 27–30, `IsExecuted` bit 31 |
| 5 | `MPlayerID` (u8): color in the high nibble, house in the low |
| 6–12 | union, 7 bytes |

The union, as it shows in the recording:
- FRAMEINFO / FRAMESYNC: `CRC` (u32), `CommandCount` (u16), `Delay` (u8).
- ANIMATION: `What` (u8), `Owner` (u8), `Where` (COORDINATE, u32), one unused byte.
- MEGAMISSION: `Whom` (u16), `Mission` (u8), `Target` (u16), `Destination` (u16).
  **`TARGET` is 16 bits in DOS 1.22**, otherwise it would not fit. EA's source also has
  `typedef unsigned short TARGET`, but Vanilla Conquer has made it 32 bits with a 24-bit index
  and an 8-bit type (`TARGET_MANTISSA`/`TARGET_EXPONENT` in `defines.h`, for large maps). When
  serializing, every `TARGET` must be converted between the two encodings (type in the high
  bits, index in the low), not just truncated.

Both machines sent the same scenario CRC in FRAMESYNC. FRAMEINFO carries the game's CRC for every
tick; if it differs between the machines, the simulation has gone out of sync.

## 5. Keeping in step with DOS

The game's CRC in FRAMEINFO is `Compute_Game_CRC` (`queue.cpp`): infantry, vehicles and buildings
(position and facing) and last a number from `rand()`. For two machines to give the same CRC they
must draw the same random numbers in the same order:

- `Random_Pick`/`Percent_Chance` is Watcom C's `rand()` (`dosrand.cpp`), seeded with `srand(Seed)`.
  `Sim_Random_Pick` is the table from EA's `RAND.CPP`.
- `MPlayerMax` is 4, as in the original (6 needed a secret setting). The houses and start points
  are chosen among `MPlayerMax`; with 6 the Amiga got the wrong house and the wrong start point.
- `Assign_Houses` goes, as in EA's source, through all free houses up to `MPlayerMax` and draws a
  side (`Random_Pick(0, 1)`) and a free color (`Random_Pick(REMAP_FIRST, REMAP_LAST)`, again until
  it is free) for each one, also without computer players. Without computer players the houses
  are then removed. Vanilla only made `MPlayerGhosts` houses. The number of draws depends on the
  seed, and they are made before the Tiberium pass, where `Tiberium_Adjust` uses up a different
  number of draws depending on where it starts. (The "eight unknown draws" were this.)
- `Logic.AI` skips no object. When an object removes itself during its AI and adds another (an
  MCV that is deployed becomes a construction yard), DOS takes the next object in the same place.
  Vanilla only counted the list's length and skipped it (`logic.cpp`). The loop is confirmed in
  the DOS code (GAME.NEW 0x7f776).
- `Desired_Facing256` computes as the original's assembler (`FACING.ASM`): when the smaller
  difference fits in a byte, both are halved until the larger one does too, before the division.
  Vanilla divided without halving, and the facing could come out different (`face.cpp`).
- The bits in `Special`: DOS has an extra field first (bit 0, always set), so every field in EA's
  `SPECIAL.H` is one bit higher. `0x00200021` is bit 0, IsDefenderAdvantage and IsTFast. With the
  wrong bits the defender advantage was off, and then MLRS/MSAM did not get their delay at the
  start (`nullwire.cpp`).
- `In_Range` measures, as in DOS, from the firing point (`Fire_Coord`) without the mutual check;
  the remaster measures from the centre minus the barrel's length (`techno.cpp`).
- `UnitClass::Scatter` does as DOS: no early exits, and without a threat the vehicle moves by its
  facing. `Nearby_Location` came from Red Alert 2019 (`unit.cpp`).
- The harvesters look for Tiberium as in DOS (`unit.cpp`): without shuffling the order of the
  corners (the remaster shuffles with C's `rand()`; DOS drew no numbers there), and every Tiberium
  cell counts the same (`Tiberium_Check` returns 1 in DOS, the remaster the amount). So the
  harvester goes to the first cell it finds in the ring, not the richest. Both were noticed when a
  refinery was built.
- Units guarding an area (`Mission_Guard_Area`, e.g. the soldiers running out of a sold building)
  stand still as in DOS: the remaster let them make random moves (`Random_Animate`) and checked
  that the target was on the map. DOS does neither (`foot.cpp`).
- The remaster's "virtual" animations and steps (for its 4K graphics) do not exist in DOS and are
  not used in null-modem games. They kept fire animations alive longer and added more to the
  list, so that the random numbers were drawn in a different order (`anim.cpp`).

- Red Alert's AI (`USE_RA_AI`, added 2019) does not run in null-modem games: it let the empty
  computer houses draw random numbers every tick (`house.cpp`).

### Review against the DOS code (2026-12-19)

The remaster and Vanilla Conquer have changed the game logic in many places. Three reviews looked
for changes that can make null-modem games lose sync:

- **The random calls.** DOS `GAME.NEW` has 145 calls to `IRandom` (file offset 0xed0ac) and
  `rand()` (0xf1153). They are paired up file by file with our 192, with the arguments as the key
  (`(0,4)`, `(6,11)` …). The houses' AI, the Tiberium growth, the animations, the building damage,
  the crates, the bullets and the foot soldiers match call for call. Our surplus is
  `#ifdef NEVER`, `BOXING` (disabled), Red Alert's AI and the places fixed below.
- **`USE_RA_AI`.** The remaster replaced the computer players' AI with Red Alert's, and the
  original code remains under `#ifndef USE_RA_AI`. In null-modem games the original is now chosen
  at run time: idle orders (`Enter_Idle_Mode`), the building site for the MCV (`Goto_Clear_Spot`,
  without Red Alert's random start point), placing buildings, `Can_Build`, start units and blitz
  for computer players, and target evaluation.
- **Vanilla Conquer's own changes.** Our code is compared with EA's remaster source token by
  token (comments and line breaks do not count). Changes that affect the game are turned off in
  null-modem games: moving new units ("GB 2022"), the MHQ's rule and the computer's selling of
  damaged buildings.

Fixed in the same review, each checked in the DOS code:

- **Build time** (`Time_To_Build`): DOS counts the base cost, the difficulty and Nod's faster
  vehicles. The computer's IQ and the power do not affect the build time.
- **Searching the whole map** (`Greatest_Threat`, `Evaluate_Object`): DOS takes the first of
  equally good targets and computes the distance as in the original. The remaster draws lots
  between them and has a formula of its own from Red Alert.
- **Path finding** (`Find_Path`): DOS gives `Follow_Edge` 302 as the limit, Vanilla Conquer 400.

Checked with replays (below):

| Recording | Game | Matches |
|---|---|---|
| `capture2.log` | DOS against DOS, seed 7858, map 1, 4 orders | all 375 ticks |
| `seed27854.log` | DOS against DOS, seed 27854, map 1, 27 orders | all 8885 ticks |
| `capture.log` | DOS against DOS, seed 30097, map 2, 21 orders | all 3697 ticks |
| `amiga-vs-dos.log` | the Amiga (FS-UAE) against DOS, 2026-12-18, orders from both (9+18) | all 2468 ticks, and both sides' CRC equal in the game |
| `refinery.log`, `refinery2.log` | the Amiga against DOS, refinery built; the games lost sync (the Amiga had the old code) | all ticks DOS sent (1802, 1409) |
| `sell.log` | the Amiga against DOS, DOS sold a power plant; the game lost sync (the Amiga had the old code) | the DOS side up to tick 2703 |
| `seed940.log` | the Amiga (before the fixes) against DOS, 3 ticks | tick 0 as DOS (then the replay stops at the Amiga's old CRC) |

The test mode prints every object's contribution when it differs (`VC_SYNCTEST_DUMP=<tick>` does
it for a chosen tick); a single changed object can be worked out backwards from DOS's CRC.

### DOS's own random numbers (`tools/dos-rand-patch.py`)

The script patches a copy of GAME.NEW (v1.22) so that `rand()` sends 16 words of the stack to
LPT1 on every call. That shows which code in the original drew which number. The copies are in
`dos-pc-rand/a` and `b`, and the rig writes LPT1 to `<machine>-lpt.bin` with `DOS_LPT=1`:

```
DOS_PC=../dos-pc-rand DOS_LPT=1 DOSBOX_X=1 DOS_KEYS="down down enter down down enter" \
  CABLE_PACE=0 npx tsx src/dos-nullmodem.ts --log ../dos-pc-rand/game.log
python3 tools/dos-rand-patch.py --read dos-pc-rand/a-lpt.bin dos-pc/a/CNC/GAME.NEW
```

`--read` prints every call with the `call` addresses (file offsets) found on the stack; some are
old values. `rand` is at 0xf1153, `IRandom` calls it from 0xed0e4, and the game's CRC draw comes
from 0x9a36c. The rig starts machine b four seconds after a: two machines that send the same
connection packet (the game's clock and a buffer address) take each other for an echo, and DOS
says "not a null modem cable".

### The test mode (`synctest.cpp`)

The Mac/PC build can load a null-modem game without menus and connection and print the object
part of the CRC. Run it without a window, otherwise the game takes the mouse:

```
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
VC_SYNCTEST="seed=20255 scen=1 local=00 their=20" ./vanillatd
```

`ticks=<n>` in `VC_SYNCTEST` runs n ticks and prints the CRC for each.

**Replay.** `tools/replay.sh <log>...` replays recorded games (cable logs from
`tools/src/dos-nullmodem.ts --log`) without a window and without an emulator, in a few seconds. It
takes the settings from the log's last GO packet and the other side's last settings packet. The
players' orders are carried out in the frame they were sent for, player by player in `MPlayerID`
order as `Execute_DoList` does, after the tick's CRC. Every tick's CRC is compared with FRAMEINFO
from both sides. Words in `VC_SYNCTEST` also apply and go before the log's (for example
`skew=-2`). The script runs `VC_SYNCTEST_REPLAY=<log>` in `build/run-dos`.
`VC_SYNCTEST_TRACE=<file>` writes every draw with its source line, `VC_SYNCTEST_MAP=<file.ppm>`
draws the whole map without shroud. See the comment in `synctest.cpp` for more variants. The game
sometimes crashes in the test mode (the timer thread); run it again.

### Automatic test (two Mac builds)

The Mac build with networking (`cmake -S . -B build-net -DNETWORKING=ON -DMAKE_BUNDLE=OFF`) has a
null-modem cable over TCP (`common/tcpserial.cpp`, `VC_NULLMODEM_TCP=listen:<port>` or
`connect:<host>:<port>`). `tools/nullmodem-test.sh` starts two games without windows against each
other:

```bash
tools/nullmodem-test.sh build-net "frames=6000 seed=14 ghosts=1 crates=1 credits=10000 scen=3"
```

The settings (`VC_NULLMODEM_AUTO`, `nullgame.cpp`): `frames`, `seed`, `scen` (index in the
list), `ghosts`, `bases`, `tiberium`, `crates`, `credits`, `units`, `speed` and `every` (how many
frames apart each side gives three random orders). `desync=<frame>` makes the host alone draw a
random number, to show that the test notices a desync. The games compare the CRC every tick as
usual; on a desync both exit with status 2. The data is read from `data-dos/` (`CNC_DATA=` for
another folder).

## Not settled yet

- Computer players ("AI Players") in null-modem games: the original code runs now, but no
  recording has tried it.
- The helipad's reloading at low power (`Mission_Repair`): Vanilla Conquer computes with
  `fixed`, EA with integers. DOS is not checked.
- The placement check (`Passes_Proximity_Check`) is Red Alert's version. DOS is not checked.
- About ten of DOS's random calls have not been paired with any function (among them at
  0x823e0, 0x84f5c and 0xe0644–0xe1b34, probably the setup of the scenario and the houses).
- The unions of the other event types (PLACE, PRODUCE, SELL, MESSAGE …): needs a recording where
  they occur.
- Whether DOS accepts a `Version` other than 2.
- The Amiga against DOS on real hardware (tried in FS-UAE against DOSBox-X: in step for 2468 ticks).
