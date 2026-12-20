# C&C (Tiberian Dawn) för AGA-Amiga

En port av Command & Conquer: Tiberian Dawn till Amiga 1200 med AGA. Porten bygger på
[Vanilla Conquer](https://github.com/Vanilla-Conquer/Vanilla-Conquer), och repot är en fork av det. Vanilla Conquers
egen README finns i [README-VanillaConquer.md](README-VanillaConquer.md).

Måldatorn är en A1200 med Blizzard 1260 (68060/50 MHz) och 32 MB fast RAM. Spelet använder
datan från DOS-versionen och visas i 320×256 (PAL) eller 320×200 (NTSC) med 256 färger.
Programmet på Amigan heter `CONQUER`.

## Läge

Kampanjen går att spela på A1200:an:

- 14–15 tick/s och 30–40 bilder/s under spel.
- Ljud via Paula (14 bitar): musik, effekter och tal.
- Spara och ladda spel.
- Uppdragsbeskrivningen visas när ett uppdrag startar.

Rullningen av kartan görs med blittern i två buffertar, utan flimmer. Bilden ritas i chunky och
konverteras till bitplan (Kalms C2P), och bara de delar av skärmen som har ändrats
konverteras.

Inte med:

- videorna,
- flerspelarläget (en plan för spel via nollmodemkabel finns i [PLAN.md](PLAN.md)),
- kartredigeraren.

Hires-spåret (Win95-datan i 640×512, halverad till 640×256) ligger på branchen `hires`.

## Speldata

EA:s speldata följer inte med. Spelet behöver MIX-filerna från C&C för DOS (v1.22). De läggs i
`data-dos/`, som ignoreras av git. [amiga/ORIGINAL-FILES.md](amiga/ORIGINAL-FILES.md) listar varje fil med storlek och
SHA-256, så att du kan kontrollera din kopia.

## Snabbstart

Kräver amiga-gcc 16.2 och SDL 1.2-headerfiler. Exakta sökvägar står i
[amiga/README.md](amiga/README.md).

```bash
cmake -S . -B build-m68k -DCMAKE_TOOLCHAIN_FILE=$PWD/amiga/cmake/m68k-amigaos.cmake -DSDL1=ON -DSDL2=OFF -DOPENAL=OFF -DNETWORKING=OFF -DAMIGA_PROTO=ON -DBUILD_VANILLARA=OFF -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build-m68k -j8
```

Köra i FS-UAE (kräver Kickstart 3.1 och en Workbench-installation):

```bash
cd tools && npm install && npx tsx src/uae-game.ts
```

Paketera för en riktig Amiga. Resultatet hamnar i `build-m68k/package/CnC`:

```bash
cd tools && npx tsx src/amiga-package.ts
```

## Dokument

- [amiga/README.md](amiga/README.md): bygga, köra i FS-UAE och på riktig Amiga,
  PAL och NTSC, felsökningsväxlar (`AMIGA_*`), skärm, input och ljud.
- [amiga/HUVUDLOOP.md](amiga/HUVUDLOOP.md): spelskärmens huvudloop, avbrott och vad som
  händer under en tick, med tidslinje.
- [PLAN.md](PLAN.md): beslut, mätningar från A1200:an och kvarvarande arbete.
- [amiga/ORIGINAL-FILES.md](amiga/ORIGINAL-FILES.md): originalfilerna som används.

## Katalogen

| Katalog | Innehåll |
|---|---|
| `common/`, `tiberiandawn/`, `redalert/`, `cmake/` … | Vanilla Conquer med Amigaändringarna (`common/amiga_*`, `video_amiga.cpp`) |
| `amiga/` | CMake-verktygskedja och Amigadokumentationen |
| `tools/` | Vanilla Conquers verktyg (`mixtool`, `miniposix`) och portens TypeScript-verktyg i `tools/src`: FS-UAE-start, paketering, ikoner, MIX/SHP-läsare, palettanalys |

## Licens

Vanilla Conquer och ändringarna i den här porten omfattas av GPLv3 med Electronic Arts
tilläggsvillkor; se [License.txt](License.txt).
Speldatan tillhör Electronic Arts och ingår inte.

Kod från andra med egen licens:

- [adpcm-68k](common/adpcm68k/LICENSE.md) av Mikael Kalms: MIT.
- [kalms-c2p](common/kalmsc2p/LEGAL.txt) av Mikael Kalms: public domain.
