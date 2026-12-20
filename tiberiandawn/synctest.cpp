/*
** A test mode for keeping in step with DOS C&C over the null modem, for the Mac/PC build.
**
** With VC_SYNCTEST set, Select_Game skips the menus and starts the null-modem game the
** settings describe, with no connection; after the scenario is loaded, it prints the
** object part of the game CRC (Compute_Game_CRC without its random number) and how many
** of the original's random numbers were drawn, then exits. That can be compared with
** what a DOS game sent (its FRAMEINFO CRC, and the draw it came from).
**
**   VC_SYNCTEST="seed=20255 scen=1 local=00 their=20 credits=3000 flags=1 build=3 units=6
**                special=200021 speed=4"
**
** local/their are the players' IDs in hex (colour << 4 | house); flags is the packet's
** bases/tiberium/crates/AI bits; special is the DOS SpecialClass bits in hex.
** Variants for the search: skew=<n> moves rand() n draws (either way) before the
** starting units are made; sort=0 skips Sort_Cells; rev=1 places the houses in reverse
** order; max=<n> picks start points among n; mpmax=<n> sets MPlayerMax;
** insert=<n> insertat=<i> adds n draws before draw number i; ticks=<n> runs n ticks.
** VC_SYNCTEST_TRACE=<file> also writes every draw there, with its source line.
*/
#include "function.h"
#include "dosrand.h"
#include "nullwire.h"
#include "common/filepcx.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool SyncTest = false;
static int SyncSkew = 0;
static int SyncSort = 1;
static int SyncReverse = 0;
static int SyncStartMax = 0;

static unsigned Sync_Value(const char* env, const char* key, int base, unsigned fallback)
{
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "%s=", key);
    const char* at = strstr(env, pattern);
    if (at == NULL || (at != env && at[-1] != ' ')) {
        return fallback;
    }
    return (unsigned)strtoul(at + strlen(pattern), NULL, base);
}


/*
** Replay of a recorded game: VC_SYNCTEST_REPLAY=<cable log> (tools/src/dos-nullmodem.ts --log).
** The settings come from the last GO packet in the log and the other side's last settings
** packet before it; the players' orders are carried out on the frames they were sent for,
** and every tick's CRC is compared with the FRAMEINFO CRCs both sides sent. Words in
** VC_SYNCTEST still apply, and win over the log's settings.
*/
struct ReplayEvent
{
    EventClass Event;
    int Order; // the order it was sent in, per player
};

static ReplayEvent* ReplayEvents = NULL;
static int ReplayEventCount = 0;
static int ReplayEventMax = 0;
static const int REPLAY_FRAMES = 1 << 16;
static uint32_t* ReplayCRC[2] = {NULL, NULL}; // per side: CRC of each tick
static unsigned char* ReplayHave[2] = {NULL, NULL};
static int ReplayTicks = 0;
static bool Replay = false;
static char ReplaySettings[512];

static int Hex_Bytes(const char* hex, unsigned char* out, int max)
{
    int n = 0;
    while (n < max && isxdigit((unsigned char)hex[0]) && isxdigit((unsigned char)hex[1])) {
        char two[3] = {hex[0], hex[1], 0};
        out[n++] = (unsigned char)strtoul(two, NULL, 16);
        hex += 2;
    }
    return n;
}

/* Each logged frame: "<time> <a->b|b->a> <n> bytes sum ok <hex>". */
static int Replay_Line(const char* line, int* side, unsigned char* data, int max)
{
    char dir[8];
    int len = 0;
    int used = 0;
    double t;
    if (sscanf(line, "%lf %7s %d bytes sum ok %n", &t, dir, &len, &used) < 3 || used == 0) {
        return 0;
    }
    *side = strcmp(dir, "a->b") == 0 ? 0 : 1;
    int n = Hex_Bytes(line + used, data, max);
    return n == len ? n : 0;
}

