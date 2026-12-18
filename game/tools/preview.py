#!/usr/bin/env python3
"""Renders the CHR art in the palettes of main.s to PNG sheets so it can be looked at.
Usage: preview.py TILES.chr OUTDIR   (writes blocks.png, font.png, sprites.png)"""
import os
import re
import sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
# 2C02 colours used by the game: index -> RGB (approximate NTSC palette)
RGB = {0x00: (84, 84, 84), 0x01: (0, 30, 116), 0x02: (8, 16, 144), 0x03: (48, 0, 136), 0x04: (68, 0, 100), 0x05: (92, 0, 48),
       0x06: (84, 4, 0), 0x07: (60, 24, 0), 0x08: (32, 42, 0), 0x09: (8, 58, 0), 0x0A: (0, 64, 0), 0x0B: (0, 60, 0),
       0x0C: (0, 50, 60), 0x0F: (0, 0, 0), 0x10: (152, 150, 152), 0x11: (8, 76, 196), 0x12: (48, 50, 236),
       0x13: (92, 30, 228), 0x14: (136, 20, 176), 0x15: (160, 20, 100), 0x16: (152, 34, 32), 0x17: (120, 60, 0),
       0x18: (84, 90, 0), 0x19: (40, 114, 0), 0x1A: (8, 124, 0), 0x1B: (0, 118, 40), 0x1C: (0, 102, 120),
       0x20: (236, 238, 236), 0x21: (76, 154, 236), 0x22: (120, 124, 236), 0x23: (176, 98, 236), 0x24: (228, 84, 236),
       0x25: (236, 88, 180), 0x26: (236, 106, 100), 0x27: (212, 136, 32), 0x28: (160, 170, 0), 0x29: (116, 196, 0),
       0x2A: (76, 208, 32), 0x2B: (56, 204, 108), 0x2C: (56, 180, 204), 0x30: (236, 238, 236), 0x31: (168, 204, 236),
       0x32: (188, 188, 236), 0x33: (212, 178, 236), 0x34: (236, 174, 236), 0x35: (236, 174, 212), 0x36: (236, 180, 176),
       0x37: (228, 196, 144), 0x38: (204, 210, 120), 0x39: (180, 222, 120), 0x3A: (168, 226, 144), 0x3B: (152, 226, 180),
       0x3C: (160, 214, 228)}


def load(path):
    d = open(path, 'rb').read()
    out = []
    for t in range(512):
        out.append([[((d[t * 16 + y] >> (7 - x)) & 1) | (((d[t * 16 + 8 + y] >> (7 - x)) & 1) << 1) for x in range(8)]
                    for y in range(8)])
    return out


def palettes():
    src = open(os.path.join(HERE, '..', 'src', 'main.s')).read()
    nums = [int(v.strip('$'), 16) for v in re.findall(r'\$([0-9A-Fa-f]{2})', src[src.index('palette:'):src.index('.segment "VECTORS"')])]
    return [nums[i:i + 4] for i in range(0, 32, 4)]


def tile_rows(tiles, idx, w, h):
    """w x h tiles starting at idx, laid out like chr.py does: left to right, top to bottom."""
    rows = []
    for ty in range(h):
        for y in range(8):
            rows.append(sum((tiles[idx + ty * w + tx][y] for tx in range(w)), []))
    return rows


def paint(im, ox, oy, rows, pal, scale):
    for y, row in enumerate(rows):
        for x, v in enumerate(row):
            c = RGB.get(pal[v], (255, 0, 255))
            for j in range(scale):
                for i in range(scale):
                    im.putpixel((ox + x * scale + i, oy + y * scale + j), c)


def main(chr_path, outdir):
    tiles, pals = load(chr_path), palettes()
    src = open(os.path.join(HERE, '..', 'src', 'main.s')).read()
    mt_pal = [int(v) for v in re.search(r'mt_pal:\s*\.byte\s+([\d,\s]+)', src).group(1).replace(' ', '').split(',')]
    sc = 4
    im = Image.new('RGB', (len(mt_pal) * 18 * sc // 2 + 8, 2 * 18 * sc + 8), (60, 20, 60))
    for n, p in enumerate(mt_pal):
        paint(im, 4 + (n % 10) * 17 * sc, 4 + (n // 10) * 17 * sc, tile_rows(tiles, 128 + 4 * n, 2, 2), pals[p], sc)
    im.save(os.path.join(outdir, 'blocks.png'))
    # the logo, then tiles 0-127 as text in palette 3
    im = Image.new('RGB', (16 * 8 * 3, 8 * 8 * 3 + 8 * 8), (0, 0, 0))
    for t in range(128):
        paint(im, (t % 16) * 8 * 3, (t // 16) * 8 * 3, tiles[t], pals[3], 3)
    for n in range(7):
        paint(im, n * 16 * 3, 8 * 8 * 3, tile_rows(tiles, 128 + 4 * 19 + 4 * n, 2, 2), pals[2], 3)
    im.save(os.path.join(outdir, 'font.png'))
    # sprites: (first tile - 256, width in tiles, height in tiles, palette)
    SPR = [(0, 2, 2, 4), (4, 2, 2, 4), (8, 2, 2, 4), (12, 2, 2, 4), (24, 2, 2, 6), (28, 2, 2, 6), (40, 2, 2, 6),
           (32, 2, 2, 7), (36, 2, 2, 7), (60, 2, 2, 7), (64, 2, 2, 7), (48, 2, 4, 6), (16, 1, 2, 7), (18, 2, 1, 7)]
    im = Image.new('RGB', (len(SPR) * 17 * 3 + 8, 4 * 8 * 3 + 8), (70, 110, 70))
    for n, (t, w, h, p) in enumerate(SPR):
        paint(im, 4 + n * 17 * 3, 4, tile_rows(tiles, 256 + t, w, h), pals[p], 3)
    im.save(os.path.join(outdir, 'sprites.png'))


if __name__ == '__main__':
    main(*sys.argv[1:3])
