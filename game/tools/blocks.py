#!/usr/bin/env python3
"""Block art for the map: draws every 16x16 block procedurally (fixed seed) and writes chr.py blocks.

Pixel values are palette indices 0-3; the meaning of 1-3 depends on the palette the block uses (see PAL in
main.s): 0 is always the black outline colour. Block N occupies CHR tiles BASE+4N .. BASE+4N+3.
Usage: blocks.py OUT.txt
"""
import math
import random
import sys

sys.path.insert(0, __import__('os').path.dirname(__file__))
from chr import FONT

BASE = 91
S = 16

def grid(fill):
    return [[fill] * S for _ in range(S)]

def speckle(g, rng, n, val, only=None):
    for _ in range(n):
        x, y = rng.randrange(S), rng.randrange(S)
        if only is None or g[y][x] == only:
            g[y][x] = val

def blob(g, x, y, w, h, val):
    for j in range(h):
        for i in range(w):
            # trim the corners of anything wider than two pixels
            if w > 2 and h > 2 and (i in (0, w - 1)) and (j in (0, h - 1)):
                continue
            if 0 <= x + i < S and 0 <= y + j < S:
                g[y + j][x + i] = val

def cells(rng, n):
    """Voronoi seeds, wrapped so the block tiles seamlessly."""
    pts = [(rng.randrange(S), rng.randrange(S)) for _ in range(n)]
    def owner(x, y):
        best, bi = 1e9, 0
        for i, (px, py) in enumerate(pts):
            dx = min(abs(x - px), S - abs(x - px))
            dy = min(abs(y - py), S - abs(y - py))
            d = dx * dx + dy * dy
            if d < best:
                best, bi = d, i
        return bi
    return pts, [[owner(x, y) for x in range(S)] for y in range(S)]

def rock(rng, base, border, light, n=6):
    """Cracked rock: cell borders in `border`, a highlight on each cell's top-left edge."""
    g = grid(base)
    pts, own = cells(rng, n)
    for y in range(S):
        for x in range(S):
            o = own[y][x]
            if own[y][(x + 1) % S] != o or own[(y + 1) % S][x] != o:
                g[y][x] = border
            elif own[y][(x - 1) % S] != o or own[(y - 1) % S][x] != o:
                g[y][x] = light
    return g

def box(g, x0, y0, x1, y1, val):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = val

def outline(g, x0, y0, x1, y1, val):
    for x in range(x0, x1 + 1):
        g[y0][x] = g[y1][x] = val
    for y in range(y0, y1 + 1):
        g[y][x0] = g[y][x1] = val

def make_grass(rng):
    g = grid(2)
    speckle(g, rng, 9, 3)
    speckle(g, rng, 7, 1)
    return g

def make_tall_grass(rng):
    g = make_grass(rng)
    for x, y in [(2, 6), (6, 12), (10, 5), (13, 11), (4, 14), (9, 9)]:
        for k in range(4):
            if y - k >= 0:
                g[y - k][x + (1 if k > 2 else 0)] = 3 if k else 1
        g[y][x] = 1
    return g

def make_tree(rng):
    g = make_grass(rng)
    cx = cy = 7.5
    for y in range(S):
        for x in range(S):
            d = math.hypot(x - cx, y - cy)
            if d <= 7.6:
                g[y][x] = 1
            if 6.3 < d <= 7.6:
                g[y][x] = 0
            elif d <= 6.3:
                # lit from the upper left
                lit = (x - cx) + (y - cy)
                g[y][x] = 3 if lit < -4 else 2 if lit < 2 else 1
    for x, y in [(6, 5), (9, 4), (5, 8), (10, 8), (8, 10), (7, 7)]:
        g[y][x] = 3 if (x + y) % 2 else 1
    return g

def make_water(rng):
    g = grid(2)
    for x, y in [(1, 2), (9, 1), (5, 6), (12, 7), (2, 11), (9, 13)]:
        for k in range(4):
            g[y][(x + k) % S] = 3
        g[y + 1][(x + 1) % S] = 1
        g[y + 1][(x + 2) % S] = 1
    return g

def make_sand(rng):
    g = grid(3)
    speckle(g, rng, 14, 2)
    speckle(g, rng, 5, 1)
    return g

def make_dirt(rng):
    g = grid(2)
    speckle(g, rng, 16, 1)
    speckle(g, rng, 8, 3)
    for x, y in [(3, 3), (11, 9)]:
        blob(g, x, y, 3, 2, 3)
    return g

def make_stone(rng):
    return rock(rng, 2, 1, 3, 5)

def make_coal(rng):
    g = rock(rng, 2, 1, 3, 4)
    for x, y in [(1, 2), (9, 1), (4, 9), (10, 10)]:
        blob(g, x, y, 5, 4, 0)
        g[y + 1][x + 1] = 1  # a sheen on each lump
        g[y + 1][x + 2] = 1
    return g

def make_iron(rng):
    g = rock(rng, 1, 0, 2, 5)
    for x, y in [(2, 2), (9, 3), (3, 9), (10, 10)]:
        blob(g, x, y, 4, 4, 3)
        blob(g, x + 1, y + 1, 2, 2, 2)
    return g

