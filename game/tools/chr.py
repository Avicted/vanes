#!/usr/bin/env python3
"""Pixel-grid text -> 8 KiB CHR binary. Usage: chr.py OUT.chr SRC.txt [SRC.txt...]

Blocks start with `@INDEX WxH` (INDEX is the first 8x8 tile, 0-511; W and H are multiples of 8), followed by
H rows of W characters in 0-3. Tiles of a block are stored left-to-right, top-to-bottom. `#` starts a comment.
Tiles 0-255 are pattern table 0 (background), 256-511 pattern table 1 (sprites).
"""
import sys

# 5x7 font, one string of seven hex rows per character, drawn at tile = ASCII code in colour 3.
FONT = {
    'A': '0E 11 11 1F 11 11 11', 'B': '1E 11 11 1E 11 11 1E', 'C': '0E 11 10 10 10 11 0E',
    'D': '1E 11 11 11 11 11 1E', 'E': '1F 10 10 1E 10 10 1F', 'F': '1F 10 10 1E 10 10 10',
    'G': '0E 11 10 17 11 11 0F', 'H': '11 11 11 1F 11 11 11', 'I': '0E 04 04 04 04 04 0E',
    'J': '07 02 02 02 02 12 0C', 'K': '11 12 14 18 14 12 11', 'L': '10 10 10 10 10 10 1F',
    'M': '11 1B 15 15 11 11 11', 'N': '11 11 19 15 13 11 11', 'O': '0E 11 11 11 11 11 0E',
    'P': '1E 11 11 1E 10 10 10', 'Q': '0E 11 11 11 15 12 0D', 'R': '1E 11 11 1E 14 12 11',
    'S': '0F 10 10 0E 01 01 1E', 'T': '1F 04 04 04 04 04 04', 'U': '11 11 11 11 11 11 0E',
    'V': '11 11 11 11 11 0A 04', 'W': '11 11 11 15 15 15 0A', 'X': '11 11 0A 04 0A 11 11',
    'Y': '11 11 11 0A 04 04 04', 'Z': '1F 01 02 04 08 10 1F',
    '0': '0E 11 13 15 19 11 0E', '1': '04 0C 04 04 04 04 0E', '2': '0E 11 01 02 04 08 1F',
    '3': '1F 02 04 02 01 11 0E', '4': '02 06 0A 12 1F 02 02', '5': '1F 10 1E 01 01 11 0E',
    '6': '06 08 10 1E 11 11 0E', '7': '1F 01 02 04 08 08 08', '8': '0E 11 11 0E 11 11 0E',
    '9': '0E 11 11 0F 01 02 0C',
    '/': '01 01 02 04 08 10 10', '.': '00 00 00 00 00 0C 0C', ',': '00 00 00 00 0C 04 08',
    '!': '04 04 04 04 04 00 04', '?': '0E 11 01 02 04 00 04', ':': '00 0C 0C 00 0C 0C 00',
    '-': '00 00 00 1F 00 00 00', "'": '0C 04 08 00 00 00 00', '+': '00 04 04 1F 04 04 00',
    '>': '08 04 02 01 02 04 08', '<': '0A 1F 1F 1F 0E 04 00',
}

def main(dst, *srcs):
    chr_data = bytearray(8192)
    for ch, rows in FONT.items():
        for y, hexv in enumerate(rows.split()):
            b = int(hexv, 16) << 2
            chr_data[ord(ch) * 16 + y] = b
            chr_data[ord(ch) * 16 + 8 + y] = b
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
                t = idx + ty * (w // 8) + tx
                for y in range(8):
                    row = rows[ty * 8 + y][tx * 8:tx * 8 + 8]
                    lo = sum((int(c) & 1) << (7 - x) for x, c in enumerate(row))
                    hi = sum((int(c) >> 1) << (7 - x) for x, c in enumerate(row))
                    chr_data[t * 16 + y] = lo
                    chr_data[t * 16 + 8 + y] = hi
    open(dst, 'wb').write(chr_data)

if __name__ == '__main__':
    main(*sys.argv[1:])
