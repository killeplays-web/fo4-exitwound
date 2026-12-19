#!/usr/bin/env python3
"""Adds the highlight clear to an overlay-patched VATSUnchainedRD.dll (VATS Unchained 1.2.5 RD).

Input: the overlay patch (sha256 b6cecab9cfc7...791d, which has VATSUnchained_SetOverlayHidden).
Code:  highlight.S, assembled at 0x180153160 (see build commands at the bottom).

What it changes:
  - SetOverlayHidden(true) first runs VATS Unchained's own ClearHighlight (0x180024e00): the highlight is
    unregistered from the game and, with none left, the game's highlight effect is switched off.
  - The call to ClearHighlight right before VATS Unchained creates a highlight (0x18002e573) goes through a
    gate: while hidden (and renewed within 5 s), no highlight is created; otherwise exactly as before.
  - The export VATSUnchained_SetOverlayHidden points at the new wrapper.
Every byte that's replaced is checked first. For your own use only: don't redistribute a modified DLL.

Usage: python3 patch_highlight.py <overlay-patched.dll> <highlight.bin> <out.dll>
"""
import hashlib
import struct
import sys

BASE = 0x180000000
WANT = "b6cecab9cfc779259f3f26d0cde04b1248161b45fc7586c3978338949b8d791d"


def main(src, code, out):
    b = bytearray(open(src, "rb").read())
    if hashlib.sha256(b).hexdigest() != WANT:
        sys.exit("not the overlay-patched VATSUnchainedRD.dll this was made for")
    blob = open(code, "rb").read()
    o = struct.unpack_from("<I", b, 0x3C)[0]
    n = struct.unpack_from("<H", b, o + 6)[0]
    osz = struct.unpack_from("<H", b, o + 20)[0]
    opt = o + 24
    secs = {}
    for i in range(n):
        h = opt + osz + i * 40
        name = b[h:h + 8].rstrip(b"\0").decode()
        vs, va, rs, ra = struct.unpack_from("<IIII", b, h + 8)
        secs[name] = (h, vs, va, rs, ra)

    def off(rva):
        for h, vs, va, rs, ra in secs.values():
            if va <= rva < va + max(vs, rs):
                return rva - va + ra
        raise ValueError(hex(rva))

    # 1) the code, into the free part of .xwfix
    h, vs, va, rs, ra = secs[".xwfix"]
    at = 0x153160
    if at + len(blob) > va + rs or any(b[off(at):off(at) + len(blob)]) and any(x not in (0, 0xCC) for x in b[off(at):off(at) + len(blob)]):
        sys.exit("no free room in .xwfix")
    b[off(at):off(at) + len(blob)] = blob
    struct.pack_into("<I", b, h + 8, rs)  # VirtualSize: the whole raw section now
    # 2) the call before highlight creation -> CreateGate (0x180153180)
    site = 0x2E573
    p = off(site)
    rel = struct.unpack_from("<i", b, p + 1)[0]
    if b[p] != 0xE8 or site + 5 + rel != 0x24E00:
        sys.exit("highlight creation call isn't where it should be")
    struct.pack_into("<i", b, p + 1, 0x153180 - (site + 5))
    # 3) the export -> SetOverlayHidden2 (0x180153160)
    e = off(struct.unpack_from("<I", b, opt + 112)[0])
    nf, nn, af, an, ao = struct.unpack_from("<IIIII", b, e + 20)
    done = False
    for i in range(nn):
        nr = struct.unpack_from("<I", b, off(an) + 4 * i)[0]
        name = bytes(b[off(nr):b.index(b"\0", off(nr))]).decode()
        if name == "VATSUnchained_SetOverlayHidden":
            ordinal = struct.unpack_from("<H", b, off(ao) + 2 * i)[0]
            slot = off(af) + 4 * ordinal
            if struct.unpack_from("<I", b, slot)[0] != 0x153060:
                sys.exit("export isn't the expected one")
            struct.pack_into("<I", b, slot, 0x153160)
            done = True
    if not done:
        sys.exit("VATSUnchained_SetOverlayHidden export not found")
    open(out, "wb").write(b)
    print("wrote", out, hashlib.sha256(b).hexdigest())


if __name__ == "__main__":
    main(*sys.argv[1:4])

# build the code:
#   as --64 -o hl.o highlight.S
#   ld -m elf_x86_64 -Ttext=0x180153160 -e _start --defsym=ClearHighlight=0x180024e00 --defsym=SetOverlayHidden=0x180153060 \
#      --defsym=SkipCreate=0x18002e5fe --defsym=hidden=0x180154000 --defsym=lastBeat=0x180154008 \
#      --defsym=GetTickCount64_iat=0x1800bc160 -o hl.elf hl.o
#   objcopy -O binary -j .text hl.elf highlight.bin
