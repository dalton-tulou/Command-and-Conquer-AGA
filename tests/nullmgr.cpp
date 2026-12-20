/*
** Two NullModemClass over a simulated cable that loses and damages bytes: every packet
** sent with an ACK must arrive once and in order, and settings packets and events must
** come out as they went in.
**
** Usage: test_nullmgr [seed]
*/
#include "tiberiandawn/nullmgr.h"
#include "tiberiandawn/nullwire.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

SpecialClass Special;

static unsigned long Ticks;
static unsigned long Test_Clock(void)
{
    return Ticks;
}

/* One direction of the cable. */
struct Wire
{
    unsigned char Buf[1 << 16];
    int Count;
    unsigned Lost, Damaged;
};

class TestPort : public NullModemPort
{
public:
    TestPort(Wire* in, Wire* out)
        : In(in)
        , Out(out)
    {
    }
    virtual int Read(unsigned char* buf, int max)
    {
        int n = In->Count < max ? In->Count : max;
        memcpy(buf, In->Buf, n);
        memmove(In->Buf, In->Buf + n, In->Count - n);
        In->Count -= n;
        return n;
    }
    virtual int Write(const unsigned char* buf, int len)
    {
        for (int i = 0; i < len && Out->Count < (int)sizeof(Out->Buf); i++) {
            int r = rand() % 1000;
            if (r < 2) {
                Out->Lost++;
                continue;
            }
            unsigned char b = buf[i];
            if (r < 4) {
                b ^= 0x10;
                Out->Damaged++;
            }
            Out->Buf[Out->Count++] = b;
        }
        return len;
    }
    Wire* In;
    Wire* Out;
};

static int Failures;
#define CHECK(c, ...)                                                                                                  \
    if (!(c)) {                                                                                                        \
        printf(__VA_ARGS__);                                                                                           \
        printf("\n");                                                                                                  \
        Failures++;                                                                                                    \
    }

static EventClass Make_Event(int n)
{
    EventClass e;
    memset(&e, 0, sizeof(e));
    e.ID = n & 7;
    e.MPlayerID = 0x13;
    e.Frame = 1000 + n;
    if (n % 2) {
        e.Type = EventClass::MEGAMISSION;
        e.Data.MegaMission.Whom = Build_Target(KIND_UNIT, n % 500);
        e.Data.MegaMission.Mission = MISSION_ATTACK;
        e.Data.MegaMission.Target = Build_Target(KIND_BUILDING, 7);
        e.Data.MegaMission.Destination = ::As_Target(XY_Cell(n % 64, (n / 64) % 64)); /* cells of a 64x64 DOS map */
    } else {
        e.Type = EventClass::FRAMEINFO;
        e.Data.FrameInfo.CRC = 0xC0DE0000u + n;
        e.Data.FrameInfo.CommandCount = n;
        e.Data.FrameInfo.Delay = 3;
    }
    return e;
}

