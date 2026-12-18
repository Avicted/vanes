#!/usr/bin/env python3
"""Converts the headless runner's PPM screenshots to 3x PNGs so they can be looked at. Usage: ppm2png.py IN.ppm OUT.png"""
import struct
import sys
import zlib


def main(src, dst, s=3):
    d = open(src, 'rb').read()
    parts = d.split(b'\n', 3)
    w, h = map(int, parts[1].split())
    px = parts[3]
    raw = b''.join(b'\0' + b''.join(px[(y // s * w + x // s) * 3:(y // s * w + x // s) * 3 + 3] for x in range(w * s))
                   for y in range(h * s))

    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(dst, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w * s, h * s, 8, 2, 0, 0, 0))
                          + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


if __name__ == '__main__':
    main(*sys.argv[1:3])
