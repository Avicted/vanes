#!/usr/bin/env python3
"""World generator -> ca65 include: run-length screens, spawn lists, warps and the screen grid.

Surface: 6x4 screens (grid gx 0-5, gy 0-3). Caves: 4x3 screens (grid gx 0-3, gy 5-7). A screen is 16x13 blocks.
Everything comes from a seed; the seed is retried until the world passes its sanity checks (reachable stairs, trees,
stone and ores near the start). Usage: world.py OUT.inc [PREVIEW.png]
"""
import random
import sys

W, H = 16, 13
SW, SH = 6, 4          # surface screens
CW, CH = 4, 3          # cave screens
# block ids, see tools/blocks.py
(GRASS, TALL, TREE, WATER, SAND, DIRT, STONE, COAL, IRON, CRYSTAL, CFLOOR, CWALL, PLANKS, BENCH, FURNACE,
 TORCH, STAIRS, GATE, BRICK) = range(19)
SOLID = {TREE, WATER, STONE, COAL, IRON, CRYSTAL, CWALL, PLANKS, BENCH, FURNACE, GATE, BRICK}
E_SLIME, E_WOLF, E_CULT, E_KEY, E_BOSS = 1, 2, 3, 9, 11

def noise(rng, w, h, cell):
    """Smooth value noise in 0..1 on a w x h grid (bilinear between random lattice points)."""
    gw, gh = w // cell + 2, h // cell + 2
    lat = [[rng.random() for _ in range(gw)] for _ in range(gh)]
    out = [[0.0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            fx, fy = x / cell, y / cell
            ix, iy = int(fx), int(fy)
            tx, ty = fx - ix, fy - iy
            tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
            a = lat[iy][ix] * (1 - tx) + lat[iy][ix + 1] * tx
            b = lat[iy + 1][ix] * (1 - tx) + lat[iy + 1][ix + 1] * tx
            out[y][x] = a * (1 - ty) + b * ty
    return out

def reachable(g, sx, sy):
    h, w = len(g), len(g[0])
    seen = {(sx, sy)}
    todo = [(sx, sy)]
    while todo:
        x, y = todo.pop()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < w and 0 <= ny < h and (nx, ny) not in seen and g[ny][nx] not in SOLID:
                seen.add((nx, ny))
                todo.append((nx, ny))
    return seen

def reach_count(g, seen, kind):
    """Blocks of `kind` the hero can mine from where he can walk, standing on the same screen as the block."""
    n = 0
    for y in range(len(g)):
        for x in range(len(g[0])):
            if g[y][x] == kind and any((x + dx, y + dy) in seen and (x + dx) // W == x // W and (y + dy) // H == y // H
                                       for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                n += 1
    return n

def carve_gaps(g, sw, sh, open_id):
    """Clear a 4-cell gap where two screens meet so the hero can always cross."""
    for sy in range(sh):
        for sx in range(sw):
            x0, y0 = sx * W, sy * H
            for k in range(4):
                if sx + 1 < sw:
                    for xx in (x0 + W - 2, x0 + W - 1, x0 + W, x0 + W + 1):
                        if g[y0 + 5 + k][xx] in SOLID:
                            g[y0 + 5 + k][xx] = open_id
                if sy + 1 < sh:
                    for yy in (y0 + H - 2, y0 + H - 1, y0 + H, y0 + H + 1):
                        if g[yy][x0 + 6 + k] in SOLID:
                            g[yy][x0 + 6 + k] = open_id

def seal_edges(g, sw, sh):
    """Where two screens meet, a block that is open on one side and solid on the other would let the hero walk off one
    screen and arrive inside a wall. Make both sides alike: the open block takes the solid one's id."""
    for sx in range(1, sw):
        for y in range(sh * H):
            a, b = g[y][sx * W - 1], g[y][sx * W]
            if (a in SOLID) != (b in SOLID):
                g[y][sx * W - 1 if a not in SOLID else sx * W] = b if a not in SOLID else a
    for sy in range(1, sh):
        for x in range(sw * W):
            a, b = g[sy * H - 1][x], g[sy * H][x]
            if (a in SOLID) != (b in SOLID):
                if a not in SOLID:
                    g[sy * H - 1][x] = b
                else:
                    g[sy * H][x] = a

def surface(rng):
    w, h = SW * W, SH * H
    elev = noise(rng, w, h, 14)
    moist = noise(rng, w, h, 10)
    detail = noise(rng, w, h, 3)
    g = [[GRASS] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            e = elev[y][x] * 0.8 + detail[y][x] * 0.2
            m, d = moist[y][x], detail[y][x]
            edge = min(x, y, w - 1 - x, h - 1 - y)
            if edge < 2 or e < 0.30:
                g[y][x] = WATER
            elif e < 0.35:
                g[y][x] = SAND
            elif e > 0.70:
                r = rng.random()
                g[y][x] = COAL if r < 0.07 else IRON if (r < 0.11 and e > 0.76) else STONE
            elif m > 0.56 and d > 0.42 and rng.random() < 0.7:
                g[y][x] = TREE
            elif m > 0.42 and rng.random() < 0.18:
                g[y][x] = TALL
            elif rng.random() < 0.025:
                g[y][x] = DIRT
    return g

def caves(rng):
    w, h = CW * W, CH * H
    g = [[CWALL] * w for _ in range(h)]
    def carve(cx, cy, r):
        for y in range(cy - r, cy + r + 1):
            for x in range(cx - r, cx + r + 1):
                if 1 <= x < w - 1 and 1 <= y < h - 1:
                    g[y][x] = CFLOOR
    def tunnel(x0, y0, x1, y1):
        x, y = x0, y0
        while (x, y) != (x1, y1):
            if rng.random() < 0.5 and x != x1 or y == y1:
                x += 1 if x1 > x else -1
            else:
                y += 1 if y1 > y else -1
            carve(x, y, 1)
    centres = {(sx, sy): (sx * W + 8, sy * H + 7) for sx in range(CW) for sy in range(CH)}
    # a random spanning tree over the 12 screens plus a few extra links
    order = [(0, 0)]
    links = []
    todo = [(sx, sy) for sx in range(CW) for sy in range(CH) if (sx, sy) != (0, 0)]
    while todo:
        c = rng.choice(todo)
        nbr = [o for o in order if abs(o[0] - c[0]) + abs(o[1] - c[1]) == 1]
        if nbr:
            links.append((rng.choice(nbr), c))
            order.append(c)
            todo.remove(c)
    for _ in range(3):
        a = rng.choice(order)
        b = rng.choice([o for o in order if abs(o[0] - a[0]) + abs(o[1] - a[1]) == 1])
        links.append((a, b))
    for a, b in links:
        tunnel(*centres[a], *centres[b])
    for sx in range(CW):
        for sy in range(CH):
            cx, cy = centres[(sx, sy)]
            carve(cx + rng.randint(-2, 2), cy + rng.randint(-1, 1), rng.randint(2, 3))
    return g, links

def ore(g, rng, sx0, sy0, w, h):
    """Ores in cave walls; rarer and richer further from the entrance screen (sx0, sy0)."""
    for y in range(len(g)):
        for x in range(len(g[0])):
            if g[y][x] != CWALL:
                continue
            near = [(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))]
            if not any(0 <= a < len(g[0]) and 0 <= b < len(g) and g[b][a] == CFLOOR for a, b in near):
                continue
            dist = abs(x // W - sx0) + abs(y // H - sy0)
            r = rng.random()
            if r < 0.07:
                g[y][x] = COAL
            elif r < 0.07 + 0.02 * dist:
                g[y][x] = IRON
            elif dist >= 3 and r < 0.12 + 0.02 * dist:
                g[y][x] = CRYSTAL

def build(seed):
    rng = random.Random(seed)
    s = surface(rng)
    # start clearing in screen (1,2): hero stands at block (7,11) of the start screen
    start = (1, 2)
    hx, hy = start[0] * W + 7, start[1] * H + 11
    for y in range(hy - 3, hy + 3):
        for x in range(hx - 4, hx + 5):
            if 0 <= y < len(s) and s[y][x] != GRASS:
                s[y][x] = GRASS
    for x, y in [(hx, hy - 4), (hx - 5, hy - 3), (hx + 5, hy - 2), (hx - 4, hy - 5), (hx + 4, hy - 6), (hx + 6, hy + 1)]:
        s[y][x] = TREE
    carve_gaps(s, SW, SH, GRASS)
    c, links = caves(rng)
    carve_gaps(c, CW, CH, CFLOOR)
    ore(c, rng, 0, 0, CW, CH)
    # stairs: down in a stone outcrop on a surface screen, up in the first cave screen
    spots = [(x, y) for y in range(2, len(s) - 2) for x in range(2, len(s[0]) - 2)
             if s[y][x] == STONE and s[y + 1][x] not in SOLID and (x // W, y // H) != start
             and 1 <= x % W < W - 1 and 1 <= y % H < H - 2]   # not on a screen edge: seal_edges would turn it to stone
    if not spots:
        return None
    sx, sy = rng.choice(spots)
    s[sy][sx] = STAIRS
    cx, cy = 8, 5
    c[cy][cx] = STAIRS
    for y in range(cy + 1, cy + 3):
        for x in range(cx - 1, cx + 2):
            c[y][x] = CFLOOR
    # the core gate: a one-block neck into the boss chamber in the far corner screen
    bx0, by0 = (CW - 1) * W, (CH - 1) * H
    for y in range(by0 + 3, by0 + 12):
        for x in range(bx0 + 3, bx0 + 13):
            c[y][x] = CFLOOR
    for x in range(bx0 - 3, bx0 + 3):
        c[by0 + 7][x] = CFLOOR
    for dy in (-1, 1, -2, 2):
        for x in range(bx0 - 3, bx0 + 3):
            if dy in (-1, 1):
                c[by0 + 7 + dy][x] = CWALL
    c[by0 + 7][bx0 + 1] = GATE
    gate = (by0 // H * CW + bx0 // W, (by0 + 7) % H * W + (bx0 + 1) % W)
    seal_edges(s, SW, SH)
    seal_edges(c, CW, CH)
    # checks: stairs reachable from the start; wood, stone, coal, iron on the near surface
    seen = reachable(s, hx, hy)
    if not any((sx + dx, sy + dy) in seen for dx, dy in ((0, 1), (1, 0), (-1, 0), (0, -1))):
        return None
    flat = [v for row in s for v in row]
    if flat.count(TREE) < 60 or flat.count(COAL) < 8 or flat.count(IRON) < 3 or flat.count(WATER) < 100:
        return None
    if reach_count(s, seen, IRON) < 4 or reach_count(s, seen, COAL) < 8 or reach_count(s, seen, STONE) < 20:
        return None  # the first tools must be makeable from what can be walked to
    seen_c = reachable(c, cx, cy + 1)
    if reach_count(c, seen_c, CRYSTAL) < 4 or reach_count(c, seen_c, IRON) < 4 or reach_count(c, seen_c, COAL) < 4:
        return None  # the crystal pickaxe must be makeable from what can be walked to
    return s, c, (sx, sy), (cx, cy), start, (hx, hy), gate

def pack(cells):
    """One byte per run: (run-1) << 5 | block, runs of up to 8."""
    out, i = [], 0
    while i < len(cells):
        j = i
        while j < len(cells) and cells[j] == cells[i] and j - i < 8:
            j += 1
        out.append(((j - i - 1) << 5) | cells[i])
        i = j
    return out

def main(dst, png=None):
    res = None
    seed = 0
    while res is None:
        seed += 1
        res = build(seed)
    s, c, st, cst, start, hero, gate = res
    cells = [v for row in s for v in row] + [v for row in c for v in row]
    data = pack(cells)
    L = ["; generated by tools/world.py, do not edit",
         f"START_GX = {start[0]}", f"START_GY = {start[1]}",
         f"SURF_ST_GX = {st[0] // W}", f"SURF_ST_GY = {st[1] // H}",
         f"SURF_ST_TX = {st[0] % W}", f"SURF_ST_TY = {st[1] % H}",
         f"CAVE_ST_TX = {cst[0]}", f"CAVE_ST_TY = {cst[1]}",
         f"WORLD_CELLS = {len(cells)}", "world_data:"]
    for i in range(0, len(data), 16):
        L.append("\t.byte " + ", ".join(map(str, data[i:i + 16])))
    open(dst, "w").write("\n".join(L) + "\n")
    print(f"world.py: seed {seed}, {len(data)} bytes packed", file=sys.stderr)
    if png:
        from PIL import Image  # optional preview
        col = {GRASS: (60, 140, 50), TALL: (40, 110, 40), TREE: (20, 70, 30), WATER: (40, 80, 200), SAND: (220, 200, 130),
               DIRT: (140, 90, 50), STONE: (130, 130, 130), COAL: (30, 30, 30), IRON: (210, 150, 90),
               CRYSTAL: (90, 220, 240), CFLOOR: (60, 55, 60), CWALL: (25, 22, 28), STAIRS: (255, 255, 0), GATE: (255, 0, 255)}
        def draw(g):
            im = Image.new("RGB", (len(g[0]), len(g)))
            im.putdata([col.get(v, (255, 0, 0)) for row in g for v in row])
            return im.resize((len(g[0]) * 3, len(g) * 3), Image.NEAREST)
        a, b = draw(s), draw(c)
        out = Image.new("RGB", (max(a.width, b.width), a.height + b.height + 6))
        out.paste(a, (0, 0))
        out.paste(b, (0, a.height + 6))
        out.save(png)

if __name__ == '__main__':
    main(*sys.argv[1:3])
