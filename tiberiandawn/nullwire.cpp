/*
** The original game's null-modem wire format. See nullwire.h and amiga/NULLMODEM.md.
*/
#include "nullwire.h"

#include <stddef.h>
#include <string.h>

namespace NullWire {

/*
** Bit 0 (a field the remaster dropped; DOS sets it by default) and the bits above
** IsScrollMod, kept from the last value received. Until then, bit 0 as DOS starts it.
*/
static unsigned SpecialOtherBits = 1;

#define SPECIAL_FIELDS(X)                                                                                              \
    X(1, IsEasy)                                                                                                       \
    X(2, IsDifficult)                                                                                                  \
    X(3, IsSpeedBuild)                                                                                                 \
    X(4, IsSeparate)                                                                                                   \
    X(5, IsDefenderAdvantage)                                                                                          \
    X(6, IsNamed)                                                                                                      \
    X(7, IsFromInstall)                                                                                                \
    X(8, IsCaptureTheFlag)                                                                                             \
    X(9, IsVisibleTarget)                                                                                              \
    X(10, IsJuvenile)                                                                                                   \
    X(11, IsSmartDefense)                                                                                              \
    X(12, IsTreeTarget)                                                                                                \
    X(13, IsMCVDeploy)                                                                                                 \
    X(14, IsVisceroids)                                                                                                \
    X(15, IsMonoEnabled)                                                                                               \
    X(16, IsInert)                                                                                                     \
    X(17, IsShowPath)                                                                                                  \
    X(18, IsThreePoint)                                                                                                \
    X(19, IsTGrowth)                                                                                                   \
    X(20, IsTSpread)                                                                                                   \
    X(21, IsTFast)                                                                                                     \
    X(22, IsRoad)                                                                                                      \
    X(23, IsScatter)                                                                                                   \
    X(24, IsJurassic)                                                                                                  \
    X(25, IsVariation)                                                                                                 \
    X(26, IsGross)                                                                                                     \
    X(27, IsScrollMod)

unsigned Special_To_Wire(const SpecialClass& special)
{
    unsigned bits = SpecialOtherBits;
#define TO_WIRE(bit, field) bits |= (special.field ? 1u : 0u) << bit;
    SPECIAL_FIELDS(TO_WIRE)
#undef TO_WIRE
    return bits;
}

SpecialClass Special_From_Wire(unsigned bits)
{
    SpecialClass special = Special;
#define FROM_WIRE(bit, field) special.field = (bits >> bit) & 1;
    SPECIAL_FIELDS(FROM_WIRE)
#undef FROM_WIRE
    SpecialOtherBits = bits & (~((1u << 28) - 1) | 1u);
    return special;
}

/* ---------------------------------------------------------------- bytes */

static void put8(unsigned char*& p, unsigned v)
{
    *p++ = (unsigned char)v;
}

static void put16(unsigned char*& p, unsigned v)
{
    *p++ = (unsigned char)v;
    *p++ = (unsigned char)(v >> 8);
}

static void put32(unsigned char*& p, unsigned v)
{
    *p++ = (unsigned char)v;
    *p++ = (unsigned char)(v >> 8);
    *p++ = (unsigned char)(v >> 16);
    *p++ = (unsigned char)(v >> 24);
}

static unsigned get8(const unsigned char*& p)
{
    return *p++;
}

static unsigned get16(const unsigned char*& p)
{
    unsigned v = p[0] | (p[1] << 8);
    p += 2;
    return v;
}

static unsigned get32(const unsigned char*& p)
{
    unsigned v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
    p += 4;
    return v;
}

/* ---------------------------------------------------------------- frames */

unsigned Checksum(const unsigned char* data, int len)
{
    unsigned sum = 0;
    for (int i = 0; i < len; i++) {
        sum = ((sum << 1) | (sum >> 31)) + data[i];
    }
    return sum;
}

int Frame(const unsigned char* data, int len, unsigned char* out)
{
    unsigned char* p = out;
    put16(p, FRAME_START);
    put16(p, len);
    put16(p, FRAME_VERIFY);
    memcpy(p, data, len);
    p += len;
    put32(p, Checksum(data, len));
    put8(p, '\r');
    return (int)(p - out);
}

Receiver::Receiver(void)
{
    Clear();
}

void Receiver::Clear(void)
{
    Count = 0;
    BadFrames = 0;
    SkippedBytes = 0;
}

int Receiver::Push(const unsigned char* data, int len)
{
    int n = (int)sizeof(Buf) - Count;
    if (len < n) {
        n = len;
    }
    memcpy(Buf + Count, data, n);
    Count += n;
    return n;
}

int Receiver::Pop(unsigned char* out, int max)
{
    for (;;) {
        int pos = -1;
        for (int i = 0; i + 1 < Count; i++) {
            if (Buf[i] == (FRAME_START & 0xFF) && Buf[i + 1] == (FRAME_START >> 8)) {
                pos = i;
                break;
            }
        }
        if (pos < 0) {
            /* Keep the last byte: it may be the first half of a start code. */
            if (Count > 1) {
                SkippedBytes += Count - 1;
                Buf[0] = Buf[Count - 1];
                Count = 1;
            }
            return 0;
        }
        if (pos > 0) {
            SkippedBytes += pos;
            memmove(Buf, Buf + pos, Count - pos);
            Count -= pos;
        }
        if (Count < FRAME_HEAD) {
            return 0;
        }
        const unsigned char* p = Buf + 2;
        int len = get16(p);
        unsigned verify = get16(p);
        if (verify != FRAME_VERIFY || len > MAX_DATA || len > max) {
            BadFrames++;
            memmove(Buf, Buf + 2, Count - 2);
            Count -= 2;
            continue;
        }
        if (Count < FRAME_HEAD + len + 4) {
            return 0; /* the rest has not arrived yet */
        }
        const unsigned char* sum = Buf + FRAME_HEAD + len;
        if (get32(sum) != Checksum(Buf + FRAME_HEAD, len)) {
            BadFrames++;
            memmove(Buf, Buf + 2, Count - 2);
            Count -= 2;
            continue;
        }
        memcpy(out, Buf + FRAME_HEAD, len);
        int used = FRAME_HEAD + len + 4; /* the '\r' is skipped with the next search */
        memmove(Buf, Buf + used, Count - used);
        Count -= used;
        return len;
    }
}

/* ---------------------------------------------------------------- header */

void Put_Header(unsigned char* out, const Header& h)
{
    put16(out, h.Magic);
    put8(out, h.Code);
    put32(out, h.PacketID);
}

void Get_Header(const unsigned char* in, Header& h)
{
    h.Magic = get16(in);
    h.Code = get8(in);
    h.PacketID = get32(in);
}

/* ---------------------------------------------------------------- targets */

/*
** The original's map is 64 cells wide; this game may be built with wider maps
** (MEGAMAPS: 128). The DOS scenarios fit in 64 x 64, so a cell converts both ways.
*/
#define WIRE_CELL_BITS 6

CELL Wire_Cell(CELL cell)
{
    if (cell < 0) {
        return cell;
    }
    unsigned x = (unsigned)cell & ((1U << MAP_CELL_MAX_X_BITS) - 1);
    unsigned y = (unsigned)cell >> MAP_CELL_MAX_X_BITS;
    return (CELL)((y << WIRE_CELL_BITS) | (x & ((1U << WIRE_CELL_BITS) - 1)));
}

CELL Native_Cell(CELL cell)
{
    if (cell < 0) {
        return cell;
    }
    unsigned x = (unsigned)cell & ((1U << WIRE_CELL_BITS) - 1);
    unsigned y = (unsigned)cell >> WIRE_CELL_BITS;
    return (CELL)((y << MAP_CELL_MAX_X_BITS) | x);
}

#define WIRE_TARGET_MANTISSA 12

unsigned short Wire_Target(TARGET t)
{
    unsigned kind = (unsigned)t >> TARGET_MANTISSA;
    unsigned value = (unsigned)t & ((1U << TARGET_MANTISSA) - 1);
    if (kind == KIND_CELL) {
        value = Wire_Cell((CELL)value);
    }
    return (unsigned short)((kind << WIRE_TARGET_MANTISSA) | (value & ((1U << WIRE_TARGET_MANTISSA) - 1)));
}

TARGET Native_Target(unsigned short t)
{
    unsigned kind = (unsigned)t >> WIRE_TARGET_MANTISSA;
    unsigned value = (unsigned)t & ((1U << WIRE_TARGET_MANTISSA) - 1);
    if (kind == KIND_CELL) {
        value = Native_Cell((CELL)value);
    }
    return (TARGET)((kind << TARGET_MANTISSA) | value);
}

/* ---------------------------------------------------------------- SerialPacketType */

void Put_Serial_Packet(unsigned char* out, const SerialPacketType& s)
{
    unsigned char* p = out;
    put8(p, s.Command);
    memcpy(p, s.Name, 12);
    p += 12;
    put32(p, (unsigned)s.Version);
    put8(p, (unsigned char)s.House);
    put8(p, s.Color);
    put8(p, s.Scenario);
    put32(p, s.Credits);
    put32(p, (s.IsBases ? 1 : 0) | (s.IsTiberium ? 2 : 0) | (s.IsGoodies ? 4 : 0) | (s.IsGhosties ? 8 : 0));
    put8(p, s.BuildLevel);
    put8(p, s.UnitCount);
    put32(p, (unsigned)s.Seed);
    put32(p, Special_To_Wire(s.Special));
    put32(p, s.GameSpeed);
    put32(p, s.ResponseTime);
    memcpy(p, s.Message, 28);
    if (s.Command == SERIAL_MESSAGE) {
        /* The chat text ends in two 16-bit numbers (magic, CRC) in the game's byte order. */
        unsigned short magic, crc;
        memcpy(&magic, s.Message + COMPAT_MESSAGE_LENGTH - 4, 2);
        memcpy(&crc, s.Message + COMPAT_MESSAGE_LENGTH - 2, 2);
        unsigned char* m = p + COMPAT_MESSAGE_LENGTH - 4;
        put16(m, magic);
        put16(m, crc);
    }
    p += 28;
    put8(p, s.ID);
}

void Get_Serial_Packet(const unsigned char* in, SerialPacketType& s)
{
    const unsigned char* p = in;
    memset(&s, 0, sizeof(s));
    s.Command = (SerialCommandType)get8(p);
    memcpy(s.Name, p, 12);
    s.Name[sizeof(s.Name) - 1] = '\0';
    p += 12;
    s.Version = (int)get32(p);
    s.House = (HousesType)(signed char)get8(p);
    s.Color = get8(p);
    s.Scenario = get8(p);
    s.Credits = get32(p);
    unsigned flags = get32(p);
    s.IsBases = flags & 1;
    s.IsTiberium = (flags >> 1) & 1;
    s.IsGoodies = (flags >> 2) & 1;
    s.IsGhosties = (flags >> 3) & 1;
    s.BuildLevel = get8(p);
    s.UnitCount = get8(p);
    s.Seed = (int)get32(p);
    s.Special = Special_From_Wire(get32(p));
    s.GameSpeed = get32(p);
    s.ResponseTime = get32(p);
    memcpy(s.Message, p, 28);
    if (s.Command == SERIAL_MESSAGE) {
        const unsigned char* m = p + COMPAT_MESSAGE_LENGTH - 4;
        unsigned short magic = get16(m);
        unsigned short crc = get16(m);
        memcpy(s.Message + COMPAT_MESSAGE_LENGTH - 4, &magic, 2);
        memcpy(s.Message + COMPAT_MESSAGE_LENGTH - 2, &crc, 2);
    } else {
        s.Message[sizeof(s.Message) - 1] = '\0';
    }
    p += 28;
    s.ID = get8(p);
}

/* ---------------------------------------------------------------- EventClass */

/* Which part of the event union each type uses (EventClass::Execute). */
enum UnionKind
{
    U_GENERAL,
    U_TARGET,
    U_MEGAMISSION,
    U_NAVCOM,
    U_ANIM,
    U_SPECIFIC,
    U_PLACE,
    U_SPECIAL,
    U_OPTIONS,
    U_FRAMEINFO,
    U_TIMING,
    U_PROCESSTIME,
};

static UnionKind Union_Of(int type)
{
    switch (type) {
    case EventClass::IDLE:
    case EventClass::SCATTER:
    case EventClass::DEPLOY:
    case EventClass::REPAIR:
    case EventClass::SELL:
    case EventClass::PRIMARY:
        return U_TARGET;
    case EventClass::MEGAMISSION:
        return U_MEGAMISSION;
    case EventClass::ARCHIVE:
        return U_NAVCOM;
    case EventClass::ANIMATION:
        return U_ANIM;
    case EventClass::PRODUCE:
    case EventClass::SUSPEND:
    case EventClass::ABANDON:
        return U_SPECIFIC;
    case EventClass::PLACE:
        return U_PLACE;
    case EventClass::SPECIAL_PLACE:
        return U_SPECIAL;
    case EventClass::SPECIAL:
        return U_OPTIONS;
    case EventClass::FRAMESYNC:
    case EventClass::FRAMEINFO:
    case EventClass::RESPONSE_TIME:
        return U_FRAMEINFO;
    case EventClass::TIMING:
        return U_TIMING;
    case EventClass::PROCESS_TIME:
        return U_PROCESSTIME;
    default:
        return U_GENERAL; /* ALLY, GAMESPEED, DESTRUCT, EXIT, OPTIONS, MESSAGE, EMPTY */
    }
}

int Used_Bytes(int type)
{
    static const unsigned char size[] = {
        4, /* U_GENERAL */
        2, /* U_TARGET */
        7, /* U_MEGAMISSION */
        4, /* U_NAVCOM */
        6, /* U_ANIM */
        5, /* U_SPECIFIC */
        3, /* U_PLACE */
        6, /* U_SPECIAL */
        4, /* U_OPTIONS */
        7, /* U_FRAMEINFO */
        4, /* U_TIMING */
        2, /* U_PROCESSTIME */
    };
    return 6 + size[Union_Of(type)];
}

void Put_Event(unsigned char* out, const EventClass& e)
{
    unsigned char* p = out;
    memset(out, 0, EVENT_SIZE);
    put8(p, e.Type);
    put32(p, (e.Frame & 0x07FFFFFF) | ((unsigned)(e.ID & 0xF) << 27) | ((unsigned)(e.IsExecuted & 1) << 31));
    put8(p, e.MPlayerID);
    switch (Union_Of(e.Type)) {
    case U_TARGET:
        put16(p, Wire_Target(e.Data.Target.Whom));
        break;
    case U_MEGAMISSION:
        put16(p, Wire_Target(e.Data.MegaMission.Whom));
        put8(p, (unsigned char)e.Data.MegaMission.Mission);
        put16(p, Wire_Target(e.Data.MegaMission.Target));
        put16(p, Wire_Target(e.Data.MegaMission.Destination));
        break;
    case U_NAVCOM:
        put16(p, Wire_Target(e.Data.NavCom.Whom));
        put16(p, Wire_Target(e.Data.NavCom.Where));
        break;
    case U_ANIM:
        put8(p, (unsigned char)e.Data.Anim.What);
        put8(p, (unsigned char)e.Data.Anim.Owner);
        put32(p, e.Data.Anim.Where);
        break;
    case U_SPECIFIC:
        put8(p, e.Data.Specific.Type);
        put32(p, (unsigned)e.Data.Specific.ID);
        break;
    case U_PLACE:
        put8(p, e.Data.Place.Type);
        put16(p, (unsigned short)Wire_Cell(e.Data.Place.Cell));
        break;
    case U_SPECIAL:
        put32(p, (unsigned)e.Data.Special.ID);
        put16(p, (unsigned short)Wire_Cell(e.Data.Special.Cell));
        break;
    case U_OPTIONS:
        put32(p, Special_To_Wire(e.Data.Options.Data));
        break;
    case U_FRAMEINFO:
        put32(p, e.Data.FrameInfo.CRC);
        put16(p, e.Data.FrameInfo.CommandCount);
        put8(p, e.Data.FrameInfo.Delay);
        break;
    case U_TIMING:
        put16(p, e.Data.Timing.DesiredFrameRate);
        put16(p, e.Data.Timing.MaxAhead);
        break;
    case U_PROCESSTIME:
        put16(p, e.Data.ProcessTime.AverageTicks);
        break;
    case U_GENERAL:
        put32(p, (unsigned)e.Data.General.Value);
        break;
    }
}

void Get_Event(const unsigned char* in, EventClass& e)
{
    const unsigned char* p = in;
    memset(&e, 0, sizeof(e));
    e.Type = (EventClass::EventType)get8(p);
    unsigned bits = get32(p);
    e.Frame = bits & 0x07FFFFFF;
    e.ID = (bits >> 27) & 0xF;
    e.IsExecuted = bits >> 31;
    e.MPlayerID = get8(p);
    switch (Union_Of(e.Type)) {
    case U_TARGET:
        e.Data.Target.Whom = Native_Target(get16(p));
        break;
    case U_MEGAMISSION:
        e.Data.MegaMission.Whom = Native_Target(get16(p));
        e.Data.MegaMission.Mission = (MissionType)(signed char)get8(p);
        e.Data.MegaMission.Target = Native_Target(get16(p));
        e.Data.MegaMission.Destination = Native_Target(get16(p));
        break;
    case U_NAVCOM:
        e.Data.NavCom.Whom = Native_Target(get16(p));
        e.Data.NavCom.Where = Native_Target(get16(p));
        break;
    case U_ANIM:
        e.Data.Anim.What = (AnimType)(signed char)get8(p);
        e.Data.Anim.Owner = (HousesType)(signed char)get8(p);
        e.Data.Anim.Where = get32(p);
        e.Data.Anim.Visible = -1; /* not sent by DOS: visible to all */
        break;
    case U_SPECIFIC:
        e.Data.Specific.Type = (RTTIType)get8(p);
        e.Data.Specific.ID = (int)get32(p);
        break;
    case U_PLACE:
        e.Data.Place.Type = (RTTIType)get8(p);
        e.Data.Place.Cell = Native_Cell((CELL)(short)get16(p));
        break;
    case U_SPECIAL:
        e.Data.Special.ID = (int)get32(p);
        e.Data.Special.Cell = Native_Cell((CELL)(short)get16(p));
        break;
    case U_OPTIONS:
        e.Data.Options.Data = Special_From_Wire(get32(p));
        break;
    case U_FRAMEINFO:
        e.Data.FrameInfo.CRC = get32(p);
        e.Data.FrameInfo.CommandCount = get16(p);
        e.Data.FrameInfo.Delay = get8(p);
        break;
    case U_TIMING:
        e.Data.Timing.DesiredFrameRate = get16(p);
        e.Data.Timing.MaxAhead = get16(p);
        break;
    case U_PROCESSTIME:
        e.Data.ProcessTime.AverageTicks = get16(p);
        break;
    case U_GENERAL:
        e.Data.General.Value = (int)get32(p);
        break;
    }
}

/* ---------------------------------------------------------------- payloads */

/* On the wire the lengths tell the two apart; here they may not (equal sizes). */
static_assert(SERIAL_PACKET % EVENT_SIZE != 0, "wire payload sizes overlap");

/*
** A settings packet has a command (100 to 107); an event packet starts with a FRAMEINFO
** event (Build_Send_Packet), whose first two bytes read as 23 + 256 * n (little-endian)
** or 23 * 256 + n (big-endian), never as such a command.
*/
static bool Is_Serial_Packet(const void* native, int len)
{
    if (len != (int)sizeof(SerialPacketType)) {
        return false;
    }
    unsigned cmd = ((const SerialPacketType*)native)->Command;
    return cmd >= SERIAL_CONNECT && cmd < SERIAL_LAST_COMMAND;
}

int To_Wire(const void* native, int len, unsigned char* out, int max)
{
    if (Is_Serial_Packet(native, len)) {
        if (max < SERIAL_PACKET) {
            return 0;
        }
        Put_Serial_Packet(out, *(const SerialPacketType*)native);
        return SERIAL_PACKET;
    }
    if (len > 0 && len % sizeof(EventClass) == 0) {
        int n = len / sizeof(EventClass);
        if (n * EVENT_SIZE > max) {
            return 0;
        }
        for (int i = 0; i < n; i++) {
            Put_Event(out + i * EVENT_SIZE, ((const EventClass*)native)[i]);
        }
        return n * EVENT_SIZE;
    }
    /*
    ** Send_FrameSync sends one event cut after its FrameInfo data; on the wire every
    ** event is EVENT_SIZE bytes, as the DOS game sends it.
    */
    if (len >= (int)offsetof(EventClass, Data) && len < (int)sizeof(EventClass)) {
        if (max < EVENT_SIZE) {
            return 0;
        }
        EventClass e;
        memset(&e, 0, sizeof(e));
        memcpy(&e, native, len);
        Put_Event(out, e);
        return EVENT_SIZE;
    }
    return 0;
}

int From_Wire(const unsigned char* wire, int len, void* native, int max)
{
    if (len == SERIAL_PACKET) {
        if (max < (int)sizeof(SerialPacketType)) {
            return 0;
        }
        Get_Serial_Packet(wire, *(SerialPacketType*)native);
        return sizeof(SerialPacketType);
    }
    if (len > 0 && len % EVENT_SIZE == 0) {
        int n = len / EVENT_SIZE;
        if (n * (int)sizeof(EventClass) > max) {
            return 0;
        }
        for (int i = 0; i < n; i++) {
            Get_Event(wire + i * EVENT_SIZE, ((EventClass*)native)[i]);
        }
        return n * sizeof(EventClass);
    }
    return 0;
}

} // namespace NullWire