static bool Replay_Load(const char* name)
{
    FILE* file = fopen(name, "r");
    if (file == NULL) {
        printf("synctest: cannot read %s\n", name);
        return false;
    }
    static char line[4096];
    unsigned char data[1024];
    int side;

    /* First pass: where the last game starts, and its settings. */
    long go_at = -1;
    unsigned char go[NullWire::SERIAL_PACKET];
    unsigned char other[NullWire::SERIAL_PACKET];
    int go_side = 0;
    bool have_other = false;
    unsigned char last[2][NullWire::SERIAL_PACKET];
    bool have_last[2] = {false, false};
    while (true) {
        long at = ftell(file);
        if (fgets(line, sizeof(line), file) == NULL) {
            break;
        }
        int n = Replay_Line(line, &side, data, sizeof(data));
        if (n != NullWire::HEADER_SIZE + NullWire::SERIAL_PACKET) {
            continue;
        }
        unsigned char* sp = data + NullWire::HEADER_SIZE;
        if (sp[0] == SERIAL_GO) {
            go_at = at;
            go_side = side;
            memcpy(go, sp, sizeof(go));
            have_other = have_last[side ^ 1];
            if (have_other) {
                memcpy(other, last[side ^ 1], sizeof(other));
            }
        } else if (sp[0] == SERIAL_GAME_OPTIONS || sp[0] == SERIAL_TIMING) {
            memcpy(last[side], sp, NullWire::SERIAL_PACKET);
            have_last[side] = true;
        }
    }
    if (go_at < 0 || !have_other) {
        printf("synctest: no game start in %s\n", name);
        fclose(file);
        return false;
    }
    SerialPacketType host, guest;
    NullWire::Get_Serial_Packet(go, host);
    NullWire::Get_Serial_Packet(other, guest);
    /* The flags and special bits as they are on the wire (see amiga/NULLMODEM.md). */
    unsigned flags = go[24] | (go[25] << 8) | (go[26] << 16) | ((unsigned)go[27] << 24);
    unsigned special = go[34] | (go[35] << 8) | (go[36] << 16) | ((unsigned)go[37] << 24);
    snprintf(ReplaySettings,
             sizeof(ReplaySettings),
             "seed=%d scen=%d local=%02x their=%02x credits=%d flags=%u build=%d units=%d special=%x speed=%d",
             (int)host.Seed,
             (int)host.Scenario,
             (unsigned)((guest.Color << 4) | (guest.House & 0x0F)),
             (unsigned)((host.Color << 4) | (host.House & 0x0F)),
             (int)host.Credits,
             flags,
             (int)host.BuildLevel,
             (int)host.UnitCount,
             special,
             (int)host.GameSpeed);
    printf("synctest: replay of %s (host on side %c): %s\n", name, go_side ? 'b' : 'a', ReplaySettings);

    /* Second pass: the game's packets. */
    for (int i = 0; i < 2; i++) {
        ReplayCRC[i] = (uint32_t*)calloc(REPLAY_FRAMES, sizeof(uint32_t));
        ReplayHave[i] = (unsigned char*)calloc(REPLAY_FRAMES, 1);
    }
    unsigned last_id[2] = {0xFFFFFFFF, 0xFFFFFFFF};
    int order = 0;
    fseek(file, go_at, SEEK_SET);
    while (fgets(line, sizeof(line), file) != NULL) {
        int n = Replay_Line(line, &side, data, sizeof(data));
        if (n <= NullWire::HEADER_SIZE || n == NullWire::HEADER_SIZE + NullWire::SERIAL_PACKET
            || (n - NullWire::HEADER_SIZE) % NullWire::EVENT_SIZE != 0) {
            continue;
        }
        NullWire::Header h;
        NullWire::Get_Header(data, h);
        if (h.Code == NullWire::CODE_DATA_ACK) {
            /* Sent again when the ACK was late: take each packet once. */
            if (last_id[side] != 0xFFFFFFFF && h.PacketID <= last_id[side]) {
                continue;
            }
            last_id[side] = h.PacketID;
        }
        for (int o = NullWire::HEADER_SIZE; o < n; o += NullWire::EVENT_SIZE) {
            EventClass e;
            NullWire::Get_Event(data + o, e);
            switch (e.Type) {
            case EventClass::FRAMEINFO: {
                int tick = (int)e.Frame - (int)e.Data.FrameInfo.Delay;
                if (tick >= 0 && tick < REPLAY_FRAMES && !ReplayHave[side][tick]) {
                    ReplayCRC[side][tick] = e.Data.FrameInfo.CRC;
                    ReplayHave[side][tick] = 1;
                    if (tick + 1 > ReplayTicks) {
                        ReplayTicks = tick + 1;
                    }
                }
                break;
            }
            case EventClass::EMPTY:
            case EventClass::FRAMESYNC:
            case EventClass::MESSAGE:
            case EventClass::RESPONSE_TIME:
            case EventClass::TIMING:
            case EventClass::PROCESS_TIME:
                break;
            default:
                if (ReplayEventCount == ReplayEventMax) {
                    ReplayEventMax = ReplayEventMax ? ReplayEventMax * 2 : 64;
                    ReplayEvents = (ReplayEvent*)realloc(ReplayEvents, ReplayEventMax * sizeof(ReplayEvent));
                }
                ReplayEvents[ReplayEventCount].Event = e;
                ReplayEvents[ReplayEventCount].Order = order++;
                ReplayEventCount++;
                printf("synctest: order %s for frame %u from player %02x (side %c)",
                       EventClass::EventNames[e.Type],
                       (unsigned)e.Frame,
                       e.MPlayerID,
                       side ? 'b' : 'a');
                if (e.Type == EventClass::MEGAMISSION) {
                    printf(": %s, whom %08x target %08x destination %08x",
                           MissionClass::Mission_Name(e.Data.MegaMission.Mission),
                           (unsigned)e.Data.MegaMission.Whom,
                           (unsigned)e.Data.MegaMission.Target,
                           (unsigned)e.Data.MegaMission.Destination);
                }
                printf("\n");
                break;
            }
        }
    }
    fclose(file);
    printf("synctest: %d orders, CRCs for %d ticks\n", ReplayEventCount, ReplayTicks);
    return true;
}

