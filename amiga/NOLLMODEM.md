# Originalets nollmodemprotokoll (C&C DOS v1.22)

Bestämt 2026-12-16 ur en inspelning av två DOS-maskiner (DOSBox 0.74, `dos-pc/a` och
`dos-pc/b`) som spelade mot varandra genom `tools/src/dos-nullmodem.ts`, och jämfört med
EA:s källkod i `ref/ea-td-nullmodem/` (`NULLCONN`, `NULLMGR`, `ra/NOSEQCON`, `EVENT.H`).
Inspelningen (`dos-pc/capture.log`, 8 638 rader, ~4 300 ramar) hade ingen ram med fel
kontrollsumma.

Allt är **little-endian** (PC). Amigan måste vända byte-ordningen på varje fält som är
större än en byte, och skriva och läsa fälten ett och ett (inte med `memcpy` av structar).

## 1. Ram på kabeln (`NullModemConnClass::Send`)

| Byte | Innehåll |
|---|---|
| 0–1 | startkod `0xDABD` (`BD DA`) |
| 2–3 | längd *n* på datan (u16) |
| 4–5 | kontrollkod `0xDEAF` (`AF DE`) |
| 6 … 6+*n*−1 | data (avsnitt 2) |
| 6+*n* … +3 | kontrollsumma (u32): `sum = rotl(sum, 1) + byte` för varje databyte, start 0 |
| 6+*n*+4 | `0D` (`'\r'`), räknas inte av mottagaren |

Mottagaren letar efter startkoden, kontrollerar kontrollkoden, längden och summan, och
slänger två byte och söker vidare om något är fel. Inga escape-tecken.

## 2. Anslutningslagret (`CommHeaderType`, 7 byte, packat)

| Byte | Fält |
|---|---|
| 0–1 | `MagicNumber` = `0x1234` (`34 12`) |
| 2 | `Code`: 0 = DATA_ACK (kräver kvittens), 1 = DATA_NOACK, 2 = ACK |
| 3–6 | `PacketID` (u32) |

En ACK-ram är bara de 7 byten, med samma `PacketID` som paketet den kvitterar.
DATA_ACK och DATA_NOACK har var sin numrering. Under anslutningen skickas paketen om
ungefär en gång per sekund tills kvittensen kommer.

Numreringen fortsätter från menyn in i spelet. När dialogen stängs tömmer båda sidor bara
sändkön (`Init_Send_Queue`), och mottagaren minns det senaste numret. I DOS-mot-DOS
fick det första kvittensbelagda paketet i spelet id 6. Amigan började först om på 0 när
spelet startade. DOS kvitterade då ordern men kastade den som gammal, och båda fick
anslutningsfel efter cirka 390 tick, med samma CRC i varje tick fram till dess. Nu
nollställs numreringen bara när en ny anslutning görs (`Reset_Connection`).

**DOSBox:** utan `transparent:1` skickar DOSBox linjens tillstånd (RTS/DTR) i dataströmmen
(`FF` + tillståndsbyte, data-`FF` som `FF FF`). Med `transparent:1` fick spelen aldrig
kontakt: båda skickade sitt SERIAL_CONNECT men ingen kvitterade. Spelet vill alltså se
motpartens linjesignaler (DSR/CTS/DCD). En riktig kabel ger dem.

## 3. Inställningspaket (`SerialPacketType`, 75 byte)

Skickas som DATA_ACK under anslutning och inställning.

| Byte | Fält | Exempel |
|---|---|---|
| 0 | `Command` (u8) | 100 CONNECT, 101 GAME_OPTIONS, 103 GO, 105 TIMING |
| 1–12 | `Name[12]` | `Noname`, `foo` |
| 13–16 | `Version` (i32) | 2 |
| 17 | `House` (u8) | 0 = GDI |
| 18 | `Color` (u8) | 0, 1, 2 |
| 19 | `Scenario` (u8) | 1, 2 |
| 20–23 | `Credits` (u32) | 3000 |
| 24–27 | bitfält, minst signifikanta biten först: IsBases, IsTiberium, IsGoodies, IsGhosties | `01 00 00 00` |
| 28 | `BuildLevel` (u8) | 3 |
| 29 | `UnitCount` (u8) | 6 |
| 30–33 | `Seed` (i32) | `0x7591` |
| 34–37 | `Special` (`SpecialClass`, bitfält) | `00 21 00 20` |
| 38–41 | `GameSpeed` (u32) | 4 |
| 42–45 | `ResponseTime` (u32) | 3 (efter TIMING) |
| 46–73 | `Message[28]` | |
| 74 | `ID` (u8) | 0 värd, 1 den andra; 0x40 i CONNECT |

