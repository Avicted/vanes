#!/usr/bin/env python3
"""Pixel-grid text -> 8 KiB CHR binary.

Blocks start with `@INDEX WxH` (INDEX is the first 8x8 tile, 0-511; W and H are multiples of 8), followed by
H rows of W characters in 0-3. Tiles of a block are stored left-to-right, top-to-bottom. `#` starts a comment.
Tiles 0-255 are pattern table 0 (background), 256-511 pattern table 1 (sprites).
"""
import sys

def main(src, dst):
    chr_data = bytearray(8192)
    lines = [l.split('#')[0].strip() for l in open(src)]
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
                t = idx + ty * (w // 8) + tx
                for y in range(8):
                    row = rows[ty * 8 + y][tx * 8:tx * 8 + 8]
                    lo = sum((int(c) & 1) << (7 - x) for x, c in enumerate(row))
                    hi = sum((int(c) >> 1) << (7 - x) for x, c in enumerate(row))
                    chr_data[t * 16 + y] = lo
                    chr_data[t * 16 + 8 + y] = hi
    open(dst, 'wb').write(chr_data)

if __name__ == '__main__':
    main(*sys.argv[1:3])
