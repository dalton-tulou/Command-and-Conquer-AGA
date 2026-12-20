# C&C (Tiberian Dawn) för AGA-Amiga – plan

Mål: Amiga 1200, Blizzard 1260 (68060/50 MHz), 32 MB fast RAM, AGA, Lores 320×256 (PAL) eller 320×200 (NTSC) i 256 färger.
Bara själva spelet: kampanj och skirmish, med DOS-skivornas VQA-filmer om de finns. Ingen multiplayer, ingen kartredigerare.

## Beslut

- **Spår (beslutat 2026-12-10): DOS-versionen i 320×200.** Vanilla Conquers DOS-läge med
  datan från C&C DOS ENG v1.22 (`data-dos/`, se `amiga/ORIGINAL-FILES.md`). Skälet: på
  A1200 tog Map.Render 60–130 ms per tick i hires och spelet gick i 6–11 ticks/s; 320×200
  ritar ungefär en fjärdedel av ytan. Hires-spåret (640×512, B2) ligger sedan 2026-12-20 på
  branchen `hires` som möjlig senare väg (se "Hires-spåret" nedan).
- **Kodbas:** Vanilla Conquer (TD-delen), GPLv3. Programmet på Amigan heter `CONQUER`
  (som originalets `CONQUER.EXE`, döpt 2026-12-11); bygget heter fortfarande `vanillatd`.
  Speldata följer inte med – användaren hämtar freeware-versionens MIX-filer själv.
- **Verktygskedja:** bebbo amiga-gcc (`-m68060 -O2`, libnix), vasm för C2P och heta rutiner.
  Byggs på Mac via Docker. Prestanda mäts bara på riktig hårdvara.
- **Verktyg:** skrivs i TypeScript/Node.
- **Sidopanel:** 6 synliga ikonrader i stället för 4; i PAL 320×256 sträcker den sig ner
  över de extra raderna.