int main(int argc, char** argv)
{
    srand(argc > 1 ? atoi(argv[1]) : 1);
    NullModemClass::Clock = Test_Clock;
    static Wire ab, ba;
    TestPort pa(&ba, &ab), pb(&ab, &ba);
    const int MAXLEN = (200 / NullWire::EVENT_SIZE) * sizeof(EventClass) + sizeof(CommHeaderType);
    NullModemClass a(16, 64, MAXLEN, 0x1234), b(16, 64, MAXLEN, 0x1234);
    a.Init(&pa);
    b.Init(&pb);

    /* Settings packet. */
    SerialPacketType sp;
    memset(&sp, 0, sizeof(sp));
    sp.Command = SERIAL_GAME_OPTIONS;
    strcpy(sp.Name, "AMIGA");
    sp.Version = 2;
    sp.House = HOUSE_BAD;
    sp.Color = 3;
    sp.Scenario = 5;
    sp.Credits = 5000;
    sp.IsBases = 1;
    sp.IsGhosties = 1;
    sp.BuildLevel = 7;
    sp.UnitCount = 9;
    sp.Seed = -12345;
    sp.GameSpeed = 4;
    sp.ResponseTime = 3;
    strcpy(sp.Message, "hej");
    sp.ID = 1;
    a.Send_Message(&sp, sizeof(sp), 1);

    int sent = 0, got = 0, noack_got = 0;
    const int TOTAL = 400;
    bool serial_ok = false;
    bool started = false;
    for (int tick = 0; tick < 60 * 600 && (got < TOTAL || !serial_ok || a.Num_Send()); tick++) {
        Ticks = tick;
        /* When the settings have gone through, both sides empty their send queues as the
           dialogs do when the game starts: the packet numbering must go on from there. */
        if (!started && serial_ok && !a.Num_Send()) {
            a.Init_Send_Queue();
            b.Init_Send_Queue();
            started = true;
        }
        /* A sends up to 3 events per packet; B sends unacked FRAMEINFO every tick. */
        if (started && sent < TOTAL && a.Num_Send() < 12) {
            EventClass ev[3];
            int n = 1 + sent % 3;
            if (sent + n > TOTAL) {
                n = TOTAL - sent;
            }
            for (int i = 0; i < n; i++) {
                ev[i] = Make_Event(sent + i);
            }
            if (a.Send_Message(ev, n * sizeof(EventClass), 1)) {
                sent += n;
            }
        }
        EventClass fi = Make_Event(0);
        b.Send_Message(&fi, sizeof(fi), 0);
        CHECK(a.Service() || tick < 1300, "A: connection lost at tick %d", tick);
        CHECK(b.Service() || tick < 1300, "B: connection lost at tick %d", tick);

        static char buf[1024];
        int len;
        while (b.Get_Message(buf, &len)) {
            if (len == sizeof(SerialPacketType)) {
                SerialPacketType* r = (SerialPacketType*)buf;
                CHECK(!serial_ok, "settings packet twice");
                CHECK(r->Command == sp.Command && !strcmp(r->Name, sp.Name) && r->Version == 2
                          && r->House == sp.House && r->Color == 3 && r->Scenario == 5 && r->Credits == 5000
                          && r->IsBases && !r->IsTiberium && !r->IsGoodies && r->IsGhosties && r->BuildLevel == 7
                          && r->UnitCount == 9 && r->Seed == -12345 && r->GameSpeed == 4 && r->ResponseTime == 3
                          && !strcmp(r->Message, "hej") && r->ID == 1,
                      "settings packet differs");
                CHECK(got == 0, "settings packet out of order");
                serial_ok = true;
                continue;
            }
            CHECK(len % sizeof(EventClass) == 0, "event packet of %d bytes", len);
            for (int i = 0; i < len / (int)sizeof(EventClass); i++) {
                EventClass want = Make_Event(got);
                EventClass* e = (EventClass*)buf + i;
                CHECK(e->Type == want.Type && e->Frame == want.Frame && e->ID == want.ID
                          && e->MPlayerID == want.MPlayerID,
                      "event %d: head differs", got);
                if (want.Type == EventClass::MEGAMISSION) {
                    CHECK(e->Data.MegaMission.Whom == want.Data.MegaMission.Whom
                              && e->Data.MegaMission.Mission == want.Data.MegaMission.Mission
                              && e->Data.MegaMission.Target == want.Data.MegaMission.Target
                              && e->Data.MegaMission.Destination == want.Data.MegaMission.Destination,
                          "event %d: mission differs", got);
                } else {
                    CHECK(e->Data.FrameInfo.CRC == want.Data.FrameInfo.CRC
                              && e->Data.FrameInfo.CommandCount == want.Data.FrameInfo.CommandCount
                              && e->Data.FrameInfo.Delay == 3,
                          "event %d: frame info differs", got);
                }
                got++;
            }
        }
        while (a.Get_Message(buf, &len)) {
            noack_got++;
        }
        if (Failures > 10) {
            break;
        }
    }
    printf("%d/%d events, settings %s, %d unacked packets arrived of %lu; A resent %u, response %u ticks; "
           "cable a->b lost %u damaged %u, b->a lost %u damaged %u; B bad frames %u\n",
           got,
           TOTAL,
           serial_ok ? "ok" : "missing",
           noack_got,
           Ticks + 1,
           a.Resends,
           a.Response_Time(),
           ab.Lost,
           ab.Damaged,
           ba.Lost,
           ba.Damaged,
           b.CRCErrors);
    CHECK(got == TOTAL && serial_ok, "not everything arrived");
    printf(Failures ? "FAILED\n" : "ok\n");
    return Failures ? 1 : 0;
}
