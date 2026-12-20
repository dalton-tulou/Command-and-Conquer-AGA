# Amigabygget

Spelet korskompileras för AmigaOS (68060 med FPU, AGA) och körs i FS-UAE.

## Verktyg

- **Kompilator:** m68k-amigaos-gcc 16.2 (AmigaDev 16.2-rc27) i `~/opt/amiga-gcc/16.2-rc27`.
  `-m68060 -mhard-float` väljer multilib `libm020/libm881` (byggd för `-m68020-60`).
  Dess libgcc har inga 64-bitars `mulu.l`/`divu.l`, så 68060.library behövs inte för dem.
- **SDL 1.2-headerfiler:** spelets tangentkoder (`VK_`) är SDL 1.2:s. Biblioteket länkas inte.
  Headerfilerna ligger i `~/dev/tools/sdl12-gcc16/include/SDL`, byggda från amiga-gcc:s
  `projects/libSDL12` med samma kompilator.
- Andra sökvägar sätts med `-DAMIGA_GCC_PREFIX=...` och `-DAMIGA_SDL_PREFIX=...`.

## Version

Portens versionsnummer står i `common/amiga_version.h` (`AMIGA_VERSION`, nu 0.1, och
datumet). Höj det vid varje utgåva och ändra samtidigt versionsraden överst i spelarnas
`amiga/ReadMe.txt`. Numret syns:
- längst ner till höger i huvudmenyn och i alternativmenyn, som `V0.1 R19 0589079`
  (`R` är antalet commits och sist kommer commiten; `~` före den betyder ocommittade ändringar),
- i Shell med `Version CONQUER` (strängen `$VER: CONQUER 0.1 (16.12.2026)` i
  `amiga_version.c`),
- i början av `debug.log`.

## Bygga

```bash
cmake -S . -B build-m68k -DCMAKE_TOOLCHAIN_FILE=$PWD/amiga/cmake/m68k-amigaos.cmake -DSDL1=ON -DSDL2=OFF -DOPENAL=OFF -DNETWORKING=ON -DAMIGA_PROTO=ON -DBUILD_VANILLARA=OFF -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build-m68k -j8
```

## Köra i FS-UAE

```bash
cd tools && npx tsx src/uae-game.ts
```

Skriptet lägger spelet (strippat) i `build-m68k/uae/boot` och startar en A1200 med
Blizzard 1260 och 32 MB, med PAL-chipset. DH1: är speldatan, DH2: Workbench.

Speldatan är DOS-datan i `data-dos/`, PAL 320×256. Spelet slår på DOS-läget
självt (LOCAL.MIX finns, CCLOCAL.MIX saknas). `--ntsc` kör NTSC-chipset och startar spelet
med `NTSC` (320×200). `--intro` skriver `PlayIntro=yes`: första starten som i paketet med filmerna (introt, sedan
direkt till sidvalet). `--wb` startar spelet från Workbench (via en projektikon i
`SYS:WBStartup`) i stället för från Shell, så att tooltypes provas.

## Nollmodem

Flerspelarmenyns "Null Modem" kör spelets IPX-nätverksspel över serieporten
(`common/amiga_serial.cpp`). Båda maskinerna måste ha samma hastighet. Inställningar
som argument i Shell eller tooltypes i ikonen:

```
CONQUER BAUD=38400 SERIALDEVICE=serial.device SERIALUNIT=0 RTSCTS
```

Standard är 38400 baud, `serial.device` enhet 0 och ingen handskakning. `RTSCTS` slår på
hårdvaruhandskakning och kräver en kabel med RTS och CTS korskopplade. `debug.log` skriver
port, hastighet och vid stängning antal skickade, mottagna och trasiga ramar.

Två maskiner i FS-UAE med en virtuell kabel:

```bash
cd tools && npx tsx src/uae-nullmodem.ts --dump
```

FS-UAE kan bara lyssna på TCP för serieporten, så maskin A lyssnar på 6001, B på 6002, och
skriptet kopplar ihop dem (`tools/src/cable.ts`). `--dump` skriver ut varje ram med längd och CRC-kontroll. Övriga
argument går till `uae-game.ts` för båda, t.ex. `--arg BAUD=19200`.

### Två spel mot varandra utan fönster

