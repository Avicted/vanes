#!/usr/bin/env python3
"""Block art for the map, drawn with fixed coordinates (nothing random), plus the title logo and crack stages.

Pixel values are palette indices 0-3; the meaning of 1-3 depends on the palette the block uses (see mt_pal in
main.s): 0 is always the black outline colour. Light comes from the upper left. Block N occupies CHR tiles
BASE+4N .. BASE+4N+3. Usage: blocks.py OUT.txt
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import font

BASE = 128
S = 16


def grid(fill):
    return [[fill] * S for _ in range(S)]


def put(g, pts, v):
    for x, y in pts:
        g[y % S][x % S] = v


def box(g, x0, y0, x1, y1, v):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = v


def outline(g, x0, y0, x1, y1, v):
    for x in range(x0, x1 + 1):
        g[y0][x] = g[y1][x] = v
    for y in range(y0, y1 + 1):
        g[y][x0] = g[y][x1] = v


def tuft(g, x, y, hi=3, lo=1):
    put(g, [(x, y), (x + 2, y)], hi)
    put(g, [(x + 1, y + 1)], lo)


def stone(g, x0, y0, w, h, body, hi, lo):
    """One bevelled cobble: highlight on the top and left rim, shadow on the bottom and right, corners rounded."""
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            g[y % S][x % S] = body
    for x in range(x0, x0 + w - 1):
        g[y0 % S][x % S] = hi
    for y in range(y0, y0 + h - 1):
        g[y % S][x0 % S] = hi
    for x in range(x0, x0 + w):
        g[(y0 + h - 1) % S][x % S] = lo
    for y in range(y0, y0 + h):
        g[y % S][(x0 + w - 1) % S] = lo
    g[y0 % S][x0 % S] = lo
    g[y0 % S][(x0 + w - 1) % S] = lo
    g[(y0 + h - 1) % S][x0 % S] = lo


COURSES = [  # (y, height, [(x, width) ...]): three staggered rows of cobbles that tile seamlessly
    (0, 5, [(0, 6), (6, 5), (11, 5)]),
    (5, 6, [(0, 3), (3, 6), (9, 7)]),
    (11, 5, [(0, 5), (5, 6), (11, 5)]),
]


def cobbles(body, hi, lo, courses=COURSES):
    g = grid(lo)
    for y, h, stones in courses:
        for x, w in stones:
            stone(g, x, y, w, h, body, hi, lo)
    return g


def lump(g, x, y, w, h, body, hi, edge):
    """An ore lump: outlined, body colour, a highlight on its upper left."""
    for j in range(h):
        for i in range(w):
            if w > 2 and h > 2 and i in (0, w - 1) and j in (0, h - 1):
                continue
            g[(y + j) % S][(x + i) % S] = edge if (i in (0, w - 1) or j in (0, h - 1)) else body
    g[(y + 1) % S][(x + 1) % S] = hi
    if w > 3:
        g[(y + 1) % S][(x + 2) % S] = hi


def make_grass():
    g = grid(2)
    for x, y in [(2, 2), (10, 1), (6, 8), (12, 10), (2, 12)]:
        tuft(g, x, y)
    return g


def make_tall_grass():
    g = grid(2)
    for cx, cy in [(3, 5), (11, 4), (7, 11), (14, 12), (1, 14)]:
        put(g, [(cx - 2, cy - 3), (cx - 1, cy - 2), (cx + 1, cy - 2), (cx + 2, cy - 3), (cx, cy - 3), (cx, cy - 2)], 3)
        put(g, [(cx - 1, cy - 1), (cx, cy - 1), (cx + 1, cy - 1)], 3)
        put(g, [(cx - 1, cy), (cx, cy), (cx + 1, cy)], 1)
    return g


def make_tree():
    g = grid(2)
    for x, y in [(1, 1), (13, 2), (1, 13), (14, 14)]:
        tuft(g, x, y)
    clumps = [(5.0, 6.0, 4.6), (10.4, 5.4, 4.9), (8.0, 9.6, 5.2), (4.6, 10.2, 3.2), (11.6, 10.4, 3.4)]

    def depth(x, y):
        best, bi = -99, 0
        for i, (cx, cy, r) in enumerate(clumps):
            d = r - math.hypot(x + 0.5 - cx, y + 0.5 - cy)
            if d > best:
                best, bi = d, i
        return best, bi

    inside = [[depth(x, y)[0] > 0 for x in range(S)] for y in range(S)]
    for y in range(S):  # a cast shadow on the grass, down and to the right
        for x in range(S):
            if not inside[y][x] and ((x > 0 and y > 1 and inside[y - 2][x - 1]) or (x > 1 and y > 0 and inside[y - 1][x - 2])):
                g[y][x] = 1
    for y in range(S):
        for x in range(S):
            d, i = depth(x, y)
            if d <= 0:
                continue
            cx, cy, r = clumps[i]
            lit = ((x + 0.5 - cx) + (y + 0.5 - cy)) / r
            v = 3 if lit < -0.45 else 2 if lit < 0.25 else 1
            if d < 1.2 and lit > -0.2:
                v = 1                        # a dark crease where two clumps meet
            g[y][x] = v
    for y in range(S):                       # black outline round the silhouette
        for x in range(S):
            if inside[y][x] and any(not (0 <= x + dx < S and 0 <= y + dy < S) or not inside[y + dy][x + dx]
                                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                g[y][x] = 0
    put(g, [(5, 5), (6, 5), (9, 4), (10, 4), (7, 8), (4, 9)], 3)
    return g


def make_water():
    g = grid(2)
    for x, y in [(1, 2), (9, 0), (5, 7), (12, 6), (0, 12), (8, 12)]:
        put(g, [(x, y + 1), (x + 1, y), (x + 2, y), (x + 3, y + 1)], 3)
        put(g, [(x + 1, y + 1), (x + 2, y + 1)], 1)
    return g


def make_sand():
    g = grid(3)
    for x, y in [(1, 2), (9, 1), (4, 7), (11, 8), (2, 13), (9, 12)]:
        put(g, [(x, y), (x + 1, y), (x + 2, y + 1), (x + 3, y + 1)], 2)
    put(g, [(6, 4), (14, 4), (13, 14), (6, 10), (0, 9)], 1)
    return g


def make_dirt():
    g = grid(2)
    put(g, [(2, 1), (11, 2), (7, 5), (14, 7), (4, 9), (10, 11), (1, 14), (13, 14)], 1)
    put(g, [(3, 2), (12, 3), (8, 6), (5, 10), (11, 12)], 1)
    for x, y in [(3, 4), (11, 8), (6, 13)]:      # pebbles
        put(g, [(x, y), (x + 1, y)], 3)
        put(g, [(x + 1, y + 1), (x + 2, y), (x + 2, y + 1)], 1)
    return g


def make_stone():
    g = cobbles(2, 3, 1)
    put(g, [(2, 2), (12, 8), (8, 13), (3, 3)], 1)                               # pits
    put(g, [(8, 2), (13, 12)], 3)                                              # chips
    return g


def make_coal():
    g = cobbles(2, 3, 1)
    for x, y in [(1, 1), (9, 2), (4, 6), (11, 9), (2, 12)]:
        lump(g, x, y, 4, 3, 0, 3, 0)
    return g


def make_iron():
    g = cobbles(1, 2, 0)
    for x, y in [(1, 1), (9, 1), (4, 6), (11, 7), (1, 11), (9, 11)]:
        lump(g, x, y, 3, 3, 2, 3, 3)
        put(g, [(x + 1, y + 1)], 3)
        put(g, [(x + 2, y + 2)], 2)
    return g


GEM = ["..00..",
       ".0330.",
       "033320",
       "033220",
       ".0220.",
       "..00.."]


def make_crystal():
    g = cobbles(1, 2, 0)
    for gx, gy in [(1, 0), (9, 2), (3, 8), (10, 10)]:
        for j, row in enumerate(GEM):
            for i, c in enumerate(row):
                if c != '.':
                    g[(gy + j) % S][(gx + i) % S] = int(c)
    return g


def make_cave_floor():
    g = grid(2)
    for x, y in [(2, 1), (10, 3), (5, 8), (13, 10), (1, 13), (8, 14)]:
        put(g, [(x, y), (x + 1, y)], 1)
    put(g, [(6, 2), (12, 6), (3, 5), (9, 11), (15, 14), (4, 11)], 3)
    return g


def make_cave_wall():
    return cobbles(1, 2, 0)


def make_planks():
    g = grid(2)
    for row in range(4):
        y = row * 4
        box(g, 0, y, 15, y, 3)                   # lit top edge of the board
        box(g, 0, y + 3, 15, y + 3, 0)           # seam
        off = 3 if row % 2 else 10
        put(g, [(off, y + 1), (off, y + 2)], 1)  # where the boards butt
        put(g, [((off + 5) % S, y + 1), ((off + 8) % S, y + 2)], 1)   # grain
        put(g, [((off + 2) % S, y + 1), ((off + 12) % S, y + 1)], 3)   # nails
    return g


def make_bench():
    g = grid(2)
    put(g, [(1, 14), (2, 14), (13, 14), (14, 14)], 1)
    outline(g, 1, 3, 14, 13, 0)
    box(g, 2, 4, 13, 8, 3)                       # the top, lit
    box(g, 2, 9, 13, 12, 1)                      # the apron, shaded
    box(g, 2, 9, 13, 9, 2)
    put(g, [(4, 11), (4, 12), (11, 11), (11, 12)], 0)   # legs showing through
    put(g, [(x, 7) for x in range(2, 14)], 2)    # board lines
    box(g, 3, 5, 6, 5, 0)                        # a saw lying on it
    box(g, 3, 6, 6, 6, 1)
    put(g, [(7, 5), (7, 6)], 0)
    box(g, 9, 4, 11, 5, 0)                       # a hammer
    put(g, [(10, 6), (10, 7)], 0)
    return g


def make_furnace():
    g = grid(1)
    outline(g, 0, 0, 15, 15, 0)
    for y in range(1, 15):
        for x in range(1, 15):
            g[y][x] = 2 if (y + (x // 4)) % 4 else 1   # stone courses
    box(g, 1, 1, 14, 1, 3)
    box(g, 4, 5, 11, 13, 0)                      # the mouth
    box(g, 5, 8, 10, 12, 1)
    box(g, 6, 9, 9, 12, 2)
    put(g, [(7, 10), (8, 10), (7, 11), (8, 11), (8, 9), (7, 12)], 3)   # fire
    box(g, 6, 2, 9, 3, 0)                        # the flue
    return g


def make_torch():
    g = grid(1)
    put(g, [(2, 2), (13, 3), (3, 13), (12, 12)], 2)
    box(g, 7, 7, 8, 14, 0)                       # stick
    box(g, 7, 8, 7, 14, 2)
    box(g, 6, 2, 9, 6, 0)                        # flame outline
    box(g, 7, 3, 8, 6, 3)
    put(g, [(7, 2), (8, 2), (6, 3), (9, 3)], 0)
    put(g, [(7, 5), (8, 5), (7, 6), (8, 6)], 2)
    put(g, [(7, 3), (8, 4)], 3)
    return g


def make_stairs():
    g = cobbles(2, 3, 1)
    outline(g, 1, 1, 14, 14, 0)
    box(g, 2, 2, 13, 13, 1)
    for i in range(4):                           # steps going down into the dark
        y = 3 + i * 3
        box(g, 3, y, 12, y, 3)
        box(g, 3, y + 1, 12, y + 1, 2)
        box(g, 3, y + 2, 12, y + 2, 0)
    return g


def make_gate():
    g = cobbles(1, 2, 0)
    outline(g, 0, 0, 15, 15, 0)
    outline(g, 2, 2, 13, 13, 3)
    box(g, 3, 3, 12, 12, 0)
    for x, y in [(7, 4), (8, 4), (6, 5), (9, 5), (5, 6), (10, 6), (5, 7), (10, 7), (6, 8), (9, 8), (7, 9), (8, 9),
                 (7, 10), (8, 10), (7, 11), (8, 11)]:
        g[y][x] = 3                              # a glowing rune
    put(g, [(7, 7), (8, 7), (7, 6), (8, 6)], 2)
    return g


def make_brick():
    g = grid(0)
    for row in range(4):
        y = row * 4
        off = 0 if row % 2 else 4
        for k in (0, 8):
            x0 = (off + k) % S
            for j in range(3):
                for i in range(7):
                    g[y + j][(x0 + 1 + i) % S] = 2
            for i in range(7):
                g[y][(x0 + 1 + i) % S] = 3
                g[y + 2][(x0 + 1 + i) % S] = 1
    return g


BLOCKS = [
    ('grass', make_grass), ('tall grass', make_tall_grass), ('tree', make_tree), ('water', make_water),
    ('sand', make_sand), ('dirt', make_dirt), ('stone', make_stone), ('coal ore', make_coal),
    ('iron ore', make_iron), ('crystal ore', make_crystal), ('cave floor', make_cave_floor),
    ('cave wall', make_cave_wall), ('planks', make_planks), ('workbench', make_bench),
    ('furnace', make_furnace), ('torch', make_torch), ('stairs', make_stairs), ('core gate', make_gate),
    ('stone brick', make_brick),
]

LOGO = 'HOLWDEP'
LOGO_BASE = BASE + 4 * len(BLOCKS)


def logo_letter(ch):
    """The font's letter at double size: colour 3 on top, colour 2 lower down, a colour 1 drop shadow."""
    g = grid(0)
    on = set()
    for y, row in enumerate(font.GLYPHS[ch]):
        for x, c in enumerate(row):
            if c == '#':
                for dy in range(2):
                    for dx in range(2):
                        on.add((2 + x * 2 + dx, 1 + y * 2 + dy))
    for x, y in on:
        if (x + 1, y + 1) not in on and x + 1 < S and y + 1 < S:
            g[y + 1][x + 1] = 1
    for x, y in on:
        g[y][x] = 3 if y < 9 else 2
    return g


