# Spelskärmens huvudloop på Amigan

Det här är vad som händer när spelet visar kartan: speltickar, ritning, C2P, väntan och
avbrott. Det gäller DOS-data i 320×256 PAL (huvudspåret). Siffrorna kommer från A1200-loggen
`run23` (Blizzard 1260, blitterrullning, `AMIGA_AUTOSCROLL`) och är ungefärliga.

![Tidslinje för en speltick](huvudloop-tid.svg)

## Vad som kör

Spelet har en enda task, huvudtasken, som gör både logik och ritning. Resten är avbrott och
hårdvara som går parallellt med den.

| Vem | Hur ofta | Vad den gör | Var |
|---|---|---|---|
| Huvudtasken | så fort den får | `Main_Loop`, sedan `Sync_Delay` | `conquer.cpp` |
| Timer (timer.device, `UNIT_MICROHZ`) | en gång per tick | väcker huvudtasken när ticken är slut | `Amiga_Sync_Wait` |
| VBlank-avbrott (egen server på `INTB_VERTB`) | 50 Hz | signalerar huvudtasken; flyttar pekarsprites i sidväljaren | `vbl_server` |
| Ljudavbrott (`INTB_AUD0`) | ungefär var 46:e ms | pekar Paula på nästa buffert och mixar nästa 1024 sampel | `soundio_amiga.cpp` |
| Blittern | när en flytt startas | flyttar kartbilden mellan bitmapparna med DMA | `Amiga_Screen_Scroll` |
| Intuition / input.device | vid varje händelse | lägger tangenter och knappar som IDCMP-meddelanden i fönstrets port | systemet |

Huvudtasken sover i `Wait()` mellan arbetet. Allt spelet gör sker alltså på ett ställe i
taget, och avbrotten rör inte spelets data. Det enda de delar är ljudspårens köer (ljudet)
och pekarens position (sidväljarens sprites).

## Speltick

Spelets takt är `Options.GameSpeed` i spelets 60-delssekunder. Standard är 4, alltså 15
tickar per sekund och 66,7 ms per tick. `FrameTimer` räknar ner. Taktens källa är spelets
egen timer, inte VBlank, så PAL och NTSC går lika fort.

En tick är ett varv i `Main_Loop` (`conquer.cpp`):

1. **`Map.Input`** (0,4 ms): läser tangenter och mus. Tangenter och knappar kommer från
   fönstrets IDCMP-port via `Amiga_Screen_Event` när tangentbordsklassen fylls på
   (`wwkeyboard_amiga.cpp`). Musens läge läses direkt från skärmen.
2. **`Map.Render`** (20–35 ms): ritar kartan, enheterna och sidopanelen i spelets
   chunky-sida (fast RAM, en byte per pixel). Bara det som ändrats ritas om.
   - När kartan har rullat flyttar spelet först bilden i chunky-sidan och anropar
     `Amiga_Note_Scroll`. Då startar blittern samma flytt i bitplanen (se nedan) och
     fortsätter själv medan resten av kartan ritas.
3. **`Logic.AI`** (4–5 ms): enheter rör sig, skjuter, bygger, AI:n tänker.
4. **`Queue_AI`**: utför kommandon som spelaren och AI:n har köat.
5. **`Call_Back`**: musiken (`Theme.AI`) och tal (`Speak_AI`) fyller på sina ljudköer, i
   huvudtasken. ADPCM-avkodningen sker här, inte i ljudavbrottet.
6. **`Sync_Delay`**: väntar ut resten av ticken och visar bilden. Se nästa avsnitt.

`Frame++` räknar tickar. Spellogiken är deterministisk per tick, och det är det som gör
nollmodemspel möjligt senare.

## Väntan och visning: `Sync_Delay`

Originalspelet snurrade och pollade timern. Amiga-versionen sover i stället i `Wait()` på två
signaler: VBlank och tickens timer (`Amiga_Sync_Wait`).

- **När VBlank-signalen kommer:**
  - `Color_Cycle` (vattnets och eldens färgcykling) och `Call_Back` (ljudköerna).
  - Input igen (`Map.Input`). Kartan ritas om (`Map.Render`) bara om något hänt sedan
    ticken: en tangent, musen flyttad, en knapp nedtryckt eller kartan rullad.
  - **`Video_Render_Frame`**: visar chunky-sidan på skärmen (nästa avsnitt).
- **När timern kommer:** loopen slutar och nästa tick börjar.

