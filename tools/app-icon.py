#!/usr/bin/env python3
# ProsperoRadio - The app's icon as raw pixels the interface can upload.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""Convert sce_sys/icon0.png into assets/app-icon.rgba for the header.

The app links no PNG decoder, and a packaged install cannot read its own
sce_sys folder. This writes the icon, scaled down by an exact factor, as
"RGBA", width and height (little-endian u32), then the pixels top row first.
Only 8-bit, non-interlaced greyscale, RGB and RGBA PNGs are accepted, which
is what the console's icon tools write.
"""

import struct
import sys
import zlib
from pathlib import Path

CHANNELS = {0: 1, 2: 3, 4: 2, 6: 4}


def decode_png(data: bytes):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise SystemExit("not a PNG")
    at, idat, header = 8, bytearray(), None
    while at < len(data):
        (length,) = struct.unpack(">I", data[at:at + 4])
        kind = data[at + 4:at + 8]
        body = data[at + 8:at + 8 + length]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
        at += 12 + length
    if header is None:
        raise SystemExit("PNG without IHDR")
    width, height, depth, color, _, _, interlace = header
    if depth != 8 or interlace != 0 or color not in CHANNELS:
        raise SystemExit(f"unsupported PNG: depth {depth}, colour {color}, interlace {interlace}")
    channels = CHANNELS[color]
    raw = zlib.decompress(bytes(idat))
    stride = width * channels
    rows, previous, at = [], bytearray(stride), 0
    for _ in range(height):
        kind, line = raw[at], bytearray(raw[at + 1:at + 1 + stride])
        at += 1 + stride
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            corner = previous[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + left) & 0xFF
            elif kind == 2:
                line[i] = (line[i] + up) & 0xFF
            elif kind == 3:
                line[i] = (line[i] + ((left + up) >> 1)) & 0xFF
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                guess = left if pa <= pb and pa <= pc else up if pb <= pc else corner
                line[i] = (line[i] + guess) & 0xFF
        rows.append(line)
        previous = line
    rgba = []
    for line in rows:
        out = bytearray()
        for x in range(width):
            px = line[x * channels:(x + 1) * channels]
            if channels == 1:
                out += bytes((px[0], px[0], px[0], 255))
            elif channels == 2:
                out += bytes((px[0], px[0], px[0], px[1]))
            elif channels == 3:
                out += bytes((px[0], px[1], px[2], 255))
            else:
                out += px
        rgba.append(out)
    return width, height, rgba


def shrink(width, height, rows, size):
    factor = max(1, min(width, height) // size)
    w, h = width // factor, height // factor
    area = factor * factor
    out = bytearray()
    for y in range(h):
        for x in range(w):
            total = [0, 0, 0, 0]
            for dy in range(factor):
                line = rows[y * factor + dy]
                for dx in range(factor):
                    at = (x * factor + dx) * 4
                    for c in range(4):
                        total[c] += line[at + c]
            out += bytes((t + area // 2) // area for t in total)
    return w, h, bytes(out)


def main():
    if len(sys.argv) not in (3, 4):
        raise SystemExit("usage: app-icon.py <icon0.png> <out.rgba> [size]")
    size = int(sys.argv[3]) if len(sys.argv) == 4 else 128
    width, height, rows = decode_png(Path(sys.argv[1]).read_bytes())
    w, h, pixels = shrink(width, height, rows, size)
    out = Path(sys.argv[2])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b"RGBA" + struct.pack("<II", w, h) + pixels)


if __name__ == "__main__":
    main()
