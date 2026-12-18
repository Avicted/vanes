#!/usr/bin/env python3
"""Pixel-grid text -> 8 KiB CHR binary. Usage: chr.py OUT.chr SRC.txt [SRC.txt...]

Blocks start with `@INDEX WxH` (INDEX is the first 8x8 tile, 0-511; W and H are multiples of 8), followed by
H rows of W characters in 0-3. Tiles of a block are stored left-to-right, top-to-bottom. `#` starts a comment.
Tiles 0-255 are pattern table 0 (background), 256-511 pattern table 1 (sprites).
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import font

def main(dst, *srcs):
    chr_data = bytearray(8192)
    def put(t, rows):
        for y in range(8):
            chr_data[t * 16 + y] = sum((int(c) & 1) << (7 - x) for x, c in enumerate(rows[y]))
            chr_data[t * 16 + 8 + y] = sum((int(c) >> 1) << (7 - x) for x, c in enumerate(rows[y]))
    for ch in font.GLYPHS:
        put(ord(ch), font.rows(ch))
    lines = [l.split('#')[0].strip() for src in srcs for l in open(src)]
    src = ' '.join(srcs)
    i = 0
    while i < len(lines):
        if not lines[i]:
            i += 1
            continue
        head = lines[i].split()
        if not head[0].startswith('@'):
            sys.exit(f"{src}: expected @INDEX WxH, got {lines[i]!r}")
        idx = int(head[0][1:])
        w, h = map(int, head[1].split('x'))
        rows = [l for l in lines[i + 1:i + 1 + h]]
        if len(rows) != h or any(len(r) != w or set(r) - set('0123') for r in rows):
            sys.exit(f"{src}: bad block at @{idx}")
        i += 1 + h
        for ty in range(h // 8):
            for tx in range(w // 8):
                put(idx + ty * (w // 8) + tx, [rows[ty * 8 + y][tx * 8:tx * 8 + 8] for y in range(8)])
    open(dst, 'wb').write(chr_data)

if __name__ == '__main__':
    main(*sys.argv[1:])