`tools/nullmodem-test.sh` kör två Mac-byggen mot varandra över en nollmodemkabel på TCP och
kontrollerar att de håller takten (`amiga/NOLLMODEM.md` avsnitt 5). Verktygen för att spela
mot originalet i DOSBox finns på branchen `nullmodem-dos`.

## Visningsläge: PAL eller NTSC

DOS-spelet kan visas på två sätt:

- **PAL 320×256** (standard): kartan använder alla 256 raderna, drygt två rutor mer än i
  original-DOS, och sidopanelen sträcker sig till sex byggrutor per kolumn. Menyerna,
  poängskärm, kartval och andra helskärmsbilder är 320×200 och visas centrerade med 28
  svarta rader upptill och nedtill. Visningsfönstret är alltid 256 rader. (Att krympa det
  till 200 rader för att spara bitplans-DMA provades men togs bort: det krävde att
  Intuitions viewport ändrades bakom dess rygg, och Intuition ställde tillbaka skärmens
  storlek när den byggde om visningen.)
  Pixlarna blir nästan kvadratiska, alltså cirka 20 %
  plattare än på en 4:3-skärm med original-DOS.
- **NTSC 320×200**: originalbilden, 60 Hz. Ger originalets proportioner på skärmar som
  sträcker NTSC:s 200 rader över hela höjden; många skalare och scandoublers gör inte det.

Valet görs med ett argument i Shell eller en tooltype i ikonen:

```
CONQUER PAL
CONQUER NTSC
```

I ikonen (`CONQUER.info`, som paketet skapar): `DISPLAY=PAL` eller `DISPLAY=NTSC` (även
bara `PAL` eller `NTSC`). Paketets ikon har `DISPLAY=PAL` och `(DISPLAY=NTSC)` som
avstängt alternativ. En projektikon som startar spelet kan också ha tooltypen, och den
vinner då över programmets. `debug.log` skriver vilket läge som valts.

Ikonens bild läses av `amiga-package.ts` från `ref/icon/conquer-icon.png` (gitignorerad, ingår
inte i repot): en PNG med palett i Workbench 3.x:s fyra färger (grå 170,170,170, svart, vit,
blå 102,136,187), valfri storlek (den nuvarande är 200×100). En genomskinlig färg blir den
grå bakgrunden, och andra färger ger fel. Saknas filen ritas ett litet "C&C".

Tekniskt: `ScreenHeight` blir 256 i PAL. `AMIGA_GAME_VIEW` (externs.h) växlar
skärmvisningen: hela bilden när ett uppdrag har startat (slutet av `Start_Scenario`), bara
de 200 översta raderna centrerade i menyerna (`Select_Game`), poängskärmen och kartvalet.
Musens y-koordinat förskjuts på samma sätt. Dialoger som centreras efter skärmhöjden
(ladda/spara, meddelanderutan, alternativ, ljud, bild och spelinställningar) använder
`DIALOG_SCREEN_H()` (externs.h), som är den visade höjden: 200 rader i menyerna och 256 i
spelet. Annars hamnade t.ex. laddningsdialogen i huvudmenyn 28 rader för lågt och klipptes.
Dialoger med fasta koordinater för 200 rader hamnar fortfarande något ovanför mitten i spelet.

Utan uppdragets genomgångsvideo öppnas uppdragsbeskrivningen (samma dialog som
"Mission briefing" i alternativmenyn) när ett nytt uppdrag har startat och kartan visas.
Den visas inte vid omstart eller laddat spel. Vid `AMIGA_START` visas den bara med
`AMIGA_BRIEFING=1`. `debug.log` har rader "Scenario load: …" med tid för varje steg i
laddningen av ett uppdrag.

Loggar i `build-m68k/uae/boot`:

- `debug.log`: spelets logg (`AMIGA_LOG`).
- `trace.log`: spårrader från `Amiga_Trace` (`common/amiga_trace.h`), skrivna direkt
  med dos.library. Fungerar även före `main` och när resten av programmet hänger.

Felsökningsflaggor (`AMIGA_START`, `AMIGA_SIDEBAR` med flera) sätts med `--env NAME=VALUE`.
`AMIGA_START=1` startar GDI-uppdrag 1; `AMIGA_SIDE=nod` ger Nod och `AMIGA_MISSION=<n>`
uppdrag n (variant A, öst).

