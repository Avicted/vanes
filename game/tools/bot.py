#!/usr/bin/env python3
"""Plays Hollowdeep from the title screen to the win screen, like a player would: it only presses buttons and looks at
the game's memory (through `vanes-headless --stdio`). Every frame's buttons go into a replay file that the window
frontend can play back (`vanes ROM --replay FILE`).

Usage: bot.py ROM LABELS HEADLESS WORLD.inc OUT.replay
"""
import collections
import re
import subprocess
import sys

A, B, SEL, START, UP, DOWN, LEFT, RIGHT = 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80
DIRS = {UP: (0, -1), DOWN: (0, 1), LEFT: (-1, 0), RIGHT: (1, 0)}
(GRASS, TALL, TREE, WATER, SAND, DIRT, STONE, COAL, IRON, CRYSTAL, CFLOOR, CWALL, PLANKS, BENCH, FURNACE, TORCH,
 STAIRS, GATE, BRICK) = range(19)
SOLID = {TREE, WATER, STONE, COAL, IRON, CRYSTAL, CWALL, PLANKS, BENCH, FURNACE, GATE, BRICK}
(WOOD, STONE_I, COAL_I, IRON_I, CRYSTAL_I, PLANK, INGOT, TORCH_I, MEAT, COOKED, DIRT_I, SAND_I, BENCH_I,
 FURNACE_I) = range(1, 15)
R_PLANK, R_BENCH, R_WOODPICK, R_WOODSWORD, R_STONEPICK, R_STONESWORD, R_FURNACE, R_BAR, R_COOK, R_IRONPICK, \
    R_IRONSWORD, R_GEMPICK = 0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12
NREC = 13
WORLD = 0x6000
SURF = (96, 52, 0)
CAVE = (64, 39, 96 * 52)
MAX_FRAMES = 400000


class Respawn(Exception):
    """The hero died and is back at the start: replan from what is in the pockets."""


