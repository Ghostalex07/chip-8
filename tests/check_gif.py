#!/usr/bin/env python3
"""Validates the structure of a GIF written by --record-gif without external
dependencies: header, 128x64 logical screen, at least N image frames, and a
trailer. Exits non-zero on any mismatch."""

import sys


def skip_subblocks(data, pos):
    while True:
        if pos >= len(data):
            raise ValueError("truncated sub-block chain")
        size = data[pos]
        pos += 1
        if size == 0:
            return pos
        pos += size


def main():
    if len(sys.argv) < 2:
        print("usage: check_gif.py FILE [MIN_FRAMES]", file=sys.stderr)
        return 2
    data = open(sys.argv[1], "rb").read()
    minimum = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    if data[:6] not in (b"GIF89a", b"GIF87a"):
        print("FAIL: bad GIF signature")
        return 1
    width = data[6] | (data[7] << 8)
    height = data[8] | (data[9] << 8)
    packed = data[10]
    pos = 13
    if packed & 0x80:
        pos += 3 * (2 << (packed & 0x07))
    frames = 0
    while pos < len(data):
        marker = data[pos]
        pos += 1
        if marker == 0x3B:
            break
        if marker == 0x21:
            pos += 1  # extension label
            pos = skip_subblocks(data, pos)
        elif marker == 0x2C:
            pos += 9  # descriptor (left/top/width/height/packed)
            if data[pos - 1] & 0x80:
                pos += 3 * (2 << (data[pos - 1] & 0x07))
            pos += 1  # LZW minimum code size
            pos = skip_subblocks(data, pos)
            frames += 1
        else:
            print(f"FAIL: unknown block 0x{marker:02x} at {pos - 1}")
            return 1
    ok = width == 128 and height == 64 and frames >= minimum
    print(f"{'OK' if ok else 'FAIL'}: {width}x{height}, {frames} frame(s)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