**Nods uppdrag.** DOS-utgåvans `GENERAL.MIX` finns på båda skivorna med olika innehåll:
GDI-skivans har GDI-uppdragen (`SCG*`), Nod-skivans Nod-uppdragen från 2 och framåt (`SCB*`);
uppdrag 1 för båda sidor finns i båda. Spelet läser GDI-skivans bredvid spelet och
Nod-skivans som `disk2/general.mix` (registrerad efter, så gemensamma filer tas från
GDI-skivans). Provat i FS-UAE: Nod-uppdrag 2 laddas och startar (`AMIGA_MISSION=2`).
`AMIGA_LOADING_DELAY=<ms>` håller kvar varje steg i laddningsrutan, så att den går att se.
`AMIGA_DUMP=PROGDIR:frame.raw` sparar den visade bilden en gång, vid bildruta
`AMIGA_DUMP_FRAME` (300 om inget anges): bredd och höjd (16 bitar LE), raderna, sedan
paletten på 768 byte. Bredvid läggs `<namn>.planes` i samma format, läst tillbaka ur
bitplanen, för att kontrollera C2P:n. `AMIGA_DUMP_EVERY=<n>` sparar i stället en serie,
`<namn>.<bildruta>` var n:te bildruta. `AMIGA_UNSHROUD=1` ritar hela kartan utan skugga. `AMIGA_WIN=<bildruta>` vinner uppdraget vid
den bildrutan, för att nå poängskärmen.
Raderna i `debug.log` har tidsstämplar i sekunder från första raden; filen töms högst en
gång per sekund (alltid vid varningar och fel).
På Amigan läses de med dos.library `GetVar` (`common/amiga_env.c`). libnix egen
`getenv` läser inte `ENV:`. Varje variabel läses en gång.

## Tidsmätning

Var femte sekund skriver spelet en rapport i `debug.log` (`common/amiga_stats.h`).
Den visar speltick och visade bildrutor per sekund, och för varje mätt del dess andel av
tiden och medeltiden per anrop:

- `input`, `render` och `logic` i huvudloopen (`Map.Input`, `Map.Render`, `Logic.AI`)
- `sync`: väntan på nästa speltick, med bildrutor som visas under tiden
- `show` och `c2p`: en bildruta till skärmen, och C2P-delen av den
- `sleep`: sömn i `Frame_Limiter`

Tiden mäts med E-klockan (timer.device `ReadEClock`).

## Köra på en riktig Amiga

```bash
cd tools && npx tsx src/amiga-package.ts
```

Skriptet lägger `build-m68k/package/CONQUER` med spelet, en `CONQUER.INI` (data i
`PROGDIR:`), spelarnas läsmig på engelska (`ReadMe.txt`, från `amiga/ReadMe.txt`)
och MIX-filerna ur DOS-datan med ljud och musik, cirka 60 MB, Nod-skivans `GENERAL.MIX` i
`disk2/` (Nods uppdrag från 2 och framåt, se nedan), plus filmerna i `disk1/` och
`disk2/` (cirka 830 MB) om de finns i `data-dos/` (`--no-movies` utelämnar dem). Andra språk
är inte med (`--all` tar med allt). Kopiera katalogen till Amigan och starta `CONQUER` från Shell.
Programmet heter `CONQUER` som originalets `CONQUER.EXE` (bygget i `build-m68k` heter
fortfarande `vanillatd`, Vanilla Conquers namn; paketeringen döper om det).
Programmet sätter själv en stack på 1 MB (libnix `__stack`), så `Stack` behövs inte.
Det kör med prioritet 19, över alla vanliga processer men under input.device (20): spelet
sover inte när det ligger efter, och över 20 skulle mus och tangentbord sluta svara.
`AMIGA_PRI=<n>` ändrar värdet. Den gamla prioriteten återställs när spelet avslutas.
Klockor och väntan går via timer.device (E-klockan och `UNIT_MICROHZ`): libnix `usleep` och
`std::chrono` rör sig bara i steg på 20 ms. Spelets 60 Hz-timer räknas exakt (`tid × 60 / 1000`;
Vanilla Conquers `1000 / 60` = 16 ms ger 62,5 Hz), så normal hastighet är 15 tick/s som i DOS.
Mellan tick sover huvudtasken i `Wait()` (`Sync_Delay` i `conquer.cpp`, `Amiga_Sync_Wait`):
en VERTB-avbrottsserver signalerar varje vertikalsläckning, och då läses input, kartan ritas
och bilden visas; en timer.device-förfrågan signalerar när nästa tick ska börja. Logiken körs
kvar i huvudtasken. Menyer och dialoger visar sina bilder vid vertikalsläckningen. Ingen väntan räknas i
millisekunder, och `FrameLimit` i `CONQUER.INI` används inte på Amiga. En bild där inget ändrats
(ytan inte låst eller skriven, pekare och mätare oförändrade) hoppar över C2P, som annars
jämför hela bilden (~5,5 ms på A1200); `debug.log` räknar dem som `skip`. Väntloopen ritar bara om
kartan (`Map.Render`) efter input, musrörelse eller när vyn rullat: enheterna flyttas bara i
tick, och då ritas kartan ändå.