/* Carries out this frame's orders as Execute_DoList does: player by player, in MPlayerID order. */
static void Replay_Orders(void)
{
    for (int p = 0; p < MPlayerCount; p++) {
        for (int i = 0; i < ReplayEventCount; i++) {
            EventClass& e = ReplayEvents[i].Event;
            if (e.MPlayerID == MPlayerID[p] && e.Frame == (unsigned)Frame && !e.IsExecuted) {
                if (e.Type != EventClass::EXIT && e.Type != EventClass::OPTIONS) {
                    e.Execute();
                }
                e.IsExecuted = true;
            }
        }
    }
}

bool Sync_Test_Setup(void)
{
    const char* env = getenv("VC_SYNCTEST");
    const char* replay = getenv("VC_SYNCTEST_REPLAY");
    if (env == NULL && replay == NULL) {
        return false;
    }
    if (replay != NULL) {
        if (!Replay_Load(replay)) {
            _exit(1);
        }
        Replay = true;
        /* VC_SYNCTEST's words come first, so they win (Sync_Value takes the first). */
        static char merged[1024];
        snprintf(merged, sizeof(merged), "%s %s", env ? env : "", ReplaySettings);
        env = merged;
    }
    SyncTest = true;
    const char* trace = getenv("VC_SYNCTEST_TRACE");
    if (trace != NULL) {
        extern FILE* DosRandTraceFile;
        DosRandTraceFile = fopen(trace, "w");
        DosRandTrace = DosRandTraceFile != NULL;
    }

    unsigned char local = (unsigned char)Sync_Value(env, "local", 16, 0x00);
    unsigned char their = (unsigned char)Sync_Value(env, "their", 16, 0x20);
    unsigned flags = Sync_Value(env, "flags", 10, 1);

    GameToPlay = GAME_NULL_MODEM;
    MPlayerCount = 2;
    MPlayerLocalID = local;
    MPlayerColorIdx = local >> 4;
    MPlayerHouse = (HousesType)(local & 0x0F);
    if (their < local) {
        MPlayerID[0] = their;
        MPlayerID[1] = local;
        strcpy(MPlayerNames[0], "Them");
        strcpy(MPlayerNames[1], "Me");
    } else {
        MPlayerID[0] = local;
        MPlayerID[1] = their;
        strcpy(MPlayerNames[0], "Me");
        strcpy(MPlayerNames[1], "Them");
    }

    MPlayerCredits = Sync_Value(env, "credits", 10, 3000);
    MPlayerBases = flags & 1;
    MPlayerTiberium = (flags >> 1) & 1;
    MPlayerGoodies = (flags >> 2) & 1;
    MPlayerGhosts = (flags >> 3) & 1;
    BuildLevel = Sync_Value(env, "build", 10, 3);
    MPlayerUnitCount = Sync_Value(env, "units", 10, 6);
    Seed = Sync_Value(env, "seed", 10, 1);
    Special = NullWire::Special_From_Wire(Sync_Value(env, "special", 16, 0x200021));
    Options.GameSpeed = Sync_Value(env, "speed", 10, 4);
    Special.IsTGrowth = MPlayerTiberium;
    Special.IsTSpread = MPlayerTiberium;

    if (MPlayerFilenum.Count() == 0) {
        Read_Scenario_Descriptions();
    }
    Scen.Scenario = Sync_Value(env, "scen", 10, 1);
    SyncSkew = (int)Sync_Value(env, "skew", 10, 0);
    SyncSort = (int)Sync_Value(env, "sort", 10, 1);
    SyncReverse = (int)Sync_Value(env, "rev", 10, 0);
    SyncStartMax = (int)Sync_Value(env, "max", 10, 0);
    MPlayerMax = (int)Sync_Value(env, "mpmax", 10, MPlayerMax);
    {
        extern int DosRandInsertAt;
        extern int DosRandInsertCount;
        DosRandInsertAt = (int)Sync_Value(env, "insertat", 10, (unsigned)-1);
        DosRandInsertCount = (int)Sync_Value(env, "insert", 10, 0);
    }
    ScenPlayer = SCEN_PLAYER_2PLAYER;
    ScenDir = SCEN_DIR_EAST;
    return true;
}

