#!/usr/bin/env python3
"""Takes VATS Unchained's "No target" HUD message out (VATSUnchainedRD.dll, VATS Unchained 1.2.5 RD).

With "Start without a target" off, realtime VATS shows "No target" (and plays UIVATSNoTarget) when you
switch it on with nothing to target. This removes only the message: the sound and the behaviour stay.

What it changes: the call that shows the message (call rax at 0x18002cbb9, ShowHUDMessage("No target",
nullptr, true, false)) becomes a 2-byte nop. Its result isn't used, and every register it would set is
one a call may change anyway, so nothing after it notices. The bytes around it are checked first.

Works on the overlay-patched DLL (sha256 b6cecab9...791d) and on that one with the highlight patch
(sha256 15df8bbc...cc6c): the message code is the same in both. For your own use only: don't
redistribute a modified DLL.

Usage: python3 patch_notarget.py <in.dll> <out.dll>
"""
import hashlib
import struct
import sys

BASE = 0x180000000
KNOWN = {
    "b6cecab9cfc779259f3f26d0cde04b1248161b45fc7586c3978338949b8d791d": "overlay patch",
    "15df8bbca69559c7f17fd2949f0b6919987850a6b9c18366262089a2a84ccc6c": "overlay + highlight patch",
}
PATCHED = {"da944598570086121e88ee9a25e3a721d8af0bd5e70d6a372a96ac6cb3947753"}  # the highlight one, patched
AT = 0x18002CBB9
# xor edx,edx | lea rcx,"No target" | call rax | lea rcx,"UIVATSNoTarget"
BEFORE = bytes.fromhex("33d2" "488d0d57d60e00" "ffd0" "488d0d5ed60e00")
AFTER = bytes.fromhex("33d2" "488d0d57d60e00" "6690" "488d0d5ed60e00")
CTX = 9  # BEFORE starts this many bytes before AT


def file_offset(b, va):
    o = struct.unpack_from("<I", b, 0x3C)[0]
    n = struct.unpack_from("<H", b, o + 6)[0]
    osz = struct.unpack_from("<H", b, o + 20)[0]
    for i in range(n):
        h = o + 24 + osz + i * 40
        vs, sva, rs, ra = struct.unpack_from("<IIII", b, h + 8)
        if BASE + sva <= va < BASE + sva + vs:
            return va - BASE - sva + ra
    sys.exit(f"address {va:#x} isn't in the file")


def main(src, out):
    b = bytearray(open(src, "rb").read())
    sha = hashlib.sha256(b).hexdigest()
    if sha in PATCHED:
        sys.exit("already patched")
    if sha not in KNOWN:
        sys.exit(f"unknown VATSUnchainedRD.dll (sha256 {sha}): not patched")
    at = file_offset(b, AT) - CTX
    have = bytes(b[at:at + len(BEFORE)])
    if have == AFTER:
        sys.exit("already patched")
    if have != BEFORE:
        sys.exit("the bytes aren't the expected ones: not patched")
    b[at:at + len(AFTER)] = AFTER
    open(out, "wb").write(b)
    print(f"{KNOWN[sha]} -> 'No target' message removed; sha256 {hashlib.sha256(b).hexdigest()}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