Krav: AGA, 68060 med FPU och 68060.library installerat (vanligt med Blizzard 1260),
AmigaOS 3.x och ungefär 32 MB fast RAM. På FS-UAE:s A1200 med Blizzard 1260 och 32 MB går
spelet till val-av-sida-skärmen. Hastigheten på riktig hårdvara är inte mätt.

## Skärm och input

Huvudloopen, tickarna, VBlank och vad som händer över tid beskrivs i
[HUVUDLOOP.md](HUVUDLOOP.md), med en tidslinje.

`common/amiga_screen.c` öppnar en Lores-skärm med 8 bitplan,
PAL 320×256 eller NTSC 320×200, och ett kantlöst fönster
för mus och tangentbord. Pekaren flyttas till skärmens mitt när den öppnas (input.device):
annars står den kvar i ett hörn och spelet rullar kartan dit. Går PAL eller NTSC inte att
öppna (oftast saknas monitorn i `DEVS:Monitors`) används standardmonitorn, och `debug.log` får en
varning med felkoden från OpenScreen.
Tangenterna översätts med amerikansk layout; `To_ASCII` räknar fram tecknet direkt ur
SDL 1.2-symbolen (`sdl_keymap.h` gäller SDL2:s scankoder och passar inte). `video_amiga.cpp` håller spelets sidor som
chunky-buffertar i fast RAM. Varje bildruta konverteras den synliga sidan till bitplan med C2P direkt i chipminnet. Bara 32-pixelsgrupper som
ändrats sedan förra bildrutan konverteras (en kopia av bilden ligger i fast RAM), eftersom
skrivningarna till chipminnet är det som kostar. Muspekaren ritas av
programmet i sidan före konverteringen och tas bort efteråt.

Konverteringen görs som standard av Mikael Kalms `c2p_rect` (`common/kalmsc2p`,
public domain, från kalms-c2p). Den gör samma merge-steg som C-versionen men sprider
skrivningarna till chipminnet mellan beräkningarna, så att 68060:n räknar medan chipbussen
tar emot. Rutinen är ändrad så att den läser argumenten från stacken och anropas som en
vanlig C-funktion. Först jämförs varje rad mot kopian och ger en mask över ändrade grupper.
Rader med samma mask slås ihop till rektanglar, och varje sammanhängande rad av grupper i
dem blir ett anrop. Rutinen kräver att bitplanen ligger efter varandra med samma avstånd.
Det kontrolleras när skärmen öppnas, och annars används C-versionen.
`debug.log` skriver `C2P: ...` med den valda varianten.

När kartan rullar flyttar spelet kartbilden i sin chunky-sida och ritar bara de nya
kanterna. Samma flytt görs då med blittern och i kopian med `memmove`
(`Amiga_Screen_Scroll`), så att C2P:n bara ser kanterna som ändrade.

Skärmen har två bitmappar (Intuitions `ScreenBuffer`, delade med sidväljaren). Blittern
kopierar den visade bitmappen, förskjuten, till den dolda. C2P:n ritar resten där, och
bitmappen visas med `ChangeScreenBuffer` från nästa VBlank. Sedan ritas allt i den tills
kartan rullar igen. Den visade bilden ändras alltså aldrig av blittern, vilket gav flimmer
när kartan flyttades på plats. Innan blittern skriver i den gamla bitmappen väntar
processorn på Intuitions besked att den inte längre visas (`dbi_SafeMessage`).