/* Variants to try, at the start of Create_Units: "skew" moves rand() by that many draws. */
void Sync_Test_Before_Units(void)
{
    if (SyncTest && SyncSkew != 0) {
        DOS_Rand_Step(SyncSkew);
    }
}

/* "sort=0" leaves the start points in waypoint order instead of Sort_Cells' order. */
bool Sync_Test_Sort(void)
{
    return !SyncTest || SyncSort != 0;
}

/* "rev=1" makes the starting units for the last house first. */
int Sync_Test_House_Order(int index, int count)
{
    return (SyncTest && SyncReverse) ? count - 1 - index : index;
}

/* "max=<n>" picks start points among the first n instead of MPlayerMax. */
int Sync_Test_Start_Max(int max)
{
    return (SyncTest && SyncStartMax > 0) ? SyncStartMax : max;
}

bool Sync_Test_Active(void)
{
    return SyncTest;
}

/* Compute_Game_CRC's objects, in its order, without the random number at the end. */
static uint32_t Object_CRC(void)
{
    uint32_t crc = 0;
    for (int i = 0; i < Infantry.Count(); i++) {
        InfantryClass* infp = (InfantryClass*)Infantry.Active_Ptr(i);
        Add_CRC(&crc, (int)infp->Coord + (int)infp->PrimaryFacing.Current());
    }
    for (int i = 0; i < Units.Count(); i++) {
        UnitClass* unitp = (UnitClass*)Units.Active_Ptr(i);
        Add_CRC(&crc, (int)unitp->Coord + (int)unitp->PrimaryFacing.Current() + (int)unitp->SecondaryFacing.Current());
    }
    for (int i = 0; i < Buildings.Count(); i++) {
        BuildingClass* bldgp = (BuildingClass*)Buildings.Active_Ptr(i);
        Add_CRC(&crc, (int)bldgp->Coord + (int)bldgp->PrimaryFacing.Current());
    }
    return crc;
}

/* The parts EA's code has under #if(0): the map layers, then the logic list. */
static void Add_Layers(uint32_t* crc)
{
    for (int i = 0; i < LAYER_COUNT; i++) {
        for (int j = 0; j < Map.Layer[i].Count(); j++) {
            ObjectClass* objp = Map.Layer[i][j];
            Add_CRC(crc, (int)objp->Coord + (int)objp->What_Am_I());
        }
    }
}

static void Add_Logic(uint32_t* crc)
{
    for (int i = 0; i < Logic.Count(); i++) {
        ObjectClass* objp = Logic[i];
        Add_CRC(crc, (int)objp->Coord + (int)objp->What_Am_I());
    }
}

/* With VC_SYNCTEST_SHOT=<file.pcx>, draws the opening screen as the player would see it. */
static void Sync_Test_Shot(void)
{
    char* name = getenv("VC_SYNCTEST_SHOT");
    if (name == NULL) {
        return;
    }
    /* Only the map view: the tabs and sidebar are not set up this early. */
    Set_Logic_Page(HidPage);
    Map.DisplayClass::Draw_It(true);
    GraphicBufferClass page(SeenBuff.Get_Width(), SeenBuff.Get_Height(), NULL, SeenBuff.Get_Width() * SeenBuff.Get_Height());
    HidPage.Blit(page);
    Write_PCX_File(name, page, (unsigned char*)GamePalette);
}