VBlank-signalen är en signalbit, och den ligger kvar tills någon väntar på den. Kommer en
VBlank medan `Map.Render` kör, returnerar `Wait()` direkt när ticken är klar, så den nya
bilden visas genast. Det syns i grafen: VBlanken vid 28 ms gör att C2P:n körs direkt efter
logiken.

Normalt blir det en bild med C2P per tick och en eller två VBlank där inget ändrats. Dessa
hoppas över (`skip` i statistiken). Bilder per sekund (30–43 i run23) räknar alla visningar,
även när bara pekaren har flyttat sig. Hinner ticken inte klart före timern visas bilden
ändå en gång innan nästa tick (`shown`).

I menyer och dialoger används inte `Sync_Delay`. Där ritar `Frame_Limiter`
(`framelimit.cpp`): en tvingad bild väntar på nästa VBlank, och andra ritas bara om en
VBlank har passerat sedan förra.

## Från chunky till skärm: `Video_Render_Frame`

`RenderSurface` (`video_amiga.cpp`):

1. **Hoppa över** om ingenting skrivits sedan förra bilden och pekaren står still.
   Jämförelsen skulle annars kosta cirka 5,5 ms.
2. **Pekaren ritas i chunky-sidan** (mjukvarupekare). Mätaren (Help-tangenten) ritas också
   in om den är på.
3. **`Amiga_Screen_Show`**, den partiella C2P:n (`amiga_screen.c`):
   - Pass 1 (bara fast RAM): varje rad jämförs i 32-pixelsgrupper mot en kopia av förra
     bilden. Blittern får arbeta klart under tiden.
   - Pass 2: rader med samma ändrade grupper slås ihop till rektanglar, och var och en
     konverteras med Kalms `c2p_rect` till de 8 bitplanen i chipminnet (7–13 ms).
4. **Pekaren tas bort** ur chunky-sidan igen.

### Två bitmappar vid rullning

Skärmen har två bitmappar, A och B. Normalt ritas allt i den som visas.

- **När kartan rullar:**
  1. Blittern kopierar den visade bitmappen, förskjuten, till den dolda.
  2. C2P:n ritar kanterna och det som rört sig där.
  3. Bitmappen visas med `ChangeScreenBuffer`, som köar bytet till nästa VBlank. Processorn
     väntar inte på den.
- **Efter bytet:** ritningen stannar i den nya bitmappen tills kartan rullar igen.
- **Före nästa flytt:** blittern skriver inte i den gamla bitmappen förrän Intuition har
  meddelat att den inte längre visas (`dbi_SafeMessage`). Väntan står i loggen.
- **Sidopanelen** skrivs i båda bitmapparna och behöver aldrig kopieras.

Detaljerna står i [README.md](README.md) under C2P.

### Fördröjning

Bilden som syns visar läget vid tickens början. Den visas vid första VBlank efter C2P:n, i
exemplet 48 ms efter tickens start. Blir C2P:n klar strax efter en VBlank dröjer det
ytterligare upp till 20 ms. Pekaren ritas om vid varje VBlank där musen har rört sig, alltså
upp till 50 gånger per sekund, men även den går genom C2P:n.

## Ljudet

Paula spelar tre buffertar i chipminnet i tur och ordning (14 bitar: kanal 0 och 3 till vänster,
1 och 2 till höger). När en buffert har börjat spelas kommer ljudavbrottet. Det pekar kanalerna på nästa
buffert och mixar spelets ljudspår till buffert nummer tre.

Spelet fyller på spårens köer (två bitar per spår) från huvudtasken i `Call_Back`. Det sker
vid varje tick och varje VBlank. Därför tystnar musiken när huvudtasken står still länge, till
exempel vid laddning och sparning (se PLAN).

## Statistiken i `debug.log`

`AMIGA_STATS=1` skriver ett femsekundersfönster med tid per del. Namnen hör ihop med
stegen ovan:

| Namn | Vad |
|---|---|
| `input` | `Map.Input` i ticken |
| `render` | `Map.Render` i ticken |
| `logic` | `Logic.AI` |
| `sync` | hela `Sync_Delay` |
| `sleep` | sömn i `Wait()` |
| `cycle`, `cback` | `Color_Cycle`, `Call_Back` vid VBlank |
| `linput`, `lrendr` | input och omritning vid VBlank |
| `show` | `Video_Render_Frame` (med C2P) |
| `c2p` | själva `Amiga_Screen_Show` |
| `skip` | bilder som hoppades över |

Exempel ur run23: 14,9 tick/s, 32 bilder/s, `render` 30–35 ms, `logic` 4–5 ms, `c2p`
10–11 ms per tick, `sleep` 25–40 % av tiden.