De 8 bitplanen ligger efter varandra och flyttas med en enda blittning, som en bild 8
skärmar hög (AGA:s `BLTSIZV`/`BLTSIZH`). Processorn startar den och fortsätter. C2P:n
jämför mot kopian medan den går och väntar in den först innan den skriver.

Bara kartkolumnerna som C2P:n inte ändå konverterar blittas. Det som konverteras om från
chunky är:
- raderna utanför de flyttade (flikraden, de nya kantraderna);
- de nya kolumnerna, avrundade till 32-pixelsgrupper.

Vid skift börjar blittningen ett ord inne i kantgrupperna, eftersom första ordet per rad får
skräpbitar. Det blir stigande blittning vid flytt åt höger och fallande vid flytt åt vänster.

Grupperna utanför kartan (sidopanelen) skriver C2P:n i båda bitmapparna, så de aldrig
behöver kopieras. Medan en rullad bild väntar på att visas får en grupp som ligger delvis på
kartan bara sina ord utanför kartan i den visade bitmappen. Efter en helkonvertering,
laddningsrutan eller sidväljaren skiljer bitmapparna sig, och nästa rullning konverterar
de grupperna i hela höjden.

En kedja med en blittning per bitplan från `QBlit`-avbrottet gav ibland fel bitplan i
FS-UAE och används inte. `debug.log` skriver var hundrade flytt `Scroll blits N, not moved N,
CPU waited N us for the blitter and N us for the buffer swap`.

- `AMIGA_SCROLL_BLIT=0` stänger av blitterflytten, för jämförelse. `AMIGA_DBUF_OFF=1` tar
  bort den andra bitmappen (då blir det varken blitterflytt eller dubbelbuffrad sidväljare).

- `AMIGA_C2P=c` väljer C-versionen, för jämförelse.
- `AMIGA_C2P_BENCH=1` konverterar en slumpbild över hela skärmen 20 gånger med varje
  variant när skärmen öppnas, loggar tiden per skärm och kontrollerar att bitplanen blir
  identiska. UAE:s tider säger inget om chipbussen; mät på riktig hårdvara.
- `AMIGA_FPS=1`, eller tangenten Help (End i FS-UAE), visar en mätare nere till vänster:
  `NOW` är tiden sedan förra bildrutan som ändrade skärmen, `PEAK` den längsta bildrutan
  de senaste `AMIGA_FPS_WINDOW` ms (standard 2000), båda i tiondels ms. Bildrutor där bara
  mätaren själv ändrades räknas inte. Den ritas i chunky som pekaren, så bara dess några
  32-pixelgrupper konverteras.

Bruset på skärmen där man väljer sida (`CHOOSE.WSA`, 30 bildrutor på 320×156) ändrar
nästan varje pixel i varje bildruta. Originalet läste animationen från `TRANSIT.MIX` på
disk, med fyra sökningar och cirka 52 kB per bildruta. På Amiga läses hela filen in på en
gång, och alla bildrutor avkodas och konverteras till planar i fast-RAM när skärmen
öppnas (cirka 3 MB, ~240 ms i UAE).

Skärmen visas sedan helt utan den vanliga C2P:n (`Amiga_Side_*` i `amiga_screen.c`):
- **Dubbelbuffring:** Intuition allokerar en andra bitplansbuffert (`AllocScreenBuffer`).
  Varje brusbild kopieras rakt in i den dolda bufferten, som byts in med
  `ChangeScreenBuffer`. En ny bild var tredje VBlank: 16,7 bilder/s i PAL (originalet
  väntar 3 tick à 1/60 s, alltså 20 bilder/s; NTSC ger 20).
- **Texten** under bruset (rad 180–199) ritas som i originalet i chunky; de 32 pixel
  breda kolumner som ändrats konverteras med `c2p_rect` till båda buffrarna.
- **Pekaren** är två sammankopplade spritepar (sprite 2+3 och 4+5, 32 pixel brett, 15
  färger) som VBlank-servern flyttar till musens position, 50 gånger per sekund. Färgerna
  ligger i en av paletternas 16-färgsbanker (`VideoControl` med `VTAG_SPODD_BASE_SET`):
  den bank som bruset använder minst väljs när bildrutorna laddas, och brusets pixlar i
  den flyttas till närmaste annan färg (i UAE bank 15, 6 148 av 1,5 miljoner pixlar).
  Bankens register får pekarens färger; efteråt läggs spelets palett tillbaka.

