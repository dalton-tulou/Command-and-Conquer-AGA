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

## 5. Amiga against Amiga

On this branch the game runs Vanilla Conquer's normal game code, and null modem works **only
between two Amigas** (or two Mac builds). The cable, frames and packets are the original's
(sections 1–4), but the game does not draw its random numbers as DOS C&C does and therefore goes
out of sync against DOS.

The adaptation to DOS v1.22 (Watcom `rand()`, house assignment, area guard, Tiberium_Check, build
times, path finding and more) is on the branch `nullmodem-dos`. It also has the recording and
replay tools (`tools/src/dos-nullmodem.ts`, `tools/replay.sh`, `synctest.cpp`) and the results
against DOS.

### Automatic test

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

Results 2026-12-19: four games of 6000 frames (two to four houses, with and without bases and
computer players) and one of 9000 stayed in sync all the way. `desync=300` was noticed at
frame 305.

## Not settled yet

- The unions of the other event types (PLACE, PRODUCE, SELL, MESSAGE …): needs a recording where
  they occur.
- Whether DOS accepts a `Version` other than 2.
- Amiga against Amiga on real hardware, and in two FS-UAE instances.
