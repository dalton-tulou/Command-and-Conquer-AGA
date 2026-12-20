#!/usr/bin/env python3
"""
Patches a COPY of DOS C&C v1.22's GAME.NEW so that every rand() call writes where it was
called from to LPT1: the top WORDS words of the stack, each minus the address of a fixed
point in the patch, 4 bytes little-endian; the return addresses are among them. DOSBox-X with "parallel1=file file:<path>" saves them; read them with
--read. For finding which code in the original draws which random numbers (amiga/NULLMODEM.md).

Usage: dos-rand-patch.py <GAME.NEW to patch in place>
       dos-rand-patch.py --read <lpt file> <the unpatched GAME.NEW>   (prints each call site)

Only for GAME.NEW of C&C DOS v1.22 (English): the offsets below are checked first.
"""
import struct
import sys

LE = 0x384AC          # LE header
OBJ1_FILE = 0x658A4   # file offset of the code object's first page
RAND = 0xF1153        # rand(): call seed pointer, imul 0x41C64E6D, add 0x3039, >> 16 & 0x7FFF
SEEDPTR = 0xF114D     # returns the address of rand's seed
RAND_BYTES = bytes.fromhex("e8f5ffffff85c07418" "69106d4ec641" "81c239300000")
CAVE = OBJ1_FILE + 0xAC470  # past the code object's end (vsize 0xAC467), in its last page


WORDS = 16  # stack words sent per call: the return addresses are among them


def code(cave):
    c = bytearray()
    c += bytes.fromhex("5152505653")         # push ecx, edx, eax, esi, ebx
    c += bytes.fromhex("e800000000")         # call next
    mark = cave + len(c)                     # next:
    c += bytes.fromhex("59")                 # pop ecx
    c += bytes.fromhex("8d742414")           # lea esi, [esp+20]   rand's return address
    c += bytes([0xB3, WORDS])                # mov bl, WORDS
    outer = len(c)
    c += bytes.fromhex("8b16" "29ca" "83c604")  # mov edx, [esi] ; sub edx, ecx ; add esi, 4
    c += bytes.fromhex("b704")               # mov bh, 4
    inner = len(c)
    c += bytes.fromhex("88d0" "52")          # mov al, dl ; push edx
    c += bytes.fromhex("66ba7803ee")         # mov dx, 0x378 ; out dx, al
    c += bytes.fromhex("66ba7a03")           # mov dx, 0x37A
    c += bytes.fromhex("b00dee" "b00cee")    # strobe on, off
    c += bytes.fromhex("5a" "c1ea08")        # pop edx ; shr edx, 8
    c += bytes.fromhex("fecf")               # dec bh
    c += bytes([0x75, (inner - (len(c) + 2)) & 0xFF])  # jnz inner
    c += bytes.fromhex("fecb")               # dec bl
    c += bytes([0x75, (outer - (len(c) + 2)) & 0xFF])  # jnz outer
    c += bytes.fromhex("5b5e585a59")         # pop ebx, esi, eax, edx, ecx
    at = cave + len(c)
    c += b"\xe8" + struct.pack("<i", SEEDPTR - (at + 5))  # call seed pointer
    c += bytes.fromhex("69106d4ec641" "81c239300000" "8910" "89d0" "c1e810" "25ff7f0000" "c3")
    return bytes(c), mark


def patch(name):
    d = bytearray(open(name, "rb").read())
    assert d[LE:LE + 2] == b"LE", "not the expected GAME.NEW"
    assert bytes(d[RAND:RAND + len(RAND_BYTES)]) == RAND_BYTES, "rand() not where expected"
    body, mark = code(CAVE)
    assert not any(d[CAVE:CAVE + len(body)]), "no room after the code object"
    d[CAVE:CAVE + len(body)] = body
    d[RAND:RAND + 5] = b"\xe9" + struct.pack("<i", CAVE - (RAND + 5))
    objtab = LE + struct.unpack("<I", d[LE + 0x40:LE + 0x44])[0]
    vsize = struct.unpack("<I", d[objtab:objtab + 4])[0]
    assert vsize == 0xAC467
    d[objtab:objtab + 4] = struct.pack("<I", CAVE - OBJ1_FILE + len(body))
    open(name, "wb").write(d)
    print("patched %s: rand -> 0x%x, mark 0x%x" % (name, CAVE, mark))


def read(lpt, game):
    """Prints each call: the call instructions (file offsets) found on the stack, innermost first."""
    _, mark = code(CAVE)
    d = open(game, "rb").read()
    end = OBJ1_FILE + 0xAC467
    raw = open(lpt, "rb").read()
    size = 4 * WORDS
    for n in range(len(raw) // size):
        chain = []
        for k in range(WORDS):
            delta = struct.unpack("<i", raw[n * size + 4 * k:n * size + 4 * k + 4])[0]
            ret = mark + delta
            if OBJ1_FILE + 5 <= ret < end and d[ret - 5] == 0xE8:
                chain.append("%x" % (ret - 5))
        print(n, " ".join(chain))


if __name__ == "__main__":
    if sys.argv[1] == "--read":
        read(sys.argv[2], sys.argv[3])
    else:
        patch(sys.argv[1])