`debug.log` skriver vald bank, `double buffer on` och bildtakten (`Side selection: ...`).
`AMIGA_SIDE_DBUF_OFF=1` ger den gamla vägen (bildrutorna in i bitplanen med
`Amiga_Screen_Put_Planar`, pekaren i mjukvara), `AMIGA_SIDE_SPRITE_OFF=1` dubbelbuffring
utan spritepekare (pekaren syns då inte), och `AMIGA_SIDE_PLANAR_OFF=1` avkodar WSA-filen
för varje bildruta som förut, men från minnet.

`wwkeyboard_amiga.cpp` översätter Amigans råa tangentkoder till spelets.

## Ljud

`common/soundio_amiga.cpp` är ljuddrivaren för Vanilla Conquers `soundio_common.cpp`.
Spelet avkodar ljuden i block och köar dem per ljudspår (högst fem samtidigt). Drivaren
blandar dem i mjukvara till en monoström och spelar den som 14 bitar på alla fyra
Paula-kanaler: kanal 0 och 1 med de höga 8 bitarna på volym 64, kanal 3 och 2 med de låga
6 bitarna på volym 1. Kanalerna allokeras via audio.device och styrs sedan direkt. Tre
buffertar à 1024 sampel i chipminnet roterar; blandningen sker i avbrottet för kanal 0.
Perioden är 161 (PAL, 22 030 Hz) eller 162 (NTSC, 22 096 Hz), och alla ljud är 22 050 Hz,
så inget räknas om. Musiken strömmas från `scores.mix` som i PC-versionen.

IMA ADPCM avkodas av adpcm-68k (`common/adpcm68k`, MIT, Mikael Kalms), ändrad till
Westwoods halvbytesordning, och så att alla ingångar läser argumenten från stacken och
anropas som vanliga C-funktioner (`adpcm68k/ADPCMDecoder68000.h`). Den assembleras med vasm
(`vasmm68k_mot` i verktygskedjan).
Resultatet är bitexakt mot C-avkodaren (`AMIGA_ADPCM_CHECK`, 2 500 block i UAE).
WS-SND1 (tio 8-bitarseffekter) avkodas av den befintliga C-koden.

Flaggor: `AMIGA_SOUND=0` stänger av ljudet, `AMIGA_SOUND_STATS=1` loggar buffertar per
sekund, antal samtidiga ljud, toppnivå och klippta sampel var femte sekund,
`AMIGA_ADPCM_CHECK=1` avkodar varje block även med C-koden och jämför.

Felsökning av sparade spel: `AMIGA_SAVE=<bildruta>` sparar till plats 1 i ett uppdrag,
listar sparfilerna som laddningsdialogen gör och laddar plats 1 igen, och loggar varje steg.
Sparfilerna heter `savegame.NNN` och ligger bredvid spelet (`PROGDIR:`).

## Videor

DOS-skivornas filmer ligger i `disk1/MOVIES.MIX` (GDI, 64 filmer, 425 MB) och
`disk2/MOVIES.MIX` (Nod, 60 filmer, 409 MB, 21 av dem samma som på skiva 1) bredvid spelet,
lokalt i `data-dos/disk1/` och `data-dos/disk2/` (utplockade ur ISO:erna, se
`amiga/ORIGINAL-FILES.md`). `init.cpp` registrerar båda arkiven om de finns, så varje film
hittas på den skiva som har den, utan skivbyte. En film som saknas hoppas över:
`Play_Movie` frågar först `Amiga_Movie_Available`, så skärmen tonas inte ens ner.

Filmerna är 320×156 (en 320×200) i 15 bilder/s med 22 050 Hz IMA ADPCM-ljud (en i stereo,
mixas ner), i snitt 147 KB/s och högst 183 KB/s från disken. Westwoods spelare
(`vqaloader`, `vqadrawer`, `vqatask`) läser i förväg till en kö på 6 bilder
(`NumFrameBufs`), och bilden ritas 1:1 i `SysMemPage`. Ändringar för Amigan:

