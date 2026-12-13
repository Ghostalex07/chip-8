#!/usr/bin/env python3
"""Validates a mono 16-bit 44.1 kHz WAV written by --record-audio."""

import struct
import sys


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: check_wav.py <file.wav>")
        return 2
    with open(sys.argv[1], "rb") as handle:
        data = handle.read()
    if len(data) < 44:
        print("wav: file too short")
        return 1
    if data[0:4] != b"RIFF" or data[8:12] != b"WAVE" or data[12:16] != b"fmt ":
        print("wav: bad RIFF/WAVE/fmt header")
        return 1
    fmt = struct.unpack("<HHIIHH", data[20:36])
    if fmt != (1, 1, 44100, 88200, 2, 16):
        print(f"wav: unexpected format {fmt}")
        return 1
    if data[36:40] != b"data":
        print("wav: missing data chunk")
        return 1
    size = struct.unpack("<I", data[40:44])[0]
    if len(data) != 44 + size or size % 2 != 0:
        print(f"wav: inconsistent data size {size}")
        return 1
    print(f"ok wav: {size} bytes of samples")
    return 0


if __name__ == "__main__":
    sys.exit(main())