Ordningen i inspelningen: värden (A) skickar CONNECT tills B svarar, sedan GAME_OPTIONS
från båda, TIMING från båda, nya GAME_OPTIONS vid varje ändring (namn, färg, bana) och
till sist GO från värden.

Remasterns `SerialPacketType` i Vanilla Conquer (`defines.h`) har samma fältordning, men
`SerialCommandType` och `HousesType` är större där. Därför skrivs paketet fält för fält.

## 4. Spelhändelser (`EventClass`, alltid 13 byte)

Under spelet består datan av en eller flera händelser à 13 byte (20, 33 och 46 byte ramar =
7 + 1, 2, 3 händelser). FRAMEINFO skickas som DATA_NOACK varje speltick; ramar med
kommandon (förflyttning, animering) går som DATA_ACK.

| Byte | Fält |
|---|---|
| 0 | `Type` (u8): 2 MEGAMISSION, 16 ANIMATION, 20 FRAMESYNC, 23 FRAMEINFO, … (samma ordning som `EventType` i `EVENT.H`) |
| 1–4 | u32 bitfält: `Frame` bit 0–26, `ID` bit 27–30, `IsExecuted` bit 31 |
| 5 | `MPlayerID` (u8): färg i höga nibblen, hus i låga |
| 6–12 | union, 7 byte |

Unionen, som den syns i inspelningen:
- FRAMEINFO / FRAMESYNC: `CRC` (u32), `CommandCount` (u16), `Delay` (u8).
- ANIMATION: `What` (u8), `Owner` (u8), `Where` (COORDINATE, u32), en oanvänd byte.
- MEGAMISSION: `Whom` (u16), `Mission` (u8), `Target` (u16), `Destination` (u16).
  **`TARGET` är 16 bitar i DOS 1.22**, annars ryms det inte. EA:s källa har också
  `typedef unsigned short TARGET`, men Vanilla Conquer har gjort det till 32 bitar med
  24 bitars index och 8 bitars typ (`TARGET_MANTISSA`/`TARGET_EXPONENT` i `defines.h`, för
  stora kartor). Vid serialiseringen måste varje `TARGET` räknas om mellan de två
  kodningarna (typ i de höga bitarna, index i de låga), inte bara kortas.

Båda maskinerna skickade samma scenario-CRC i FRAMESYNC. FRAMEINFO bär spelets CRC för
varje tick; skiljer den sig mellan maskinerna har simuleringen kommit ur takt.

## 5. Amiga mot Amiga

På den här branchen kör spelet Vanilla Conquers vanliga spelkod, och nollmodem fungerar
**bara mellan två Amigor** (eller två Mac-byggen). Kabeln, ramarna och paketen är
originalets (avsnitt 1–4), men spelet drar inte sina slumptal som DOS C&C och kommer
därför ur takt mot DOS.

Anpassningen till DOS v1.22 (Watcom-`rand()`, husval, områdesvakt, Tiberium_Check,
byggtider, sökvägar med mera) ligger på branchen `nullmodem-dos` (commit c2e3845). Där
finns också inspelnings- och uppspelningsverktygen (`tools/src/dos-nullmodem.ts`,
`tools/replay.sh`, `synctest.cpp`) och resultaten mot DOS.

### Automatiskt test

Mac-bygget med nätverk (`cmake -S . -B build-net -DNETWORKING=ON -DMAKE_BUNDLE=OFF`) har
en nollmodemkabel över TCP (`common/tcpserial.cpp`, `VC_NULLMODEM_TCP=listen:<port>` eller
`connect:<värd>:<port>`). `tools/nullmodem-test.sh` startar två spel utan fönster mot
varandra:

```bash
tools/nullmodem-test.sh build-net "frames=6000 seed=14 ghosts=1 crates=1 credits=10000 scen=3"
```

Inställningarna (`VC_NULLMODEM_AUTO`, `nullgame.cpp`): `frames`, `seed`, `scen` (index i
listan), `ghosts`, `bases`, `tiberium`, `crates`, `credits`, `units`, `speed` och `every`
(var hur många bildrutor varje sida ger tre slumpade order). `desync=<bildruta>` gör att
värden ensam drar ett slumptal, för att visa att testet märker en osynk. Spelen jämför
CRC varje tick som vanligt; vid osynk avslutas båda med status 2. Data läses ur
`data-dos/` (`CNC_DATA=` för en annan mapp).

Resultat 2026-12-19: fyra spel om 6000 bildrutor (två till fyra hus, med och utan baser
och datorspelare) och ett om 9000 höll takten hela vägen. `desync=300` märktes vid
bildruta 305.

## Inte bestämt än

- De övriga händelsetypernas unioner (PLACE, PRODUCE, SELL, MESSAGE …): kräver en
  inspelning där de förekommer.
- Om DOS godtar en annan `Version` än 2.
- Amiga mot Amiga på riktig hårdvara, och i två FS-UAE.