/*
** With VC_SYNCTEST_MAP=<file.ppm>, draws the whole map, without shroud, one view at a time,
** into one picture (24 pixels a cell, from the map's top-left cell). Prints the top-left cell.
*/
static void Sync_Test_Map(void)
{
    char* name = getenv("VC_SYNCTEST_MAP");
    if (name == NULL) {
        return;
    }
    int width = Map.MapCellWidth * CELL_PIXEL_W;
    int height = Map.MapCellHeight * CELL_PIXEL_H;
    unsigned char* rgb = (unsigned char*)calloc(width * height, 3);
    int view_w = Lepton_To_Pixel(Map.TacLeptonWidth);
    int view_h = Lepton_To_Pixel(Map.TacLeptonHeight);
    bool unshroud = Debug_Unshroud;
    Debug_Unshroud = true;
    Set_Logic_Page(HidPage);

    for (int py = 0; py < height; py += view_h - CELL_PIXEL_H) {
        for (int px = 0; px < width; px += view_w - CELL_PIXEL_W) {
            ScenarioInit++; /* move the view at once, not by scrolling */
            Map.Set_Tactical_Position(XY_Coord(Pixel_To_Lepton(px) + Map.MapCellX * CELL_LEPTON_W,
                                               Pixel_To_Lepton(py) + Map.MapCellY * CELL_LEPTON_H));
            ScenarioInit--;
            /* The view may have been moved back inside the map. */
            int vx = Lepton_To_Pixel(Coord_X(Map.TacticalCoord) - Map.MapCellX * CELL_LEPTON_W);
            int vy = Lepton_To_Pixel(Coord_Y(Map.TacticalCoord) - Map.MapCellY * CELL_LEPTON_H);
            Map.Flag_To_Redraw(true);
            Map.DisplayClass::Draw_It(true);
            for (int y = 0; y < view_h && vy + y < height; y++) {
                for (int x = 0; x < view_w && vx + x < width; x++) {
                    int c = HidPage.Get_Pixel(Map.TacPixelX + x, Map.TacPixelY + y);
                    unsigned char* out = rgb + ((vy + y) * width + vx + x) * 3;
                    out[0] = GamePalette[c * 3] << 2;
                    out[1] = GamePalette[c * 3 + 1] << 2;
                    out[2] = GamePalette[c * 3 + 2] << 2;
                }
            }
        }
    }
    Debug_Unshroud = unshroud;

    FILE* file = fopen(name, "wb");
    if (file != NULL) {
        fprintf(file, "P6\n%d %d\n255\n", width, height);
        fwrite(rgb, 3, width * height, file);
        fclose(file);
    }
    free(rgb);
    printf("synctest: map from cell %d,%d, %dx%d cells\n", Map.MapCellX, Map.MapCellY, Map.MapCellWidth, Map.MapCellHeight);
}