class Game:
    def __init__(self, rom, labels, headless, consts):
        self.lab = {}
        for line in open(labels):
            f = line.split()
            if f[0] == 'al':
                self.lab[f[2][1:]] = int(f[1], 16)
        self.c = consts
        self.p = subprocess.Popen([headless, rom, '--stdio'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
                                  bufsize=1)
        self.p.stdout.readline()  # the cartridge line
        self.pad = 0
        self.log = bytearray()
        self.world = None
        self.refresh()

    # --- the emulator ---
    def cmd(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        return self.p.stdout.readline().strip()

    def peek(self, addr, n=1):
        return bytes.fromhex(self.cmd(f"peek {addr:x} {n}"))

    def hold(self, mask):
        if mask != self.pad:
            self.cmd(f"pad {mask:02x}")
            self.pad = mask

    def run(self, n=1, mask=None):
        if mask is not None:
            self.hold(mask)
        self.cmd(f"run {n}")
        self.log += bytes([self.pad]) * n
        if len(self.log) > MAX_FRAMES:
            raise SystemExit("bot: out of frames")

    def tap(self, mask, gap=1):
        self.run(1, mask)
        self.run(gap, 0)

    # --- looking at the game ---
    def refresh(self):
        zp = self.peek(0, 0x80)
        for n in ('hero_x', 'hero_y', 'hero_dir', 'hp', 'pick', 'sword', 'sel', 'gx', 'gy', 'state', 'phase', 'cur',
                  'flags', 'mine_prog'):
            setattr(self, n, zp[self.lab[n]])
        self.inv = self.peek(self.lab['inv'], 16)
        e = self.lab['e_type']
        raw = self.peek(e, 16 * 7)
        self.ents = [dict(type=raw[i], x=raw[16 + i], y=raw[32 + i], hp=raw[48 + i], aux=raw[96 + i])
                     for i in range(12) if raw[i]]
        if self.state == 4:
            self.revive()

    def revive(self):
        while self.state == 4:
            self.tap(START, 3)
            self.state = self.peek(self.lab['state'])[0]
        self.hold(0)
        self.run(20, 0)
        self.world = None
        self.refresh()
        raise Respawn()

    def cave(self):
        return self.gy >= 5

    def dims(self):
        return CAVE if self.cave() else SURF

    def load_world(self):
        if self.world is None:
            self.world = self.peek(WORLD, 96 * 52 + 64 * 39)
        return self.world

    def block(self, x, y):
        w, h, base = self.dims()
        return self.load_world()[base + y * w + x]

    def cellpos(self):
        gy = self.gy - (5 if self.cave() else 0)
        return self.gx * 16 + ((self.hero_x + 8) >> 4), gy * 13 + ((self.hero_y + 12) >> 4)

    def walkable(self, x, y, allow=()):
        w, h, base = self.dims()
        if not (0 <= x < w and 0 <= y < h):
            return False
        b = self.block(x, y)
        return b not in SOLID and (b != STAIRS or (x, y) in allow)

    def bfs(self, goals, allow=()):
        """Distances from the hero over walkable blocks, and the way back (parents)."""
        start = self.cellpos()
        dist = {start: 0}
        parent = {}
        todo = collections.deque([start])
        goals = set(goals)
        if start in goals:
            return start, dist, parent
        while todo:
            x, y = todo.popleft()
            for dx, dy in DIRS.values():
                n = (x + dx, y + dy)
                if n not in dist and self.walkable(*n, allow):
                    dist[n] = dist[(x, y)] + 1
                    parent[n] = (x, y)
                    if n in goals:
                        return n, dist, parent
                    todo.append(n)
        return None, dist, parent

    # --- moving ---
    def screen_origin(self):
        return (self.hero_x >> 4) * 16, (self.hero_y >> 4) * 16

    def step_cell(self, d, timeout=80):
        """Walks one block in direction d (a button mask), lined up so the 12-pixel body fits."""
        dx, dy = DIRS[d]
        cx, cy = self.cellpos()
        want = (cx + dx, cy + dy)
        for _ in range(timeout):
            self.refresh()
            self.react()
            cur = self.cellpos()
            if cur == want:
                self.hold(0)
                return True
            if cur != (cx, cy):
                cx, cy = cur  # knocked about: carry on from wherever this is
                want = (cx + dx, cy + dy)
            # line up on the other axis first
            lx, ly = (cx % 16) * 16, (cy % 13) * 16
            if dx and self.hero_y != ly:
                self.run(1, UP if self.hero_y > ly else DOWN)
            elif dy and self.hero_x != lx:
                self.run(1, LEFT if self.hero_x > lx else RIGHT)
            else:
                self.run(1, d)
        self.hold(0)
        return False

    def follow(self, path):
        for a, b in zip(path, path[1:]):
            d = {v: k for k, v in DIRS.items()}[(b[0] - a[0], b[1] - a[1])]
            if not self.step_cell(d):
                return False
        return True

    def path_to(self, goals, allow=()):
        hit, dist, parent = self.bfs(goals, allow)
        if hit is None:
            return None
        path = [hit]
        while path[-1] in parent:
            path.append(parent[path[-1]])
        return path[::-1]

    def goto(self, goals, allow=()):
        for _ in range(6):
            self.refresh()
            path = self.path_to(goals, allow)
            if path is None:
                return False
            if len(path) == 1 or self.follow(path):
                return True
        return False

    # --- fighting ---
    def foes(self):
        out = []
        for e in self.ents:
            hostile = e['type'] in (2, 3) or (e['type'] == 1 and e['aux'] == 1)
            if hostile:
                out.append(e)
        return out

    def react(self):
        """Swing at whatever is close; eat when hurt; pick up food and hearts on the way."""
        if self.hp <= 3 and (self.inv[COOKED] or self.inv[MEAT]):
            self.eat()
        near = [e for e in self.foes() if abs(e['x'] - self.hero_x) < 26 and abs(e['y'] - self.hero_y) < 26]
        for _ in range(40):
            if not near:
                break
            e = min(near, key=lambda e: abs(e['x'] - self.hero_x) + abs(e['y'] - self.hero_y))
            dx, dy = e['x'] - self.hero_x, e['y'] - self.hero_y
            face = (RIGHT if dx > 0 else LEFT) if abs(dx) >= abs(dy) else (DOWN if dy > 0 else UP)
            self.run(1, face)
            self.run(1, B)
            self.run(10, 0)
            self.refresh_light()
            near = [e for e in self.foes() if abs(e['x'] - self.hero_x) < 26 and abs(e['y'] - self.hero_y) < 26]
        self.hold(0)

    def refresh_light(self):
        zp = self.peek(0, 0x80)
        for n in ('hero_x', 'hero_y', 'hp', 'state'):
            setattr(self, n, zp[self.lab[n]])
        e = self.lab['e_type']
        raw = self.peek(e, 16 * 7)
        self.ents = [dict(type=raw[i], x=raw[16 + i], y=raw[32 + i], hp=raw[48 + i], aux=raw[96 + i])
                     for i in range(12) if raw[i]]
        if self.state == 4:
            self.revive()

    def eat(self):
        it = COOKED if self.inv[COOKED] else MEAT
        self.select(it)
        self.tap(A, 2)
        self.refresh()

    # --- items ---
    def select(self, item):
        for _ in range(16):
            self.refresh()
            if self.sel == item:
                return True
            self.tap(SEL, 2)
        return False

    def mine_at(self, x, y):
        """Stands next to the block (x, y), faces it and holds B until it is gone."""
        w, h, base = self.dims()
        before = self.block(x, y)
        goals = [(x + dx, y + dy) for dx, dy in DIRS.values()
                 if self.walkable(x + dx, y + dy) and (x + dx) // 16 == x // 16 and (y + dy) // 13 == y // 13]
        if not goals or not self.goto(goals):
            return False
        cx, cy = self.cellpos()
        d = {v: k for k, v in DIRS.items()}.get((x - cx, y - cy))
        if d is None:                   # pushed off the spot on the way (a hit): try again
            return False
        addr = WORLD + base + y * w + x
        for i in range(400):
            self.run(1, B | d)
            if i % 4 == 3:
                self.refresh_light()
                self.react_light()
                if self.peek(addr)[0] != before:
                    break
        self.hold(0)
        self.run(2, 0)
        self.world = None
        self.refresh()
        return self.block(x, y) != before

    def react_light(self):
        if any(abs(e['x'] - self.hero_x) < 26 and abs(e['y'] - self.hero_y) < 26 for e in self.foes()):
            self.hold(0)
            self.react()

    def find(self, kinds, item=None):
        """The nearest block of the given kinds that can be reached: (x, y)."""
        w, h, base = self.dims()
        world = self.load_world()
        cells = [(i % w, i // w) for i in range(w * h) if world[base + i] in kinds]
        if not cells:
            return None
        _, dist, _ = self.bfs([])
        best, where = None, None
        for x, y in cells:
            for dx, dy in DIRS.values():
                if (x + dx) // 16 != x // 16 or (y + dy) // 13 != y // 13:
                    continue  # the game can only reach a block on the screen the hero stands on
                d = dist.get((x + dx, y + dy))
                if d is not None and (best is None or d < best):
                    best, where = d, (x, y)
        return where

    def collect(self, item, n, kinds):
        fails = 0
        while True:
            self.refresh()
            if self.inv[item] >= n:
                return True
            target = self.find(kinds)
            if target is None or fails > 6:
                return False
            if not self.mine_at(*target):
                fails += 1

    # --- crafting ---
    def near(self, block):
        """A block of this kind within two blocks of the hero on the same screen (what the game checks)."""
        cx, cy = self.cellpos()
        for y in range(cy - 2, cy + 3):
            for x in range(cx - 2, cx + 3):
                if (x // 16, y // 13) == (cx // 16, cy // 13) and self.walkable(x, y, ()) is not None:
                    w, h, base = self.dims()
                    if 0 <= x < w and 0 <= y < h and self.block(x, y) == block:
                        return True
        return False

    def craft(self, rec, times=1):
        self.hold(0)
        before = list(self.inv)
        self.tap(START, 4)
        self.refresh()
        if self.state != 2:
            return False
        while self.cur != rec:
            up = (self.cur - rec) % NREC
            self.tap(UP if up <= NREC // 2 else DOWN, 3)
            self.refresh()
        for _ in range(times):
            self.tap(A, 3)
            self.run(4, 0)
        self.tap(B, 4)
        self.run(6, 0)
        self.refresh()
        return list(self.inv) != before or self.pick or self.sword

    def free_side(self):
        cx, cy = self.cellpos()
        for d, (dx, dy) in DIRS.items():
            x, y = cx + dx, cy + dy
            if self.walkable(x, y) and (x // 16, y // 13) == (cx // 16, cy // 13) and self.block(x, y) not in (STAIRS,):
                yield d, (x, y)

    def place(self, item, block):
        for d, (x, y) in list(self.free_side()):
            self.select(item)
            self.tap(d, 2)
            self.tap(A, 3)
            self.world = None
            if self.block(x, y) == block:
                self.refresh()
                self.align()
                return True
        return False

    def align(self):
        cx, cy = self.cellpos()
        lx, ly = (cx % 16) * 16, (cy % 13) * 16
        for _ in range(12):
            self.refresh_light()
            if self.hero_x == lx and self.hero_y == ly:
                break
            if self.hero_x != lx:
                self.run(1, LEFT if self.hero_x > lx else RIGHT)
            else:
                self.run(1, UP if self.hero_y > ly else DOWN)
        self.hold(0)
        self.refresh()

    def station(self, block):
        """Makes sure a workbench or furnace is within reach, placing one if needed."""
        self.refresh()
        self.world = None
        if self.near(block):
            return True
        if block == BENCH:
            if not self.inv[BENCH_I]:
                self.need_planks(4)
                self.craft(R_BENCH)
            return self.place(BENCH_I, BENCH)
        self.station(BENCH)
        if not self.inv[FURNACE_I]:
            self.craft(R_FURNACE)
        return self.place(FURNACE_I, FURNACE)

    def need_planks(self, n):
        self.refresh()
        while self.inv[PLANK] < n:
            if not self.inv[WOOD]:
                if not self.collect(WOOD, 4, {TREE}):
                    return False
            want = min(self.inv[WOOD], (n - self.inv[PLANK] + 1) // 2)
            self.craft(R_PLANK, max(want, 1))
            self.refresh()
        return True

    # --- the plan ---
    def say(self, text):
        print(f"bot: frame {len(self.log):6d}  {text}  [pick {self.pick} sword {self.sword} hp {self.hp} inv {list(self.inv)[1:]}]", file=sys.stderr)

    def go_level(self, cave):
        self.refresh()
        if self.cave() == cave:
            return True
        c = self.c
        stairs = (c['CAVE_ST_TX'], c['CAVE_ST_TY']) if self.cave() else (
            c['SURF_ST_GX'] * 16 + c['SURF_ST_TX'], c['SURF_ST_GY'] * 13 + c['SURF_ST_TY'])
        self.world = None
        ok = self.goto([stairs], allow=[stairs])
        self.run(30, 0)
        self.world = None
        self.refresh()
        return ok

    def progress(self):
        self.refresh()
        if self.pick < 1:
            self.say("wood pickaxe")
            self.go_level(False)
            self.need_planks(7)
            self.station(BENCH)
            self.craft(R_WOODPICK)
        self.refresh()
        if self.pick < 2:
            self.say("stone pickaxe")
            self.go_level(False)
            self.collect(STONE_I, 14, {STONE})
            self.need_planks(7)
            self.station(BENCH)
            self.craft(R_STONEPICK)
            self.craft(R_STONESWORD)
        self.refresh()
        if self.pick < 3:
            self.say("iron pickaxe")
            self.go_level(False)
            self.collect(COAL_I, 8, {COAL})
            self.collect(IRON_I, 3, {IRON})
            self.collect(STONE_I, 8, {STONE})
            self.need_planks(8)
            self.station(BENCH)
            self.station(FURNACE)
            self.refresh()
            self.craft(R_BAR, min(self.inv[IRON_I], self.inv[COAL_I]))
            self.craft(R_IRONPICK)
        self.refresh()
        if self.pick < 4:
            self.say("crystal pickaxe")
            self.need_planks(6)
            self.go_level(True)
            self.collect(CRYSTAL_I, 3, {CRYSTAL})
            self.collect(IRON_I, 2, {IRON})
            self.collect(COAL_I, 2, {COAL})
            self.collect(STONE_I, 6, {CWALL, STONE})
            self.station(BENCH)
            self.station(FURNACE)
            self.refresh()
            self.craft(R_BAR, 2)
            self.craft(R_GEMPICK)
        self.refresh()
        if not self.flags & 8:
            self.say("the core")
            self.go_level(True)
            self.boss()

    def boss(self):
        gate = (3 * 16 + 1, 2 * 13 + 7)
        self.world = None
        if self.block(*gate) == GATE:
            if not self.mine_at(*gate):
                return
            self.say("gate open")
        self.goto([(gate[0] + 4, gate[1])])
        for _ in range(3000):
            self.refresh()
            if self.state == 5:
                return
            bosses = [e for e in self.ents if e['type'] == 11]
            if not bosses:
                self.run(5, 0)
                continue
            b = bosses[0]
            if self.hp <= 3 and (self.inv[COOKED] or self.inv[MEAT]):
                self.eat()
            tx, ty = b['x'] + 8, min(max(b['y'] + 22, 50), 190)
            if abs(self.hero_y - ty) > 3:
                self.run(1, DOWN if self.hero_y < ty else UP)
            elif abs(self.hero_x - tx) > 8:
                self.run(1, RIGHT if self.hero_x < tx else LEFT)
            else:
                self.run(1, UP)
                self.run(1, B)
                self.run(6, 0)

    def play(self):
        self.run(30, 0)
        self.tap(START, 4)
        self.run(40, 0)
        deaths = 0
        while True:
            try:
                self.progress()
                self.refresh()
                if self.state == 5:
                    self.say("the Core Guardian is down")
                    self.run(120, 0)
                    return True
            except Respawn:
                deaths += 1
                self.say(f"fell ({deaths}) pick={self.pick} sword={self.sword} hp={self.hp} inv={list(self.inv)}")
                if deaths > 12:
                    return False


def consts(path):
    out = {}
    for line in open(path):
        m = re.match(r'(\w+) = (\d+)', line)
        if m:
            out[m.group(1)] = int(m.group(2))
    return out


def main():
    rom, labels, headless, world_inc, out = sys.argv[1:6]
    g = Game(rom, labels, headless, consts(world_inc))
    ok = g.play()
    open(out, 'wb').write(bytes(g.log))
    g.p.stdin.write("quit\n")
    g.p.stdin.flush()
    print(f"bot: {'won' if ok else 'gave up'} after {len(g.log)} frames ({len(g.log) / 60 / 60:.1f} min)",
          file=sys.stderr)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