def make_crystal(rng):
    g = rock(rng, 1, 0, 2, 5)
    for x, y in [(3, 3), (10, 7), (4, 11)]:
        # a small diamond
        for dy in range(-2, 3):
            for dx in range(-2, 3):
                if abs(dx) + abs(dy) <= 2:
                    g[y + dy][x + dx] = 0 if abs(dx) + abs(dy) == 2 else 3
        g[y][x] = 2
    return g

def make_cave_floor(rng):
    g = grid(1)
    speckle(g, rng, 14, 2)
    speckle(g, rng, 4, 0)
    return g

def make_cave_wall(rng):
    return rock(rng, 1, 0, 1, 3)

def make_planks(rng):
    g = grid(2)
    for row in range(4):
        y = row * 4
        for x in range(S):
            g[y][x] = 3          # top highlight of each board
            g[y + 3][x] = 1      # shadow line between boards
        off = 5 if row % 2 else 11
        for k in range(1, 3):
            g[y + k][off] = 1    # board end
        g[y + 1][(off + 4) % S] = 1
        g[y + 2][(off + 7) % S] = 1
    return g

def make_bench(rng):
    g = make_dirt_floor()
    outline(g, 1, 3, 14, 13, 0)
    box(g, 2, 4, 13, 8, 3)                      # table top
    for x in range(2, 14, 3):
        g[6][x] = 2
    box(g, 2, 9, 13, 12, 1)                     # front panel
    for x in range(2, 14):
        g[9][x] = 2
    box(g, 3, 5, 5, 5, 0)                       # saw handle
    box(g, 6, 5, 9, 5, 1)                       # saw blade
    box(g, 10, 4, 12, 5, 0)                     # hammer head
    g[6][11] = 0
    return g

def make_dirt_floor():
    g = grid(2)
    return g

def make_furnace(rng):
    g = grid(1)
    outline(g, 0, 1, 15, 15, 0)
    for y in range(2, 15):
        for x in range(1, 15):
            g[y][x] = 2 if (y + (x // 4)) % 4 else 1
    for x in range(1, 15):
        g[2][x] = 3
    box(g, 4, 6, 11, 13, 0)                     # fire opening
    box(g, 5, 9, 10, 12, 1)
    for x, y in [(6, 11), (8, 10), (9, 12), (7, 12)]:
        g[y][x] = 3
    box(g, 6, 3, 9, 4, 0)                       # chimney slot
    return g

def make_torch(rng):
    g = make_dirt(rng)
    box(g, 7, 7, 8, 14, 0)
    box(g, 7, 8, 7, 14, 2)                      # stick
    g[14][8] = 0
    box(g, 6, 3, 9, 6, 0)                       # flame outline
    box(g, 7, 3, 8, 6, 3)
    g[2][7] = g[2][8] = 0
    g[3][6] = g[3][9] = 0
    g[5][7] = 2
    return g

def make_stairs(rng):
    g = rock(rng, 2, 1, 3, 4)
    outline(g, 1, 1, 14, 14, 0)
    box(g, 2, 2, 13, 13, 1)
    for i in range(4):                          # steps going down into the dark
        y = 3 + i * 3
        box(g, 3, y, 12, y, 3)
        box(g, 3, y + 1, 12, y + 1, 2)
        box(g, 3, y + 2, 12, y + 2, 0)
    return g

def make_gate(rng):
    g = rock(rng, 1, 0, 2, 4)
    outline(g, 0, 0, 15, 15, 0)
    outline(g, 2, 2, 13, 13, 3)
    box(g, 3, 3, 12, 12, 0)
    # a glowing rune
    for x, y in [(7, 4), (8, 4), (6, 5), (9, 5), (5, 6), (10, 6), (5, 7), (10, 7), (6, 8), (9, 8), (7, 9), (8, 9),
                 (7, 10), (8, 10), (7, 11), (8, 11)]:
        g[y][x] = 3
    g[7][7] = g[7][8] = g[6][7] = g[6][8] = 2
    return g

def make_brick(rng):
    g = grid(2)
    for row in range(4):
        y = row * 4
        for x in range(S):
            g[y][x] = 3 if row % 2 == 0 else 3
            g[y + 3][x] = 0
        off = 0 if row % 2 else 4
        for k in range(0, S, 8):
            for yy in range(y, y + 3):
                g[yy][(off + k) % S] = 0
        for k in range(0, S, 8):
            g[y + 1][(off + k + 2) % S] = 1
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
    # the 5x7 font at double size with a drop shadow: letter in colour 3, shadow in colour 1
    g = grid(0)
    for y, hexv in enumerate(FONT[ch].split()):
        bits = int(hexv, 16)
        for x in range(5):
            if bits >> (4 - x) & 1:
                for dy in range(2):
                    for dx in range(2):
                        yy, xx = 1 + y * 2 + dy, 2 + x * 2 + dx
                        if g[yy + 1][xx + 1] == 0:
                            g[yy + 1][xx + 1] = 1
    for y, hexv in enumerate(FONT[ch].split()):
        bits = int(hexv, 16)
        for x in range(5):
            if bits >> (4 - x) & 1:
                for dy in range(2):
                    for dx in range(2):
                        g[1 + y * 2 + dy][2 + x * 2 + dx] = 3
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
        g = fn(random.Random(1000 + n))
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