/*
** With ticks=<n>, runs the game's logic for n ticks as Main_Loop does (sort the ground layer,
** Logic.AI, then the CRC from Queue_AI) and prints each tick's CRC and draw count.
*/
static void Sync_Test_Ticks(int ticks)
{
    int matched = 0;
    for (int tick = 0; tick < ticks; tick++) {
        Map.Layer[LAYER_GROUND].Sort();
        Logic.AI();
        uint32_t crc = Object_CRC();
        int index = DOS_Rand_Count();
        int value = DOS_Rand();
        uint32_t objects = crc;
        Add_CRC(&crc, value);
        if (!Replay) {
            printf("synctest: tick %d CRC %08x from draw %d\n", tick, (unsigned)crc, index);
        } else {
            bool ok = true;
            for (int side = 0; side < 2; side++) {
                if (ReplayHave[side][tick] && ReplayCRC[side][tick] != crc) {
                    printf("synctest: tick %d CRC %08x from draw %d, side %c sent %08x\n",
                           tick, (unsigned)crc, index, side ? 'b' : 'a', (unsigned)ReplayCRC[side][tick]);
                    ok = false;
                }
            }
            if (getenv("VC_SYNCTEST_DUMP") && atoi(getenv("VC_SYNCTEST_DUMP")) == tick) {
                ok = false;
            }
            if (!ok) {
                /* What went into the CRC, to find the object that differs. */
                for (int i = 0; i < Infantry.Count(); i++) {
                    InfantryClass* p = (InfantryClass*)Infantry.Active_Ptr(i);
                    printf("synctest: crc infantry %d %08x type %d house %d coord %08x mission %s\n", i,
                           (unsigned)((int)p->Coord + (int)p->PrimaryFacing.Current()), (int)p->Class->Type,
                           (int)p->Owner(), (unsigned)p->Coord, MissionClass::Mission_Name(p->Get_Mission()));
                }
                for (int i = 0; i < Units.Count(); i++) {
                    UnitClass* p = (UnitClass*)Units.Active_Ptr(i);
                    printf("synctest: crc unit %d %08x type %d house %d coord %08x mission %s facing %02x/%02x->%02x/%02x "
                           "strength %d tarcom %08x navcom %08x arm %d\n", i,
                           (unsigned)((int)p->Coord + (int)p->PrimaryFacing.Current() + (int)p->SecondaryFacing.Current()),
                           (int)p->Class->Type, (int)p->Owner(), (unsigned)p->Coord, MissionClass::Mission_Name(p->Get_Mission()),
                           (int)p->PrimaryFacing.Current(), (int)p->SecondaryFacing.Current(), (int)p->PrimaryFacing.Desired(),
                           (int)p->SecondaryFacing.Desired(), (int)p->Strength, (unsigned)p->TarCom, (unsigned)p->NavCom, (int)p->Arm);
                }
                for (int i = 0; i < Buildings.Count(); i++) {
                    BuildingClass* p = (BuildingClass*)Buildings.Active_Ptr(i);
                    printf("synctest: crc building %d %08x type %d house %d coord %08x mission %s\n", i,
                           (unsigned)((int)p->Coord + (int)p->PrimaryFacing.Current()), (int)p->Class->Type,
                           (int)p->Owner(), (unsigned)p->Coord, MissionClass::Mission_Name(p->Get_Mission()));
                }
                printf("synctest: crc objects %08x rand %04x\n", (unsigned)objects, (unsigned)value);
                if (getenv("VC_SYNCTEST_DUMP") && atoi(getenv("VC_SYNCTEST_DUMP")) == tick && matched == tick) {
                    matched++;
                    Replay_Orders();
                    Frame++;
                    continue;
                }
                printf("synctest: replay: %d ticks matched, then out of sync at tick %d\n", matched, tick);
                return;
            }
            matched++;
        }
        Replay_Orders();
        Frame++;
    }
    if (Replay) {
        printf("synctest: replay: all %d ticks matched\n", matched);
    }
}

void Sync_Test_Report(void)
{
    Sync_Test_Shot();
    Sync_Test_Map();
    printf("synctest: scenario %s, PlayerPtr house %d\n", Scen.ScenarioName, PlayerPtr ? (int)PlayerPtr->Class->House : -1);
    printf("synctest: waypoints");
    for (int i = 0; i < 26; i++) {
        CELL cell = Scen.Waypoint[i];
        if (cell == -1) {
            printf(" %d:-", i);
        } else {
            printf(" %d:%d,%d", i, Cell_X(cell), Cell_Y(cell));
        }
    }
    printf("\n");
    for (int i = 0; i < Infantry.Count(); i++) {
        InfantryClass* p = (InfantryClass*)Infantry.Active_Ptr(i);
        printf("  infantry %08x facing %d house %d type %d\n", (unsigned)p->Coord, (int)p->PrimaryFacing.Current(), (int)p->Owner(), (int)p->Class->Type);
    }
    for (int i = 0; i < Units.Count(); i++) {
        UnitClass* p = (UnitClass*)Units.Active_Ptr(i);
        printf("  unit %08x facing %d/%d house %d type %d\n", (unsigned)p->Coord, (int)p->PrimaryFacing.Current(), (int)p->SecondaryFacing.Current(), (int)p->Owner(), (int)p->Class->Type);
    }
    uint32_t crc = Object_CRC();
    uint32_t layers = crc;
    Add_Layers(&layers);
    uint32_t logic = crc;
    Add_Logic(&logic);
    uint32_t both = layers;
    Add_Logic(&both);
    printf("synctest: layers %08x logic %08x both %08x (%d in layers, %d in logic)\n",
           (unsigned)layers, (unsigned)logic, (unsigned)both,
           Map.Layer[LAYER_GROUND].Count() + Map.Layer[LAYER_AIR].Count() + Map.Layer[LAYER_TOP].Count(), Logic.Count());
    printf("synctest: objects %08x after %d draws\n", (unsigned)crc, DOS_Rand_Count());
    Sync_Test_Ticks(Replay ? ReplayTicks : (int)Sync_Value(getenv("VC_SYNCTEST") ? getenv("VC_SYNCTEST") : "", "ticks", 10, 0));
    fflush(stdout);
    if (DosRandTrace) {
        extern FILE* DosRandTraceFile;
        fclose(DosRandTraceFile);
    }
    /* Leave at once: the game's own cleanup is not ready to run from here. */
    _exit(0);
}
