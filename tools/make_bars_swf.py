#!/usr/bin/env python3
"""Writes res/interface/ExitWoundBars.swf: an empty ActionScript 3 movie, 1920x1080, one frame.

Exit Wound draws the black bars on it at runtime (Flash's graphics API, called from the plugin), so the
movie itself holds nothing: no shapes, no code. Run:  python3 tools/make_bars_swf.py
"""
import struct
import sys
from pathlib import Path


def rect(xmin, xmax, ymin, ymax):
    """SWF RECT: 5-bit field size, then four signed values in twips, padded to a byte."""
    vals = [xmin, xmax, ymin, ymax]
    nbits = max(max(v.bit_length() for v in vals) + 1, 1)  # signed
    bits = format(nbits, "05b") + "".join(format(v & ((1 << nbits) - 1), f"0{nbits}b") for v in vals)
    bits += "0" * (-len(bits) % 8)
    return bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits), 8))


def tag(code, payload=b""):
    assert len(payload) < 63
    return struct.pack("<H", (code << 6) | len(payload)) + payload


def build():
    body = rect(0, 1920 * 20, 0, 1080 * 20)       # stage size in twips
    body += struct.pack("<H", 30 << 8)             # 30 fps (8.8 fixed point)
    body += struct.pack("<H", 1)                   # one frame
    body += tag(69, struct.pack("<I", 0x08))       # FileAttributes: ActionScript 3
    body += tag(9, b"\x00\x00\x00")                # SetBackgroundColor: black (the plugin makes it transparent)
    body += tag(1)                                 # ShowFrame
    body += tag(0)                                 # End
    version = 10
    return b"FWS" + bytes([version]) + struct.pack("<I", 8 + len(body)) + body


if __name__ == "__main__":
    out = Path(__file__).resolve().parent.parent / "res" / "interface" / "ExitWoundBars.swf"
    data = build()
    out.write_bytes(data)
    print(f"wrote {out} ({len(data)} bytes)")
    sys.exit(0)