def crack(stage):
    # cracks spreading from the middle of the block, in colour 3, for the sprite tiles
    rng = random.Random(77)
    g = grid(0)
    for _ in range(stage * 2):
        x, y = 8, 8
        dx, dy = rng.choice([(1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)])
        for _ in range(2 + stage * 2):
            if 0 <= x < S and 0 <= y < S:
                g[y][x] = 3
            x += dx
            y += dy
            if rng.random() < 0.4:
                dx, dy = rng.choice([(1, 0), (-1, 0), (0, 1), (0, -1)])
    return g


def main(dst):
    out = ["# generated by tools/blocks.py, do not edit"]
    for n, (name, fn) in enumerate(BLOCKS):
        g = fn()
        out.append(f"@{BASE + 4 * n} 16x16   # {n}: {name}")
        out += ["".join(map(str, row)) for row in g]
        out.append("")
    for n, ch in enumerate(LOGO):
        out.append(f"@{LOGO_BASE + 4 * n} 16x16   # logo {ch}")
        out += ["".join(map(str, row)) for row in logo_letter(ch)]
        out.append("")
    for n in range(3):
        out.append(f"@{324 + 4 * n} 16x16   # {68 + 4 * n}: crack stage {n + 1}")
        out += ["".join(map(str, row)) for row in crack(n + 1)]
        out.append("")
    open(dst, "w").write("\n".join(out))


if __name__ == '__main__':
    main(sys.argv[1])