- **Muspekare:** AGA-hårdvarusprite.
- **Ljud (reviderat 2026-12-10):** allt blandas i mjukvara till en monoström i 22 kHz och
  spelas som 14 bitar på Paula (alla fyra kanaler: hög/låg byte på båda sidor). Ingen
  omkodning i förväg och ingen omsampling: musik, tal och effekter i DOS-datan är 22 050 Hz
  mono IMA ADPCM (`.AUD`, komp. 99), utom tio 8-bitars WS-SND1-effekter (22 050 Hz) och fyra
  effekter i 22 222 Hz (0,8 %, spelas som de är eller räknas om vid laddning). Spelet ändrar
  aldrig tonhöjd; panorering används bara för ljud utanför bild (och ignoreras av Vanilla
  Conquers mixer). Paula: period 161 (PAL, 22 030 Hz) eller 162 (NTSC, 22 096 Hz).
  Musiken (`SCORES.MIX`, 23 låtar, 58 min, 39 MB, ännu inte utplockad ur ISO:n) strömmas
  som i PC-versionen: 16 buffertar à 8 KB packad data, ~12 s.
  **Avkodare: adpcm-68k** (https://github.com/Kalmalyzer/adpcm-68k, MIT, Mikael Kalms),
  `Decode68k/ADPCMDecoder68000.s` med tillstånd mellan anropen (`_16Bit_Init`/`_16Bit_Decode`).
  Skillnader mot Westwoods format: adpcm-68k tar hög halvbyte först, Westwood låg först
  (`soscodec.cpp`) — byt ordning i avkodaren; Westwood-filerna har block med 8 byte huvud
  (packad/uppackad storlek, `0x0000DEAF`) och tillståndet fortsätter över blocken. Källan är
  Devpac-syntax: vasmm68k_mot finns i verktygskedjan. MIT-notisen ska följa med.
- **Endian:** headers och offsettabeller skrivs om till big-endian av TS-verktyget;
  LCW-data lämnas orörda. Sparfiler får eget format.

## Prestandabudget (uppskattning)

- Helskärms-C2P: ~20–30 ms (chip-RAM-bussen). Därför bara ändrade områden.
- Mål: 15–20 fps i tunga uppdrag; spellogiken går i 15 tick/s.

## Faser

1. **Förstudie / Mac-prototyp:** Vanilla Conquer i 640×512 med radhalvering och palett-LUT
   (hires-spåret, branchen `hires`).
2. **Go/no-go på hårdvara:** verktygskedja, "hello AGA", C2P med LUT (hel och partiell),
   tidtagning av ett logik-tick.
3. **Assetpipeline och endian:** TS-konverterare och lastare.
4. **Första start på Amiga:** karta, enheter, scrollning, utan ljud.
5. **Spelbart:** input, sidopanel, menyer utan VQA, kampanj och skirmish.
6. **Ljud.**
7. **Optimering:** profilering, heta loopar i assembler.
8. **Finputs och release:** installer, dokumentation, ev. omritade typsnitt.

## Öppet

- **Rullning med blittern** (2026-12-11, lönar sig på A1200; dubbelbuffrad sedan 2026-12-14, inget flimmer):
  kartbilden flyttas i bitplanen med en blittning (alla 8 planen som en hög bild) och i
  C2P-kopian med `memmove`. En kedja med en blittning per plan via `QBlit` gav ibland fel
  plan i FS-UAE och ersattes. I FS-UAE var den en förlust (`c2p` 15,4 mot 2,6 ms; UAE:s
  68060-C2P är orealistiskt snabb).
  A1200, GDI 1, `AMIGA_UNSHROUD`, `AMIGA_AUTOSCROLL=40`, 5-sekundersfönster (2026-12-12):

  | | ändrad yta | `c2p` per bild | bilder/s | tick/s | `render` per tick |
  |---|---|---|---|---|---|
  | utan blitter (run22) | 49–97 % | 24–28 ms | 12–30 | 12,5–14,7 | 20–31 ms |
  | med blitter (run23) | 2–9 % (23 % ett fönster) | 7–13 ms | 30–43 | 14,9 i de flesta | 17–38 ms |
  | med blitter till dold buffert (run24, 2026-12-14) | 2,5–5,2 % | 7–10 ms | 28–39 | 14,1–15,1 | 23–34 ms |

  Processorn väntade 0,43 ms per flytt i snitt (258 ms på 600 flyttar): blittningen hinner
  nästan alltid klart under resten av `Map.Render`. `render` blev några ms längre med
  blittern (orsaken inte undersökt; Blizzards fast-RAM delar inte buss med blittern).
  Men den flyttar bitplanen som visas, och på A1200:an syns det som konstigt flimmer
  (bilden halvt flyttad under strålen, kanter och pekare rättas först i C2P:n). 
  **Byt buffert bara vid blittning (byggt 2026-12-13, fungerar på A1200 2026-12-14):**
  - Blittern kopierar den visade bitmappen förskjuten till den dolda. C2P:n ritar resten där
    och byter med `ChangeScreenBuffer`, och sedan stannar ritningen där.
  - Innan blittern skriver väntar processorn på `dbi_SafeMessage`.
  - Sidopanelens grupper skrivs i båda bitmapparna. Delvis täckta grupper får bara orden
    utanför kartan i den visade bitmappen.
  - Blittningen hoppar över kantgrupperna som C2P:n ändå konverterar.
  - C2P:ns jämförelse går medan blittern arbetar.
  - Sidväljaren använder samma två bitmappar.

  I FS-UAE: 123 dumpade bilder, 0 avvikelser mot bitplanen, 1800 flyttar och inga
  bortfallna.
  **A1200 (run24, 2026-12-14):** 800 flyttar och inga bortfallna; spelet avslutades utan fel.
  - Väntan på blittern: 34,5 ms totalt, alltså 0,04 ms per flytt. Det är en tiondel av
    run23, tack vare den smalare blittningen och att jämförelsen går under tiden.
  - Väntan på bytet: 427 ms totalt, i snitt 0,5 ms per flytt. Väntan är ojämn: mellan
    100 och 200 flyttar blev det 122 ms. Den uppstår när nästa flytt startar innan VBlanken
    efter förra bytet har passerat. Kan tas bort med att låta VBlank-avbrottet starta
    blittningen (se HUVUDLOOP.md).
  - Flimret är borta (bekräftat av användaren på A1200:an).
  - Kostnad: rullningsbilden visas upp till 20 ms senare, och det går åt 80 KB chipminne till.
- **Svårighetsdialogens knappar** (rättat 2026-12-11): OK och Cancel hade fast bredd 30
  pixlar, och "CANCEL" fick inte plats i knapptypsnittet vid 320×200 (Vanilla Conquers
  `Fetch_Difficulty` i `special.cpp`). Nu breddas båda knapparna till den bredare texten;
  OK behåller sin högerkant. Provat i UAE.
- **Muspekaren som hårdvarusprite** (pausat 2026-12-10, ska tas upp igen). Pekaren ritas
  i dag i mjukvara när spelet visar en bild, så den rör sig i spelets takt. Pekarna i
  `MOUSE.SHP` är upp till 25×24 pixlar och har 3–32 färger per form (144 av 175 har högst
  15). Att låna spelets egna färgregister via spritebankerna gav för stora färgfel. Plan:
  kasta om paletten när grafiken läses in så att ett block på 16 register blir ledigt, och
  använd två sammankopplade sprites med 15 färger per form, hämtade ur spelets aktuella
  palett. Fasta färgindex i koden måste följa med, och menyerna behöver troligen
  mjukvarupekaren som reserv. `AMIGA_CURSOR_LOG=1` loggar storlek och färger för alla former.

  **Mätt 2026-12-14** (DOS-data; verktyg `npm run palette-banks` → `tools/out/palettbanker.html`):
  - **Den fasta delen av paletten:** 159 färger är lika i alla tre terrängerna: 0–47,
    112–170, 173–223 och 255.
  - **Pekarnas färger:** tillsammans 84 färgnummer, varav 82 i den fasta delen. Alla utom
    171–172 är fasta.
    - Rullpilarna (bild 1–8) har 23 färger och är nästan bara grå.
    - Med den vanliga pilen och välj blir det 25 färger. Pekarna delar många färger, så
      de kan inte fördelas på egna 16-block utan kopior.
  - **Bank 12 (192–207):** en ren grå skala (192–199: 54…6) och en blågrå skala (200–207),
    helt fast och olåst. Ingen bank har svart, vitt och grått samtidigt, utom bank 0, som
    är spelets kodfärger.
  - **Lager av sprites utan omordning:** AGA har en bank för jämna och en för udda sprites.
    - Ett kopplat par ger 15 färger (plats 1–15) ur en bank.
    - En ensam sprite ger 3 färger på fasta platser: par p får 4p+1…4p+3.
    - Med befintlig palett blir bara gå in, radarpekaren, jonkanon, atombomb och flyganfall
      exakta. Färgpekarna (sälj, reparera, spärrade pilar och andra) får fel på 9–44 av 63.
  - **Gråskalepekarna** (normal pil, rullpilar, välj och radarpekaren; reparera nästan)
    räcker med färre nivåer. Det testades med ritade jämförelser:
    - **5 nivåer, 3 sprites:** svart 12, 13 (21), 195 (33), 193 (47) och vit 15. Kopplat par
      i bank 0 på sprite 2–7, och ensam sprite 0/1 i bank 12.
    - **A, 5 sprites (valt förslag):** kopplat par i bank 0 (svart, 21, 42, vit) plus ensamma
      i bank 12 (47, 40, 33, 20, 13, 6 och blågrå). Det saknas ljusgrått mellan 47 och 63.
    - **B, 3 sprites:** kopplat par i bank 12 plus ensam i bank 0. Ljusgrått 55 finns, men
      svart blir 5–6.
    - **Svart och ljusgrått samtidigt** kräver en enda flyttning: ett ljusgrått (192 eller
      200) byter plats med en nåbar plats (199 eller 207).
  - **Plan:** gråskalepekarna blir sprites (A, eller B med en flyttning), och färgpekarna
    stannar i mjukvara.
  - **Att kontrollera på hårdvaran:** vilken bank ett kopplat par tar sina färger från
    (jämn eller udda), och 32 pixlar breda sprites (FMODE).

- **DOS-spåret i UAE** (2026-12-10). Testversion i 320×200 på NTSC Lores (`$00011000`),
  1:1 utan B2: `amiga-package.ts` och `uae-game.ts`
  (Win95-datan med `--hires` finns kvar på branchen `hires`). Meny, sidväljare och
  första GDI-uppdraget visas rätt. Kartan var först svart: UAE fångar inte musen, så
  pekaren stod i (0,0) och spelet kantrullade in i skuggan. Pekaren centreras nu när
  skärmen öppnas. Uppritningsfel vid rullning nedåt: Amiga-ytans `Blt` kopierade raderna
  uppifrån även när källa och mål överlappar i samma sida (hires gick via B2-vägen, som
  redan kopierar baklänges). Rättat; C2P:n kontrollerad mot bitplanen och felfri.
  Första A1200-provet (2026-12-10): spelar bra. Rättat efteråt: namnet på topplistan gav
  slumptecken (`To_ASCII` slog upp SDL 1.2-symboler i SDL2:s scankodstabell), och texten
  på poängskärmen var grå med ljusgrön kontur. DOS-läget använder nu DOS-datans
  `SCOREFNT.FNT` (som originalet) med färgerna flyttade 2,4,6,8,14 → 1–5, så att Win95-
  paletterna på poäng-, sidvals- och kartvalsskärmen färgar bokstäverna. Skärmen öppnades i
  PAL trots NTSC-stöd: troligen saknas NTSC i `DEVS:Monitors`, loggen säger nu varför.
  A1200-loggen (`build-m68k/a1200-logs/run6-dos`): skärmen öppnades i NTSC Lores
  (`$00011000`), FMODE $0003. I uppdraget 11,5–12,5 ticks/s, Map.Render 3–8 ms och C2P
  5–6 ms per bildruta (hires: 6–11 ticks/s, Map.Render 60–130 ms).
  FMODE är $0003 (4x) både i hires på A1200 och i lores i UAE. Processen kör nu med
  prioritet 19 (`AMIGA_PRI`).
  Kvar: prova på A1200, mäta Map.Render i 320×200. Nod-diskens GENERAL.MIX
  (Nods uppdrag 2–13) packas som `disk2/general.mix` och läses av spelet (2026-12-16);
  Nod-uppdrag 2 startar i UAE. Kvar: spela Nod-kampanjen vidare.
- **Riktigt bygge i UAE** (2026-12-10, se `amiga/README.md`). Spelet byggs med
  m68k-amigaos-gcc 16.2 (AmigaDev 16.2-rc27) och en egen AGA-drivare i stället för SDL,
  och når val-av-sida-skärmen i FS-UAE. Mus och tangentbord är inte provade än.
  - Undantag (`throw`/`catch`) hänger på AmigaOS med den här kompilatorn, även
    `new (std::nothrow)` som fångar `bad_alloc` internt. Mixfilscachen använder `malloc`.
  - Spelet cachar alla `sc*.mix`, även musiken i `scores.mix` (86 MB i den här
    utgåvan). Den får inte plats i 32 MB och läses i stället från disk.
- **Väntan på signaler, 15,0 tick/s** (2026-12-11): 60 Hz-timern räknas exakt på Amiga
  (Vanilla Conquers 16 ms ger 62,5 Hz och 15,6 tick/s). `Sync_Delay` sover i `Wait()` på en
  VERTB-signal (input, Map.Render, Show) och en timer.device-förfrågan för nästa tick;
  tvingade bilder (menyer) visas vid vertikalsläckningen. UAE: 15,0 tick/s, 50 bilder/s,
  64 uppvaknanden/s. Logik i avbrott eller egen task valdes bort (delad spelstatus, en
  kärna). Inga tidsstyrda väntor kvar i bildtakten: `Frame_Limiter` väntar på eller kollar
  VBlank, och begränsningen av `FrameLimit` är borttagen (värdet används inte på Amiga).
  Kvar: mäta på A1200.
  run18-dos (A1200): menyer 49 bilder/s, spelet 13–14,7 tick/s med processorn full; ~12 ms
  per VBlank i väntloopen och ~7 ms per `Show`. Nu mäts loopens delar (`cback`, `cycle`,
  `linput`, `lrendr`) och `Show` hoppas över (`skip`) när ytan inte skrivits (lås, Blt,
  FillRect) och pekare och mätare är oförändrade. UAE: menyn hoppar över allt när inget
  rör sig, spelet 175 av 250 (en konvertering per tick).
  run19-dos (A1200): `lrendr` (Map.Render vid varje VBlank) tog 8–18 ms, 19–37 % av tiden,
  och låste ytan så att nästan inget hoppades över. Nu ritar väntloopen bara om kartan
  efter input, musrörelse, nedhållen musknapp eller när vyn rullat; tick ritar som förut.
  UAE: inga omritningar i loopen med musen still.
- **Speltakt 15,6 tick/s** (2026-12-11, ersatt av raden ovan): A1200-loggarna visade 12,5 tick/s med processorn
  80–90 % ledig. libnix `usleep` (Delay) och `std::chrono` har 20 ms steg, så tick på 64 ms
  blev 80 ms. Nu går klockor och väntan via timer.device, bildgränsen är 50/60 (inte 120)
  och väntan i `Frame_Limiter` delas i bitar på högst 4 ms. UAE: 15,5–15,7 tick/s och 50
  bilder/s. Kvar: mäta på A1200; 50 visningar/s à ~6 ms C2P kan göra att `Show` bör hoppas
  över när inget ändrats.
  run16-dos (A1200): menyerna visade 105 bilder/s och spelet bara en bild per tick (13–14
  tick/s), eftersom den kapade väntan efter tvingade bilder sköt fram `frame_start`. Nu
  sover tvingade bilder hela vägen och bara spelets loop sover i bitar. UAE: meny 50,
  spel 15,5 tick/s och 50 bilder/s. Ett varv i spelets väntloop (Call_Back, input,
  Map.Render) tog ~12 ms på A1200, vilket också gör att tick hittas sent.
- **Mätare för bildrutetid** (2026-12-11): `AMIGA_FPS=1` eller Help visar `NOW` och `PEAK`
  (glidande fönster, `AMIGA_FPS_WINDOW` ms) nere till vänster. I UAE på kartan cirka 79 ms,
  alltså spelets 12,5 tick/s. Help (End i FS-UAE) slår av och på den. Kvar: prova på A1200.
- **Visningsfönster för 200 rader** (2026-12-10): i PAL läste bitplans-DMA:n även de 56
  svarta raderna runt menyer och helskärmsbilder. Nu krymps viewporten till 200 rader
  (DIWSTRT $4881, DIWSTOP $10C1) och växer till 256 i spelet ($2C81/$2CC1). Provat i UAE:
  meny, sidval och karta ligger på samma plats som förut. Kvar: märks det på A1200?
  På A1200:an (run12-dos) startade uppdrag 2 med DIWSTRT $4881 men DIWSTOP $2CC1: de 28
  översta raderna saknades. Nu bygger kartskärmen alltid om sitt fönster via Intuition
  (MakeScreen + RethinkDisplay), och fönstret läses tillbaka ur copperlistan; loggen
  skriver antal byggen. I UAE: uppdrag 1 → poäng → kartval → uppdrag 2 ger $2C81/$2CC1.
  Kvar: prova på A1200.
  run14-dos: alla byten byggdes rätt direkt (1 builds), men på kartvalet till uppdrag 2
  syntes en bildruta där fönstret blev högre med starten kvar. Listan byttes mitt i en
  bild. Nu slås den ihop och laddas direkt efter WaitTOF, före fönstrets start.
  run20-dos: på huvudmenyn och sidvalet startade fönstret rätt men gick för långt, fast
  copperlistan byggdes rätt ($4881/$10C1). Troligen byggde Intuition om visningen senare.
  Nu kontrolleras fönstret vid varje bild (viewportens höjd och position, DIWSTRT/DIWSTOP
  i den visade listan) och byggs om om det ändrats; loggen skriver "changed outside the
  game". UAE: en påtvingad RemakeDisplay mitt i menyn upptäcktes och rättades. Loggen
  visar också listans DIWSTRT, DIWSTOP, DIWHIGH och BPLCON0. Kvar: se om raden dyker
  upp på A1200.
  Borttaget (2026-12-11): fönstret krymps inte längre. Att ändra Intuitions viewport
  direkt och bygga copperlistan själv, utan att Intuition vet om det och utan LockIBase,
  var fel väg, och vinsten mättes aldrig. Ett rätt sätt vore en egen copperlista
  (UCopList) som stänger av bitplanen på de svarta raderna, om det visar sig behövas.
- **Val av sida, bruset** (2026-12-10, se `amiga/README.md` "Skärm och input"):
  segt på A1200, eftersom `CHOOSE.WSA` lästes från disk (4 sökningar och ~52 kB per
  bildruta). Nu läses filen in en gång, och bildrutorna görs om till planar i förväg och
  kopieras direkt till bitplanen. 18,7 bilder/s i UAE, där taket är 20. Kvar: mäta på A1200.
  På A1200:an flimrade pekaren, eftersom bildrutan skrev över den i bitplanen. Nu lämnar
  `Put_Planar` pekarens ruta orörd, och nästa `Show` gör om den från chunky med pekaren.
  I UAE syns pekaren i varje skärmbild och bruset under den rör sig. Kvar: prova på A1200.
  Ombyggd (2026-12-11): ren planar-rendering. Brusbilderna kopieras in i en andra
  bitplansbuffert som byts in med ChangeScreenBuffer var tredje VBlank (16,7 bilder/s i
  PAL); texten konverteras per ändrad 32-pixelkolumn med c2p_rect till båda buffrarna;
  pekaren är sprite 2-5 (två sammankopplade par, 15 färger) i en färgbank som bruset
  lämnat, flyttad av VBlank-servern i 50 Hz. A1200 hade 11-13 bilder/s (run18-20). UAE:
  16,5-16,6 bilder/s, pekaren syns och följer musen, båda sidorna går att välja och
  spelet fortsätter som vanligt. Kvar: prova på A1200.
- **Kalms c2p_rect** (2026-12-10): standard för C2P, C-versionen kvar (`AMIGA_C2P=c`).
  Rutinen läser argumenten från stacken (ingen inline-asm-wrapper). adpcm-68k är omgjord
  på samma sätt (ADPCMDecoder68000.h), fortfarande bitexakt (2 500 block i UAE). Bitexakt i UAE: riktmärket,
  147 bildrutor under rullning och huvudmenyn. Kvar: `AMIGA_C2P_BENCH=1` och
  speltakt/bilder per sekund med `AMIGA_C2P=c` mot standard på A1200.
- **Spara/ladda** (2026-12-10): sparandet fungerade, men laddningsdialogen var tom.
  `Find_First` (file_posix.cpp) delade bara sökvägen vid `/`, så `PROGDIR:SAVEGAME.*`
  jämfördes i sin helhet mot namnen i aktuell katalog. Nu delas den även vid `:`
  (mönstret går genom libnix `fnmatch`, inte AmigaDOS, så `*` gäller och inte `#?`).
  `Load_Game` slår på full PAL-höjd. Provat i UAE: sparat spel syns och laddas från menyn.
- **PAL 320×256** (2026-12-10, se `amiga/README.md` "Visningsläge"): användarens skärm
  visar NTSC-rader lika höga som PAL, så NTSC gav bara ett svart band nedtill. PAL är nu
  standard: kartan får alla 256 raderna (sidopanelen växer själv till sex rutor per
  kolumn), menyer och helskärmsbilder visas 320×200 centrerade. NTSC 320×200 väljs med
  `vanillatd NTSC` eller tooltype `DISPLAY=NTSC`; Workbench-start fungerar nu (provad i
  UAE via WBStartup). Kvar: mäta kostnaden för de 28 % fler pixlarna på A1200, flytta
  dialogerna inne i spelet till mitten av 256 rader. En delad huvudmeny (luft mellan
  menyn och logotypen, 14/28/14 rader) provades och togs bort: den blev inte bra.
  **Laddningsdialogen i huvudmenyn** (rättat 2026-12-14): den centrerades mot 256 rader men
  bara 200 visas i menyerna, så den låg 28 rader för lågt och nederkanten med knapparna
  klipptes. Dialogerna centreras nu mot den visade höjden (`DIALOG_SCREEN_H()`). Provat i UAE.
- **Uppdragsstarten** (2026-12-14): på A1200 tog `Read_Scenario` 6,1 s (run24).
  `Amiga_Build_Blend_Table` räknade 8,4 miljoner färgavstånd för hires-spårets radblandning
  (B2) vid varje terrängladdning, också i DOS-läget där den aldrig används. Den byggs nu bara
  när skärmen är 640 bred (och sedan 2026-12-20 bara på branchen `hires`). Uppskattat 2–3 s kortare start, ej uppmätt. `debug.log` får rader
  "Scenario load: …" med tidsstämpel efter varje steg (terrängfiler, färgtabeller, karta,
  objekt).
  **A1200 (run25):** första uppdraget 2,2 s i `Read_Scenario` (var 6,1 s). Fördelning:
  lag/hus/triggrar 0,34 s, terrängfiler 0,58 s, färgtabeller 0,19 s, kartans binärfil
  0,73 s, objekt 0,06 s, resten 0,3 s. Ett senare uppdrag tog 3,9 s, varav 2,25 s före
  "teams, houses and triggers read" (läsning av scenariots INI och lag/hus/triggrar);
  orsaken är okänd, kanske diskläsning medan musik strömmas. Värt att mäta närmare.
- **Uppdragsbeskrivningen i stället för video** (2026-12-14): ett nytt uppdrag öppnar med
  spelets beskrivningsdialog (`Restate_Mission`, samma som i alternativmenyn) ovanpå kartan
  när den har visats (`Amiga_Briefing_Pending`, `Main_Loop`). Inte efter omstart av
  uppdraget eller laddat spel. `AMIGA_START` hoppar över den om inte `AMIGA_BRIEFING=1`.
  Provat i UAE: dialogen visas, OK stänger den och spelet fortsätter. Fungerar på A1200
  (run25, bekräftat av användaren).
- **Ljud, första version** (2026-12-10, se `amiga/README.md`): mjukvarumix, 14 bitar på
  Paula, adpcm-68k. Musik, effekter, tal och repliker spelas i UAE; i ett uppdrag upp till
  fem ljud samtidigt och högst 0,07 % klippta sampel. DOS-paketet har nu ljudarkiven
  (56,8 MB med musiken). Första A1200-provet: lång paus på "Reading game data" och en
  "out of memory"-dialog. Orsak: init.cpp läser in expansionsarkiven med mönstret
  `sc*.mix`, och på Amigans skiftlägesokänsliga filsystem träffar det även `scores.mix`
  (39 MB), som då lästes in helt. Musiken hoppas nu över där (den strömmas ändå). Kvar: lyssna på A1200, mäta tiden för avkodning och mix,
  kalibreringstabell för 14 bitar (som CyberSound), ljudet under laddning (spelloopen
  matar ljudet, så det tystnar när den står still).
- **Videosekvenser** (VQA, 2026-12-15, ersätter uppskjutningen 2026-12-10): spelas på
  DOS-spåret om `disk1/MOVIES.MIX` (GDI-skivan) eller `disk2/MOVIES.MIX` (Nod-skivan) finns,
  annars hoppas de över som förut. Båda arkiven registreras, så ingen skivväxling. Westwoods
  kö på 6 bilder behålls (användarens val); ljudet går till ett eget mixerspår med lång kö,
  och videons klocka följer de mixade samplen. Logofilmen vid varje start och introt vid
  första starten spelas (användaren: hoppa inte över några filmer om filerna finns).
  Kön (6 bilder) håller avkodade bilder: avkodningen görs när bilden läses in.
  Bilderna går genom Kalms helskärms-C2P (`c2p1x1_8_c5_040`) direkt till en dold bitmapp
  som byts in vid vertical blank (användarens förslag, 2026-12-15).
  Detaljer i `amiga/README.md` ("Videor"). Provat i FS-UAE (alla bilder, rätt tid).
  **A1200** (2026-12-16): full takt (14,8 bilder/s), inga överhoppade bilder, avkodning
  ~7 ms och C2P 12–16 ms per bild av 67 ms; ljudet lät bra.
  **Kvar:** spela en film till slut på A1200 (alla hittills avbrutna med Esc), och logga
  filmens namn även för sidvalets genomgång (`intro.cpp`).
- **Multiplayer** sköts upp 2026-12-10 men ska inte glömmas.
  **Beslut 2026-12-19:** spel mot DOS C&C 1.22 läggs på branchen `nullmodem-dos` (commit
  c2e3845) att återvända till. Arbetsbranchen kör Vanilla Conquers vanliga spelkod och
  nollmodem fungerar bara Amiga mot Amiga. Kabeln, ramarna och dialogerna är kvar. Sync
  provas automatiskt med två Mac-byggen över TCP (`tools/nullmodem-test.sh`, se
  `amiga/NOLLMODEM.md` avsnitt 5). Kvar: Amiga mot Amiga i FS-UAE och på riktig hårdvara.
  **Nollmodem, första versionen (2026-12-16):** i stället för att porta EA:s Win32-kod
  (stegen nedan) körs spelets egna IPX-nätverksspel (`netdlg.cpp`, `IPXManagerClass`) över
  serieporten. `SerialInterfaceClass` (`common/amiga_serial.cpp`) ersätter UDP-socketen:
  ramar med SLIP-escape och CRC-16, asynkron skrivning från en ringbuffert och läsning bara
  av det `serial.device` redan har (`SDCMD_QUERY`). Det finns bara en motpart, så en
  broadcast och ett paket till en adress skickas likadant, och allt som kommer in får en fast
  motpartsadress. Bygget har nu `NETWORKING=ON` (utan `wspudp.cpp`, utan bsdsocket).
  Knappen "Network" heter "Null Modem" på Amigan. Inställningar som argument eller tooltypes:
  `BAUD=` (standard 38400), `SERIALDEVICE=`, `SERIALUNIT=`, `RTSCTS`. Om porten inte öppnas
  visas en ruta med orsaken.
  - Provat i FS-UAE: menyn visar Null Modem, porten öppnas, Join-dialogen visas och maskinen
    skickar på kabeln (560 byte på ~20 s). **Inte provat:** att två maskiner hittar varandra
    och spelar. Mina skrivbordsverktyg kan inte styra två FS-UAE-fönster samtidigt (samma
    app-id), så det testet görs för hand: `cd tools && npx tsx src/uae-nullmodem.ts --dump`
    startar två maskiner (A port 6001, B port 6002) och en brygga som kopplar ihop deras
    serieportar och skriver ut varje ram med CRC-kontroll.
  - Att se över: bandbredden vid 38400 baud med IPX-protokollets kvittenser, och
    omsändningstiderna (`Set_Timing`) som är satta för ett LAN.

  **Mål (2026-12-16): spela mot en PC med original-DOS 1.22 över kabel.** Då måste
  Westwoods eget protokoll användas, inte IPX-över-serie ovan. Det som måste stämma:
  1. *Ramarna på kabeln:* EA:s `NULLMGR.CPP` (avstängd med `#if (0)`, byggd för Win32 i
     C&C95) har dem: huvud med startkod, längd (short) och kontrollkod, nyttolasten, en
     32-bitars kontrollsumma (rotera vänster 1 och addera) och ett `'\r'`. Ovanpå det
     `NullModemConnClass` (kvittenser, omsändning) och `SerialPacketType` för spelinställningarna.
     Greenleaf-biblioteket som DOS-versionen använde gjorde bara byte-I/O och ersätts av
     `serial.device`.
  2. *Byte-ordning och layout:* PC:n är little-endian, Amigan big-endian. Varje fält i
     ramhuvud, `CommHeaderType`, `SerialPacketType` och `EventClass` måste skrivas och läsas
     i DOS-versionens layout (Watcom, packning, bitfält). Remaster-koden har ändrat vissa typer,
     så layouten bekräftas genom att spela in vad DOS-spelet faktiskt skickar.
  3. *Samma simulering:* spelen går i takt och jämför kontrollsummor; varje skillnad i
     spellogiken mellan Vanilla Conquer (Win95/Gold-koden) och DOS 1.22 ger "out of sync".
     Den största risken.
  4. *Versionsnummer* i `SerialPacketType.Version` måste godtas av DOS-spelet.
  Test: DOSBox (`serial1=nullmodem`) med installerat DOS-spel, kopplat till FS-UAE genom
  bryggan i `uae-nullmodem.ts`, som också spelar in trafiken.

  **Westwoods protokoll, läst i EA:s källkod (2026-12-16).** Filerna ligger i
  `ref/ea-td-nullmodem/` (ignoreras av git, med `LICENSE.md`): TD:s `NULLMGR`, `NULLCONN`,
  `NULLDLG`, `COMBUF`, `COMQUEUE`, `CONNECT`, `EVENT`, `QUEUE` m.fl., och `ra/NOSEQCON.*`
  (kvittenslagret, som saknas i TD-mappen men som `NULLCONN.H` bygger på). Filhuvudena är
  daterade oktober 1995, alltså DOS-tidens kod.
  - *Ram:* `SerialHeaderType` = startkod `0xDABD`, längd (u16), kontrollkod `0xDEAF`; sedan
    nyttolasten; sedan kontrollsumma (int32: för varje byte roteras summan 1 bit vänster och
    byten adderas); sist ett `'\r'` som mottagaren inte räknar med. På PC-kabeln är allt
    little-endian: `BD DA`, längd, `AF DE`, data, summa, `0D`. Mottagaren söker startkoden,
    kontrollerar kontrollkoden, längden (≤ MaxLen) och summan, och slänger två byte vid fel.
    En ram tolkas per anrop av `Service`.
  - *Anslutningslager* (`NonSequencedConnClass`): varje paket börjar med `CommHeaderType`
    (`MagicNumber` u16 = 0x1234 för nollmodem, `Code` u8: DATA_ACK, DATA_NOACK, ACK,
    `PacketID` u32). DATA_ACK numreras och kvitteras med ett ACK-paket med samma ID och
    omsänds tills kvittens kommer; DATA_NOACK har egen numrering. Packningen (7 eller 8 byte)
    måste bekräftas med inspelning.
  - *Spelinställningar:* `SerialPacketType` (SERIAL_CONNECT, GAME_OPTIONS, GO, SIGN_OFF,
    MESSAGE, TIMING, SCORE_SCREEN …) skickas i `NULLDLG.CPP`. Under spelet skickas
    `EventClass` (typ u8, bitfält Frame:27/ID:4/IsExecuted:1, MPlayerID, union med data).
    Remastern har lagt till fält (t.ex. `Visible` i animationshändelsen), så DOS-layouten
    går inte att läsa ur källan; den tas fram ur inspelningar.
  - *Nästa steg:*
    1. ~~Installera DOS 1.22 i DOSBox~~ (2026-12-16): `dos-pc/a` och `dos-pc/b`, startas med
       `tools/src/dos-nullmodem.ts`. Spelet startar i DOSBox 0.74. Kabeln och avkodaren
       (`tools/src/cable.ts`) är inte provade mot riktig DOS-trafik än.
    2. ~~Spela in två DOS-maskiner~~ (2026-12-16): inspelningen finns i `dos-pc/capture.log`
       och layouten (ram, 7-byte anslutningshuvud, 75-byte inställningspaket, 13-byte
       händelser med 16-bitars `TARGET`) står i `amiga/NOLLMODEM.md`. DOSBox måste köras utan
       `transparent:1`, annars får spelen aldrig kontakt.
    3. Skriv Amigans `NullModemClass` på `serial.device` med uttrycklig serialisering till
       DOS-layouten (byte-ordning, packning, bitfält), och nollmodemdialogerna ur `NULLDLG.CPP`.
    4. Provspela Amiga mot DOSBox och se om simuleringen håller takten (kontrollsummorna i
       FRAMEINFO).

  Ursprunglig plan (2026-12-11), ersatt av ovanstående:
  Läge: `nulldlg.cpp` (dialogerna) kompileras in; grenen för `GAME_NULL_MODEM` i
  `queue.cpp` och `NullModem`/serieinställningarna i `globals.cpp` är avstängda
  (`#if (0)`, `PG_TO_FIX`). Själva överföringen (`NullModemClass` i `nullmgr.cpp`,
  `NullModemConnClass` i `nullconn.cpp`: paketramar, CRC, kvittenser, omsändning) är
  borttagen ur Vanilla Conquer. EA:s CnC_Remastered_Collection (GPL v3 med EA:s tillägg)
  har `NULLMGR.CPP` (~90 KB), `NULLCONN`, `COMBUF`, `COMQUEUE`, `CONNECT`, `DIAL8`, men
  avstängda och byggda på Win32 (`HANDLE`, `WinModemClass`); DOS-versionens Greenleaf-
  bibliotek släpptes aldrig. Steg:
  1. Hämta `NULLMGR`/`NULLCONN` och det de behöver från EA:s repo, med licensen (en
     nedladdning: fråga först).
  2. Byt Win32-anropen mot `serial.device`: öppna porten, ställ in hastigheten, läs och
     skriv asynkront så att spelet aldrig blockeras.
  3. Koppla in grenen i `queue.cpp` och låt dialogerna i `nulldlg.cpp` starta ett
     nollmodemspel. Modem och uppringning hoppas över, bara kabel.
  4. Prova med två FS-UAE-instanser vars serieportar kopplas ihop över lokal TCP, sedan
     med riktig kabel mellan A1200:an och en annan Amiga.
- **Första körningen på riktig A1200** (Blizzard 1260, 2026-12-10): spelet startar och går
  till val-av-sida-skärmen och tillbaka ut utan fel, men är mycket långsamt. Tidsmätning
  finns nu i `debug.log` (se `amiga/README.md`). Första mätning i FS-UAE (inte riktig
  hårdvara), i uppdrag 1:
  - Speltick 11,7/s. `sync` (väntan på nästa tick) tar 98 % av tiden, logik och ritning
    bara 1–2 ms per tick.
  - Under väntan visas 50–70 bildrutor/s, var och en med full C2P (5,5 ms i UAE). På riktig
    hårdvara är skrivningen till chipminnet troligen mycket långsammare. Fler bildrutor än
    speltick ger inget.
  - libnix klockor (`gettimeofday`, alltså `std::chrono`) har bara 1/50 s upplösning
    (`DateStamp`). Spelets tick-timer och bildrutebegränsning blir då hackiga.
  - **Mätning på riktig A1200** (Blizzard 1260, 2026-12-10, GDI uppdrag 1, loggar i
    `build-m68k/a1200-logs/run2`):
    - Speltick 6–8/s (målet är cirka 15). Ett tick kostar cirka 155 ms: `render`
      (Map.Render) 50–80 ms, `logic` 6–12 ms, `input` 1 ms, och i `sync` en bildruta
      till skärmen på 56 ms.
    - **C2P tar 56 ms per bildruta**, alltså cirka 3 MB/s mot chipminnet för 160 KB. I
      menyerna blir det 17 bildrutor/s med 97 % av tiden i C2P.
    - Fetch mode: graphics.library väljer den själv (det finns inget API för bitplanens
      FMODE). Skärmen loggar värdet ur copperlistan: i FS-UAE `FMODE $0003` (4x), alla
      8 plan 64-bitarsjusterade och 80 byte/rad. Ska bekräftas i loggen från A1200.
    - Åtgärder i tur och ordning: C2P bara för ändrade delar av skärmen (jämför med
      föregående bild i fast RAM), mät vad i Map.Render som kostar, och en exakt klocka.
  - **Delvis C2P** (2026-12-10): en kopia av senast visade bild i fast RAM, och bara
    32-pixelsgrupper (ett longword per plan) som skiljer sig konverteras och skrivs. I
    FS-UAE ändras 0,1–5 % av skärmen per bildruta i uppdrag 1, även med öppen sidopanel och
    scrollning. C2P gick från 5,5 till 1,4 ms (mest jämförelsen). På A1200 (menyn, 0–0,3 %
    ändrat): 11 ms mot 56 ms. De 11 ms är jämförelsen av 2 x 160 KB i fast RAM; att låta
    spelet tala om vilka rader som ritats om vore nästa steg.
  - **Uppstart** (2026-12-10): en laddningsruta med text och stapel ritas med
    graphics.library i egen palett på svart skärm (`Amiga_Loading`), och spelets bilder och
    palett hålls tillbaka tills den tas bort. Tidsstämplar i debug.log visade att
    `Read_Scenario_Descriptions` (flerspelarbanornas namn, 100 filnamn) tog 5,2 av 5,7 s i
    FS-UAE; den körs nu först när en flerspelardialog öppnas. Loggen töms högst en gång per
    sekund (varje tömning tog ~50 ms) och skrivs inte till konsolen när filen är öppen. Start
    till meny: 0,6 s i FS-UAE. Inte mätt på A1200 än.
- Mätning av ändringar per speltick, på avslöjad karta och i strid.

## Hires-spåret (640×512 i B2, branchen `hires`)

Pausat 2026-12-10 för DOS-spåret och flyttat från `main` till branchen `hires`
2026-12-20 (branchen utgår från commit 8d32358). Där finns B2-läget (`amiga_b2.cpp`,
`amiga_blend.cpp` och de halverade vägarna i ritrutinerna), Hires-skärmen 640×256 i
`amiga_screen.c`, Mac-förhandsvisningen i `video_sdl1.cpp`/`video_sdl2.cpp`, jämn Y-scroll,
`--hires` i `amiga-package.ts` och `uae-game.ts`, `amiga/screentest`, verktygen `blend.ts`,
`blendtest.ts`, `font.ts`, `fonttest.ts` och `uae-screentest.ts`, `docs/ritlager.md` och
`mockup.html`. Där står också besluten om koordinater, halvering, kantregler och typsnitt.

- **Kom med till DOS-spåret:** egen AGA-skärm (`amiga_screen.c`), merge-C2P, delvis C2P mot en
  kopia i fast RAM (A1200: 56 ms hel skärm, 11–12 ms i spel), FMODE 4x med 64-bitsalignade
  plan, laddningsrutan, tangentbord och mus, E-klocka och tidmätning (`amiga_stats`),
  getenv via GetVar, egen stack via StackSwap, malloc i stället för `new` som kastar,
  felsökningsväxlarna (`AMIGA_START` med flera) och 6 rader i sidopanelen.
- **Uppstart:** `Read_Scenario_Descriptions` skjuts upp (5 s), loggen töms högst en gång
  per sekund. Kvar: `sc-*.mix` cachas helt vid start (5 s på A1200) och `Read_Scenario`
  tar 6 s utan laddningsruta.
- **Varför pausat:** Map.Render dominerade på A1200 (60–130 ms per tick). En hires-version
  kräver snabbare kartritning, till exempel att bara rita om ändrade celler.
- **Öppet i hires-spåret:**
  - **Typsnitten måste ses över** (beslutat 2026-12-09). I B2 blir texten fetare: i-pricken
    flyter ihop med staplen och "a" liknar "e" i 6-punktstypsnittet. På Amigan måste
    typsnitten dessutom förblandas i sina färgindex (se `docs/ritlager.md`, avsnitt 6).
    Alternativ: omritade typsnitt i halv höjd.
    Jämförelse (2026-12-09, `tools/src/fonttest.ts`, bilder i `tools/out/fonttest`):
    - Halvhöjdstypsnitt där varje tecken behåller de rader som bäst täcker radparen
      ("bästa rader") ger normal stilvikt och är bäst på enfärgad bakgrund.
    - Text med svart kontur över kartan: välj rader på bara bläcket och rita om konturen
      runt det halverade tecknet. Alla andra halveringar blir svårlästa där.
    - 3POINT (4 rader) går inte att halvera: måste ritas i full höjd.
    - Förslag: förberäknade halvhöjdstypsnitt med samma teckenbredder som utgångspunkt,
      handputs av de mest använda tecknen.
  - **Muspekarna har fel proportioner** (2026-12-10). `video_amiga.cpp` ritar spelets
    pekare 1:1 i 640×256-raderna, men en PAL Hires-pixel är dubbelt så hög som bred, så
    pekarna blir utdragna på höjden. De behöver halveras: radparsblandning som i B2,
    förberäknade halvhöjdspekare (jfr typsnitten) eller en hårdvarusprite.
  - **Testa 640×200 NTSC** (önskemål 2026-12-09). Originalspelet är 640×400, så NTSC Hires
    blir en exakt halvering: menyer och layout passar utan tomrum. Jämför mot PAL 640×256
    (fler synliga rader, 50 Hz).
  - Menyerna är byggda för 400 rader och hamnar högst upp i 512.
  - **Sidvalet** (2026-12-10): `Interpolate_2X_Scale` (320x200 till 640x400) skrev 400 hela
    rader rakt in i B2-sidan, så bilden blev dubbelt så hög och emblemen hamnade under
    klickytorna (det gick inte att välja sida på A1200). På en halverad sida blir nu varje
    källrad en rad: interpolerad i x, och blandad med mellanraden (läge 2) via
    blandningstabellen. Gäller även kartvalet, poängskärmen och slutet, som använder samma
    funktion (inte provade). Klicket är inte provat i FS-UAE (pekaren går inte att styra
    där), men emblemen ligger nu inom klickytorna.

## Tidigare försök (referens)

- Arcziii, Vanilla Conquer Amiga-port (Vampire/PiStorm, RTG, SAGA-ljud).
- Duncan Bowring, SDL2-version (040 + RTG).
