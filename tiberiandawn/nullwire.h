/*
** The original game's null-modem wire format (C&C DOS v1.22), so that this game can play
** against a PC running the original. Layout from a recording of two DOS games, checked
** against EA's NULLCONN/NULLMGR/NOSEQCON source: see amiga/NOLLMODEM.md.
**
** Everything on the wire is little-endian and packed. The game's own structures differ
** (TARGET is 32 bits here and 16 on DOS, several enums are wider, bitfields are laid out
** by the compiler), so every field is written and read one by one.
*/
#ifndef NULLWIRE_H
#define NULLWIRE_H

#include "function.h"

namespace NullWire {

enum
{
    FRAME_START = 0xDABD,
    FRAME_VERIFY = 0xDEAF,
    FRAME_HEAD = 6,     // start, length, verify
    FRAME_TAIL = 5,     // checksum, '\r'
    HEADER_SIZE = 7,    // CommHeaderType: magic, code, packet ID
    SERIAL_PACKET = 75, // SerialPacketType
    EVENT_SIZE = 13,    // EventClass
    MAX_DATA = 512,     // largest frame data accepted
};

enum
{
    CODE_DATA_ACK = 0,
    CODE_DATA_NOACK = 1,
    CODE_ACK = 2,
};

/* NullModemConnClass::Compute_CRC: rotate left one bit, add the byte. */
unsigned Checksum(const unsigned char* data, int len);

/* Wraps data in a frame; out must hold len + FRAME_HEAD + FRAME_TAIL bytes. */
int Frame(const unsigned char* data, int len, unsigned char* out);

/*
** Collects bytes from the cable and gives back whole frames, the way the original's
** NullModemClass::Service scans for them: look for the start code, check the verify
** code, the length and the checksum, and on any error drop two bytes and look again.
*/
class Receiver
{
public:
    Receiver(void);
    void Clear(void);
    /* Adds bytes; returns how many were taken (fewer if the buffer is full). */
    int Push(const unsigned char* data, int len);
    /* Copies the next whole frame's data to out; returns its length, or 0. */
    int Pop(unsigned char* out, int max);

    unsigned BadFrames;    // verify code, length or checksum wrong
    unsigned SkippedBytes; // bytes between frames (the '\r' after each one counts)

private:
    unsigned char Buf[4096];
    int Count;
};

struct Header
{
    unsigned short Magic;
    unsigned char Code;
    unsigned int PacketID;
};

void Put_Header(unsigned char* out, const Header& h);
void Get_Header(const unsigned char* in, Header& h);

/* SerialPacketType <-> 75 bytes. */
void Put_Serial_Packet(unsigned char* out, const SerialPacketType& p);
void Get_Serial_Packet(const unsigned char* in, SerialPacketType& p);

/* EventClass <-> 13 bytes. Bytes past Used_Bytes(type) are not set by DOS (old memory). */
int Used_Bytes(int type);
void Put_Event(unsigned char* out, const EventClass& e);
void Get_Event(const unsigned char* in, EventClass& e);

/* CELL: DOS y << 6 | x; here y << MAP_CELL_MAX_X_BITS | x. */
CELL Wire_Cell(CELL cell);
CELL Native_Cell(CELL cell);

/* TARGET: DOS kind << 12 | value; here kind << TARGET_MANTISSA | value (cells converted). */
unsigned short Wire_Target(TARGET t);
TARGET Native_Target(unsigned short t);

/*
** SpecialClass as the DOS game's 32-bit bit field: bit 0 is a field the remaster dropped
** (DOS sets it by default), then the fields in the order of EA's SPECIAL.H, IsEasy at bit 1
** to IsScrollMod at bit 27. Found in GAME.EXE 1.22: its special-options dialog reads the
** same 13 fields one bit higher, and Per_Cell_Process tests IsDefenderAdvantage at bit 5.
** A DOS host sends 0x00200021: bit 0, IsDefenderAdvantage and IsTFast (the Tiberium
** option off clears IsTGrowth and IsTSpread). Bits we do not know are kept from the last
** value received.
*/
unsigned Special_To_Wire(const SpecialClass& special);
SpecialClass Special_From_Wire(unsigned bits);

/*
** The game's payloads: one SerialPacketType, or any number of EventClass (the null-modem
** game sends events uncompressed, COMM_PROTOCOL_SINGLE_NO_COMP). Tells them apart by
** length. Return the converted length, or 0 if the length fits neither.
*/
int To_Wire(const void* native, int len, unsigned char* out, int max);
int From_Wire(const unsigned char* wire, int len, void* native, int max);

} // namespace NullWire

#endif