- **Kön håller avkodade bilder**: varje köplats har en egen bild (320×156, ca 49 KB, 6
  platser ≈ 300 KB fast RAM). Läsaren avkodar bilden (codebook, pekare, `UnVQ`) direkt när
  den lästs in (`VQA_DecodeFrame` i `vqadrawer.cpp`), så en bild som är dyr att avkoda tas
  upp av kön precis som en långsam diskläsning. Ritsteget gör bara palett, C2P och
  buffertbyte. `debug.log`: "Video decoding: n frames, x ms per frame" (de första ~6 bilderna
  läses redan i `VQA_Open` och räknas inte). I FS-UAE ca 1 ms per bild, på A1200 7 ms.
- **Egen C2P för video** (`Amiga_Video_*` i `amiga_screen.c`): filmens rader (156 av 200)
  går med Kalms helskärmsrutin `c2p1x1_8_c5_040` (`common/kalmsc2p`, public domain, för
  040/060, ändrad till stackargument) direkt från köns avkodade bild till den dolda bitmappen,
  som visas från nästa vertical blank (ChangeScreenBuffer, som sidvalet). Ingen jämförelse
  med förra bilden, ingen kopia till `SeenBuff`, ingen pekare. Den vanliga visningen står
  still under filmen; efteråt får `SeenBuff` sista bilden. Kräver 320 bredd, bitplan efter
  varandra utan radutfyllnad och två bitmappar, annars går bilderna den vanliga vägen.
  `AMIGA_VIDEO_C2P_OFF=1` stänger av den. `debug.log`: "Video C2P: n frames, x ms C2P and
  y ms waiting for the bitmap per frame". I FS-UAE 1,6–1,8 ms per bild, på A1200 12–16 ms.

- **Ljudet** (`vqaaudio_amiga.cpp`): ljudet ur kön flyttas i block om 1024 sampel till ett
  eget spår i Paula-mixern med upp till 48 block (`Amiga_Sound_Set_Queue`), så det spelas
  vidare i ljudavbrottet medan spelaren läser från disken. Videons klocka är antalet sampel
  som mixats från spåret, minus mixerns fördröjning (1,5 buffert). Tar kön slut stannar
  klockan med ljudet, och bilderna väntar i stället för att glida isär. Utan ljud
  (`AMIGA_SOUND=0`) går klockan på en 60 Hz-timer.
- **Överhoppning:** `VQACFGF_NOSKIP` är avslaget, så bilder hoppas över om de kommer efter
  ljudet.
- **Laddningsrutan:** logofilmen spelas medan spelet laddar, och så länge laddningsrutan
  visas går inga bildrutor till skärmen (svart bild, men ljud). Visades rutan igen efter
  filmen blev menyn svart: rutans palett låg kvar. När filmarkiven finns slås rutan därför
  av helt när de registreras (`Amiga_Loading_Off`); stegen loggas fortfarande.
- **Slutet av filmen:** `VQA_Play` slutade när läsningen nådde filslutet och tappade
  bilderna i kön. På Amigan ritas de först.
- **Loggen:** efter varje film skriver `debug.log` "Video X.VQA: n frames, n drawn,
  n skipped, t ms", och varje gång bilder hoppas över "Video: skipped n frames (a-b),
  wanted frame c at t/60 s" (`vqadrawer.cpp`).

Logofilmen spelas vid varje start och introt vid första starten (paketet skriver
`PlayIntro=yes` när filmerna är med; spelet skriver själv tillbaka `no`). `uae-game.ts`
skriver `PlayIntro=no`. Vid `AMIGA_START` spelas filmerna bara med `AMIGA_VIDEO=1`.
Provat i FS-UAE: LOGO 418 av 418 bilder på 27,9 s, LANDING 156 av 156, ingen överhoppad;
bilderna är rätt.

**A1200** (2026-12-16, Blizzard 1260, data på SD-kort, `build-m68k/a1200-logs/run-video1`):
LOGO, sidvalets genomgång och LANDING i 14,8 bilder/s utan överhoppade bilder (avbrutna med
Esc). Avkodning 6,8–7,5 ms och C2P 12,3–15,7 ms per bild (cirka 50 KB till chip-RAM, ungefär
4 MB/s), väntan på bitmappen under 0,1 ms: cirka 20 av 67 ms per bild. Ljudet lät bra
(användarens omdöme).
