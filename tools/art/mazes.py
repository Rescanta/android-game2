#!/usr/bin/env python3
"""Designs the maze collection of the LABYRINTH levels -> SourceArt/Mazes (text, pictures, solutions, README).

Mazes 2-48 of the game are these (GAME_LEVELS, `--game`). Seeded, so a rerun gives the same mazes. Every maze starts as a random spanning tree, is
improved by simulated annealing (long way out + many DEEP wrong turnings), then gets extra openings (loops) that
hardly shorten the way out, chosen so that keeping a hand on the left or right wall never leads to the exit.
Each text file is read back in and solved again from scratch before the README is written (`check`).

    tools/art/mazes.py [name ...] all mazes, or only the named ones (~10 minutes for all)
    tools/art/mazes.py --draw     only the pictures, dots and README again, from the text files
    tools/art/mazes.py --game     only Source/AndroidGame2/World/LabyrinthSketches.inl (what the game is compiled with), from the text files
    tools/art/mazes.py --rank     how hard each maze of the game is, easiest first (-> LabyrinthRules::MazeOrder)
    tools/art/mazes.py --check    only solve the existing text files again
"""
import itertools
import math
import random
import sys
from collections import deque
from multiprocessing import Pool
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[2] / "SourceArt" / "Mazes"
E, S, W, N = 0, 1, 2, 3  # row 0 is the top of the picture
DX, DY = (1, 0, -1, 0), (0, 1, 0, -1)
ARROWS = ">v<^"
ARROW = {ARROWS[d]: d for d in range(4)}
FALL = 4  # the "direction" of a fall through a hole in the floor


class Maze:
    def __init__(self, w, h, floors=1):
        self.w, self.h, self.floors = w, h, floors
        n = w * h * floors
        self.solid = [False] * n
        self.nbr = [[-1] * 4 for _ in range(n)]   # the cell on the other side, walled off or not
        self.open = [[False] * 4 for _ in range(n)]
        self.stairs = []                          # (lower cell, direction up, upper cell)
        self.doors = {}                           # (cell, direction) -> key number, both sides
        self.keys = {}                            # cell -> key number
        self.drops = {}                           # hole in the floor (a dead end) -> the cell one falls into, 1 or 2 storeys down
        self.start = self.exit = -1
        for c in range(n):
            x, y, f = self.xyf(c)
            for d in range(4):
                if 0 <= x + DX[d] < w and 0 <= y + DY[d] < h:
                    self.nbr[c][d] = self.at(x + DX[d], y + DY[d], f)

    def at(self, x, y, f=0):
        return (f * self.h + y) * self.w + x

    def xyf(self, c):
        return c % self.w, c // self.w % self.h, c // (self.w * self.h)

    def cells(self):
        return [c for c in range(len(self.solid)) if not self.solid[c]]

    def remove(self, c):
        self.solid[c] = True
        for d in range(4):
            if self.nbr[c][d] >= 0:
                self.nbr[self.nbr[c][d]][(d + 2) % 4] = -1
                self.nbr[c][d] = -1

    def add_stair(self, x, y, f, d):
        """Same shape as in LabyrinthLayout: 2 cells long, entered at the bottom from behind, left at the top ahead."""
        low, up = self.at(x, y, f), self.at(x + DX[d], y + DY[d], f + 1)
        self.remove(self.at(x + DX[d], y + DY[d], f))
        self.remove(self.at(x, y, f + 1))
        for c, keep in ((low, (d + 2) % 4), (up, d)):
            for k in range(4):
                if k != keep and self.nbr[c][k] >= 0:
                    self.nbr[self.nbr[c][k]][(k + 2) % 4] = -1
                    self.nbr[c][k] = -1
        self.nbr[low][d], self.nbr[up][(d + 2) % 4] = up, low
        self.stairs.append((low, d, up))

    def set_open(self, c, d, value=True):
        self.open[c][d] = value
        self.open[self.nbr[c][d]][(d + 2) % 4] = value

    # A state is (cell, set of keys held as bits); without keys that is just the cell.
    def begin(self):
        return self.start, self.taken(self.start, 0)

    def taken(self, c, held):
        return held | (1 << self.keys[c]) if c in self.keys else held

    def can_go(self, c, d, held):
        return self.open[c][d] and ((c, d) not in self.doors or held >> self.doors[c, d] & 1)

    def moves(self, state):
        c, held = state
        for d in range(4):
            if self.can_go(c, d, held):
                t = self.nbr[c][d]
                yield d, (t, self.taken(t, held))
        if c in self.drops:
            yield FALL, (self.drops[c], held)

    def solve(self):
        """Shortest way out as a list of cells, and whether one can ever get stuck."""
        first = self.begin()
        came, queue, back, end = {first: None}, deque([first]), {}, None
        while queue:
            s = queue.popleft()
            if s[0] == self.exit:
                end = end or s
                continue
            for _, t in self.moves(s):
                back.setdefault(t, []).append(s)
                if t not in came:
                    came[t] = s
                    queue.append(t)
        if end is None:
            return None, True
        path, s = [], end
        while s:
            path.append(s[0])
            s = came[s]
        fine = {s for s in came if s[0] == self.exit}
        queue = deque(fine)
        while queue:
            for p in back.get(queue.popleft(), []):
                if p not in fine:
                    fine.add(p)
                    queue.append(p)
        return path[::-1], len(fine) != len(came)

    def hand_on_wall(self, turn):
        """turn +1 = right hand on the wall, -1 = left hand. True if that finds the exit, whichever way one sets off, whether one
        walks round the holes in the floor or falls into every one of them (and lands facing any way)."""
        return any(self.follow_wall(turn, falls) for falls in ((False, True) if self.drops else (False,)))

    def follow_wall(self, turn, falls):
        first = self.begin()
        todo, seen = [(*first, d) for d in range(4)], set()
        while todo:
            now = todo.pop()
            if now in seen:
                continue
            seen.add(now)
            c, held, d = now
            if c == self.exit:
                return True
            if falls and c in self.drops:
                todo += [(self.drops[c], held, k) for k in range(4)]
                continue
            for k in (turn, 0, -turn, 2):
                if self.can_go(c, (d + k) % 4, held):
                    d = (d + k) % 4
                    c = self.nbr[c][d]
                    todo.append((c, self.taken(c, held), d))
                    break
        return False

    def wander(self, rng, runs):
        """Average steps of somebody who remembers nothing: random turnings, turns back only at dead ends.
        Infinite if a walk of 2,000,000 steps isn't enough."""
        total = 0
        for _ in range(runs):
            s, d, begun = self.begin(), -9, total
            while s[0] != self.exit:
                ways = list(self.moves(s))
                ahead = [m for m in ways if m[0] != (d + 2) % 4] if 0 <= d < 4 else ways
                d, s = rng.choice(ahead or ways)
                total += 1
                if total - begun > 2000000:
                    return math.inf
        return total / runs

    # --- text -------------------------------------------------------------------------------------------------
    def text(self):
        blocks = []
        for f in range(self.floors):
            g = [["#"] * (2 * self.w + 1) for _ in range(2 * self.h + 1)]
            for y in range(self.h):
                for x in range(self.w):
                    c = self.at(x, y, f)
                    if self.solid[c]:
                        if f and self.drops.get(self.at(x, y, f + 1) if f + 1 < self.floors else -1) == self.at(x, y, f - 1):
                            g[2 * y + 1][2 * x + 1] = "o"  # one falls through here
                        continue
                    g[2 * y + 1][2 * x + 1] = ("S" if c == self.start else "E" if c == self.exit else "O" if c in self.drops else
                                               "abc"[self.keys[c]] if c in self.keys else ".")
                    for d in range(4):
                        t = self.nbr[c][d]
                        if t < 0 or not self.open[c][d] or self.xyf(t)[2] != f:
                            continue
                        g[2 * y + 1 + DY[d]][2 * x + 1 + DX[d]] = (
                            "ABC"[self.doors[c, d]] if (c, d) in self.doors else
                            "." if self.open[t][(d + 2) % 4] else ARROWS[d])
            for low, d, up in self.stairs:
                for c, sign in ((low, "U"), (up, "D")):
                    x, y, cf = self.xyf(c)
                    if cf == f:
                        g[2 * y + 1][2 * x + 1] = sign
            blocks.append("\n".join("".join(r) for r in g))
        return "\n\n".join(blocks) + "\n"

    def gate_side(self, c):
        """The side of the start / exit on which the outer wall is left out as the entrance (None = not at the edge)."""
        x, y, _ = self.xyf(c)
        at_edge = {E: x == self.w - 1, S: y == self.h - 1, W: x == 0, N: y == 0}
        order = (W, S, E, N) if c == self.start else (E, N, W, S)
        return next((d for d in order if at_edge[d]), None)

    def dots(self):
        """For people: dots are walls, gaps are ways, a gap in the outer wall is the entrance / exit."""
        g = [[list(r) for r in b.split("\n")] for b in self.text().strip().split("\n\n")]
        for c in (self.start, self.exit):
            d = self.gate_side(c)
            if d is not None:
                x, y, f = self.xyf(c)
                g[f][2 * y + 1 + DY[d]][2 * x + 1 + DX[d]] = "."
        show = {"#": "●", ".": " "}
        return "\n\n".join("\n".join(" ".join(show.get(s, s) for s in r).rstrip() for r in b) for b in g) + "\n"

    @staticmethod
    def parse(text):
        floors = [b.split("\n") for b in text.strip().split("\n\n")]
        m = Maze(len(floors[0][0]) // 2, len(floors[0]) // 2, len(floors))
        sign = lambda x, y, f: floors[f][y][x]
        for c in range(len(m.solid)):
            x, y, f = m.xyf(c)
            s = sign(2 * x + 1, 2 * y + 1, f)
            m.solid[c] = s in "#o"
            if s == "O":
                m.drops[c] = m.at(x, y, f - 1 if sign(2 * x + 1, 2 * y + 1, f - 1) != "o" else f - 2)
            if s == "S":
                m.start = c
            elif s == "E":
                m.exit = c
            elif s in "abc":
                m.keys[c] = "abc".index(s)
            for d in range(4):
                wall = sign(2 * x + 1 + DX[d], 2 * y + 1 + DY[d], f)
                m.open[c][d] = s != "#" and wall != "#" and (wall not in ARROW or ARROW[wall] == d)
                if wall in "ABC":
                    m.doors[c, d] = "ABC".index(wall)
        for c in range(len(m.solid)):
            x, y, f = m.xyf(c)
            if sign(2 * x + 1, 2 * y + 1, f) == "U":
                d = (m.open[c].index(True) + 2) % 4  # the steps lead away from the only opening
                up = m.at(x + DX[d], y + DY[d], f + 1)
                assert sign(2 * (x + DX[d]) + 1, 2 * (y + DY[d]) + 1, f + 1) == "D"
                m.nbr[c][d], m.nbr[up][(d + 2) % 4] = up, c
                m.open[c][d] = m.open[up][(d + 2) % 4] = True
                m.stairs.append((c, d, up))
        return m


# --- design ---------------------------------------------------------------------------------------------------
def place_stairs(m, rng, per_floor):
    used = {m.start, m.exit}
    for f in range(m.floors - 1):
        placed = []
        for _ in range(100000):
            if len(placed) == per_floor:
                break
            x, y, d = rng.randrange(m.w), rng.randrange(m.h), rng.randrange(4)
            spots = [(x + DX[d] * k, y + DY[d] * k) for k in (-1, 0, 1, 2)]
            if not all(0 <= a < m.w and 0 <= b < m.h for a, b in spots):
                continue
            need = {m.at(*p, g) for p in spots for g in (f, f + 1)}
            if need & used or any(abs(x - a) + abs(y - b) < 5 for a, b in placed):
                continue
            used |= need
            placed.append((x, y))
            m.add_stair(x, y, f, d)
        assert len(placed) == per_floor
    # all cells must still hang together
    todo, seen = [m.start], {m.start}
    while todo:
        for t in m.nbr[todo.pop()]:
            if t >= 0 and t not in seen:
                seen.add(t)
                todo.append(t)
    return len(seen) == len(m.cells())


def random_tree(m, rng):
    group = list(range(len(m.solid)))

    def find(a):
        while group[a] != a:
            group[a] = group[group[a]]
            a = group[a]
        return a
    forced = set()
    for low, d, up in m.stairs:
        forced |= {(low, d), (low, (d + 2) % 4), (up, d)}
    edges = [(c, d) for c in m.cells() for d in range(4) if m.nbr[c][d] >= 0]
    rng.shuffle(edges)
    edges.sort(key=lambda e: e not in forced)
    for c, d in edges:
        a, b = find(c), find(m.nbr[c][d])
        if a != b:
            group[a] = b
            m.set_open(c, d)
    return {tuple(sorted((c, m.nbr[c][d]))) for c, d in forced}


def rate(adj, start, goal, n):
    """How nasty a loop-free maze is: way out up to 42 % of all cells, the rest in as many deep wrong turnings as possible."""
    parent, order = {start: -1}, [start]
    for c in order:
        for t in adj[c]:
            if t not in parent:
                parent[t] = c
                order.append(t)
    path, c = set(), goal
    while c >= 0:
        path.add(c)
        c = parent[c]
    depth, traps, deep = {}, 0, 0
    for c in reversed(order):
        if c in path:
            continue
        reach = depth.get(c, 0) + 1
        p = parent[c]
        if p in path:
            if reach >= 5:
                traps += min(reach, 30)
                deep += 1
        elif reach > depth.get(p, 0):
            depth[p] = reach
    score = 1.6 * min(len(path) / n, .42) / .42 + 2.2 * traps / n + 1.2 * min(deep / (len(path) / 7), 1)
    return score - (1 if len(adj[goal]) > 1 else 0)


def anneal(m, rng, rounds, forced):
    cells = m.cells()
    adj = {c: [m.nbr[c][d] for d in range(4) if m.open[c][d]] for c in cells}
    near = {c: [t for t in m.nbr[c] if t >= 0] for c in cells}
    now = best = rate(adj, m.start, m.exit, len(cells))
    keep = {c: list(a) for c, a in adj.items()}
    for i in range(rounds):
        heat = .03 * (1 - i / rounds) ** 2 + 1e-5
        a = rng.choice(cells)
        b = rng.choice(near[a])
        if b in adj[a]:
            continue
        came, todo = {a: a}, deque([a])       # the loop that opening a-b would make
        while b not in came:
            c = todo.popleft()
            for t in adj[c]:
                if t not in came:
                    came[t] = c
                    todo.append(t)
        loop, c = [], b
        while c != a:
            if tuple(sorted((c, came[c]))) not in forced:
                loop.append((c, came[c]))
            c = came[c]
        if not loop:
            continue
        p, q = rng.choice(loop)
        adj[p].remove(q); adj[q].remove(p); adj[a].append(b); adj[b].append(a)
        new = rate(adj, m.start, m.exit, len(cells))
        if new >= now or rng.random() < math.exp((new - now) / heat):
            now = new
            if new > best:
                best, keep = new, {c: list(v) for c, v in adj.items()}
        else:
            adj[a].remove(b); adj[b].remove(a); adj[p].append(q); adj[q].append(p)
    for c in cells:
        for d in range(4):
            m.open[c][d] = m.nbr[c][d] in keep[c] if m.nbr[c][d] >= 0 else False


def distances(m, origin):
    dist, todo = {origin: 0}, deque([origin])
    while todo:
        c = todo.popleft()
        for d in range(4):
            if m.open[c][d] and m.nbr[c][d] not in dist:
                dist[m.nbr[c][d]] = dist[c] + 1
                todo.append(m.nbr[c][d])
    return dist


def add_loops(m, rng, count, leave=()):
    """Opens walls, each making a loop of 12+ cells. The first one cuts the exit's walls off from the start's, so that both
    hand-on-wall rules fail (further openings can't undo that): the one that shortens the way out least. The others
    never shorten it. False if there is no good first one."""
    length = distances(m, m.start)[m.exit]
    walls = [(c, d) for c in m.cells() for d in (E, S)
             if m.nbr[c][d] >= 0 and not m.open[c][d] and m.exit not in (c, m.nbr[c][d]) and c not in leave and m.nbr[c][d] not in leave]
    rng.shuffle(walls)

    def way_through(c, t, ds, de):
        return min(ds[c] + de[t], ds[t] + de[c]) + 1

    ds, de = distances(m, m.start), distances(m, m.exit)
    walls.sort(key=lambda w: -min(length, way_through(w[0], m.nbr[w[0]][w[1]], ds, de)))
    for c, d in walls:
        t = m.nbr[c][d]
        if way_through(c, t, ds, de) < .8 * length:
            return False
        if distances(m, c)[t] < 11:
            continue
        m.set_open(c, d)
        if not m.hand_on_wall(1) and not m.hand_on_wall(-1):
            break
        m.set_open(c, d, False)
    else:
        return False

    before, best = [list(o) for o in m.open], None
    length = distances(m, m.start)[m.exit]
    for _ in range(8):                       # keep the set of loops one gets lost in longest
        m.open = [list(o) for o in before]
        rng.shuffle(walls)
        made, ds, de = 1, distances(m, m.start), distances(m, m.exit)
        for c, d in walls:
            t = m.nbr[c][d]
            if made == count:
                break
            if m.open[c][d] or way_through(c, t, ds, de) < length or distances(m, c)[t] < 11:
                continue
            m.set_open(c, d)
            made += 1
            ds, de = distances(m, m.start), distances(m, m.exit)
        lost = m.wander(rng, 60)
        if best is None or lost > best[0]:
            best = (lost, [list(o) for o in m.open])
    m.open = best[1]
    return True


def add_gates(m, rng, forward, back):
    """One-way gates: some on the way out (no way back), others that throw one far back. Nobody can get stuck."""
    path, _ = m.solve()
    for i in range(forward):
        k = int(len(path) * (i + 1) / (forward + 1)) + rng.randrange(-4, 5)
        c, t = path[k], path[k + 1]
        d = m.nbr[c].index(t)
        m.open[t][(d + 2) % 4] = False
    out = distances_to_exit(m)
    walls = [(c, d) for c in m.cells() for d in range(4) if m.nbr[c][d] >= 0 and not m.open[c][d]
             and not m.open[m.nbr[c][d]][(d + 2) % 4] and m.exit not in (c, m.nbr[c][d])]
    rng.shuffle(walls)
    for c, d in walls:
        if back and out[m.nbr[c][d]] > out[c] + 60:
            m.open[c][d] = True
            back -= 1


def distances_to_exit(m):
    into = {}
    for c in m.cells():
        for d in range(4):
            if m.open[c][d]:
                into.setdefault(m.nbr[c][d], []).append(c)
        if c in m.drops:
            into.setdefault(m.drops[c], []).append(c)
    dist, todo = {m.exit: 0}, deque([m.exit])
    while todo:
        c = todo.popleft()
        for p in into.get(c, []):
            if p not in dist:
                dist[p] = dist[c] + 1
                todo.append(p)
    return dist


def add_keys(m, rng):
    """3 locked doors across the way out, each key where fetching it takes longest."""
    path, _ = m.solve()
    best = None
    for _ in range(500):
        m.doors, m.keys = {}, {}
        for k, share in enumerate((.3, .55, .8)):
            i = int(len(path) * share) + rng.randrange(-12, 13)
            d = m.nbr[path[i]].index(path[i + 1])
            m.doors[path[i], d] = m.doors[path[i + 1], (d + 2) % 4] = k
        ends = [c for c in m.cells() if sum(m.open[c]) == 1 and c not in (m.start, m.exit)]
        for k, c in enumerate(rng.sample(ends, 3)):
            m.keys[c] = k
        way, stuck = m.solve()
        # every door must really be needed
        if way is None or stuck or len({m.doors[a, d] for a, b in zip(way, way[1:]) for d in range(4)
                                        if m.nbr[a][d] == b and (a, d) in m.doors}) < 3:
            continue
        if m.hand_on_wall(1) or m.hand_on_wall(-1):
            continue
        if best is None or len(way) > best[0]:
            best = (len(way), dict(m.doors), dict(m.keys))
    assert best
    _, m.doors, m.keys = best


# --- lost: areas that only holes in the floor join --------------------------------------------------------------
SNAKY = 6


def grow_areas(m, rng, count):
    """All cells in `count` connected areas of about the same size, each on two or all storeys and grown between the others.
    -> area per cell (None: doesn't work out). A staircase and the cells before its two ends stay together."""
    unit = {}
    for low, d, up in m.stairs:
        whole = {m.nbr[low][(d + 2) % 4], low, up, m.nbr[up][d]}
        for c in list(whole):
            whole |= unit.get(c, set())
        for c in whole:
            unit[c] = whole
    cells = m.cells()
    zone, edge, size = {}, [[] for _ in range(count)], [0] * count

    def take(c, z):
        for t in unit.get(c, (c,)):
            zone[t] = z
            size[z] += 1
            edge[z] += [n for n in m.nbr[t] if n >= 0 and n not in zone]

    for z in range(count):
        take(rng.choice([c for c in unit if c not in zone]), z)
    while len(zone) < len(cells):
        for z in sorted(range(count), key=lambda z: size[z]):
            edge[z] = [c for c in edge[z] if c not in zone]
            if edge[z]:
                take(rng.choice(edge[z][-SNAKY:] if rng.random() < .7 else edge[z]), z)  # (long arms, not round blobs)
                break
    want = len(cells) / count
    for z in range(count):
        on = [sum(zone[c] == z and m.xyf(c)[2] == f for c in cells) for f in range(m.floors)]
        if not .75 * want < size[z] < 1.3 * want or sorted(on)[-2] < .2 * want:
            return None
    return zone


def piece_of(adj, c):
    seen, order = {c}, [c]
    for a in order:
        for t in adj[a]:
            if t not in seen:
                seen.add(t)
                order.append(t)
    return order


def design_lost(name, o):
    """`zones` closed areas, each winding over all storeys between the others. Only holes in the floor lead from one to the next:
    each has several that look alike, one leads on, the others throw one back, mostly into the very first. The right hole of an
    area (and the exit) stands on walls of its own, so that a hand on the wall never comes by it. Nobody can get stuck: an area
    has no one-way ways inside. None if the dice don't fall right."""
    rng = random.Random(o["seed"])
    count = o["zones"]
    while True:
        m = Maze(o["w"], o["h"], o["floors"])
        m.start = 0                               # (any cell, for place_stairs)
        if not place_stairs(m, rng, o["stairs"]):
            continue
        zone = grow_areas(m, rng, count)
        if zone:
            break
    stair_cells = {c for low, _, up in m.stairs for c in (low, up)}
    by_stairs = {c for low, d, up in m.stairs for c in (m.nbr[low][(d + 2) % 4], m.nbr[up][d])}  # no hole there: the stairs would end blind
    region = [{c for c in zone if zone[c] == z} for z in range(count)]
    holes, landings, shafts = {}, set(), set()     # hole -> (cell one lands in, zone from, zone to)

    def whole(z, without):
        left = region[z] - without
        near = {c: [t for t in m.nbr[c] if t in left] for c in left}
        return bool(left) and len(piece_of(near, next(iter(left)))) == len(left)

    def near_hole(c):
        x, y, f = m.xyf(c)
        return any(abs(m.xyf(h)[0] - x) + abs(m.xyf(h)[1] - y) < 3 for h in holes)

    def spots_for(a, b, deep):
        spots = []
        for c in sorted(region[a] - stair_cells - by_stairs - landings):
            x, y, f = m.xyf(c)
            if f < 1 or near_hole(c):
                continue
            for down in ((2, 1) if deep else (1, 2)):
                if f < down:
                    continue
                t = m.at(x, y, f - down)
                mid = m.at(x, y, f - 1) if down == 2 else None
                if zone.get(t) == b and t not in stair_cells and t not in landings and (
                        mid is None or mid in zone and mid not in stair_cells | by_stairs and mid not in landings):
                    spots.append((c, t, mid, down))
        return spots

    def dig(a, b, deep):
        """A hole from area a into area b, two storeys deep if possible."""
        spots = spots_for(a, b, deep)
        rng.shuffle(spots)
        spots.sort(key=lambda s: (s[3] == 2) != deep)
        for c, t, mid, _ in spots:
            if not whole(a, {c, mid} if mid in region[a] else {c}) or mid is not None and mid not in region[a] and not whole(zone[mid], {mid}):
                continue
            holes[c] = (t, a, b)
            landings.add(t)
            region[a].discard(c)
            if mid is not None:
                region[zone[mid]].discard(mid)
                shafts.add(mid)
            return c
        return None

    # The right order of the areas: the one that begins and ends anywhere and has holes to be dug all the way.
    over = {(a, b): len(spots_for(a, b, True)) for a in range(count) for b in range(count)}
    orders = [p for p in itertools.permutations(range(count)) if min(over[q] for q in zip(p, p[1:])) >= 6]
    if not orders:
        return None
    order = max(rng.sample(orders, min(len(orders), 40)), key=lambda p: sum(min(over[a, p[0]], 12) for a in p[1:]))  # (much of the first area under the others)
    right = {}
    for a, b in zip(order, order[1:]):
        right[a] = dig(a, b, rng.random() < .4)
        if right[a] is None:
            return None
    for i, a in enumerate(order):
        for k in range(o["traps"]):
            back = order[0] if i < 2 or rng.random() < .65 else order[rng.randrange(i)]
            dig(a, back, rng.random() < .4)
    last = order[-1]
    ends = [c for c in sorted(region[last] - stair_cells - by_stairs - landings) if whole(last, {c})]
    entry = {b: holes[right[a]][0] for a, b in zip(order, order[1:])}
    m.exit = right[last] = max(rng.sample(ends, min(len(ends), 12)), key=lambda c: sum(abs(p - q) for p, q in zip(m.xyf(c), m.xyf(entry[last]))))
    region[last].discard(m.exit)
    firsts = sorted(region[order[0]] - stair_cells - landings)
    goal = right[order[0]]
    m.start = entry[order[0]] = max(rng.sample(firsts, min(len(firsts), 12)), key=lambda c: sum(abs(p - q) for p, q in zip(m.xyf(c), m.xyf(goal))))

    m.open = [[False] * 4 for _ in m.solid]
    for c in shafts:
        m.remove(c)
    for z in order:
        # The area on its own, from where one comes in to the hole that leads on.
        part = Maze(m.w, m.h, m.floors)
        leaves = [c for c in holes if holes[c][1] == z] + ([m.exit] if z == last else [])
        inside = region[z] | set(leaves)
        part.solid = [c not in region[z] for c in range(len(m.solid))]
        part.nbr = [[t if c in region[z] and t in region[z] else -1 for t in m.nbr[c]] for c in range(len(m.solid))]
        part.stairs = [s for s in m.stairs if s[0] in region[z]]
        part.start = entry[z]
        beside = [t for t in m.nbr[right[z]] if t in region[z]]
        part.exit = rng.choice(beside)
        for _ in range(4):
            part.open = [[False] * 4 for _ in part.solid]
            part_forced = random_tree(part, rng)
            anneal(part, rng, o["rounds"], part_forced)
            # the holes and the exit: dead ends beside it
            tree = [list(p) for p in part.open]
            for c in leaves:
                part.solid[c] = False
                sides = [d for d in range(4) if m.nbr[c][d] in region[z]]
                d = m.nbr[c].index(part.exit) if c == right[z] else rng.choice(sides)
                t = m.nbr[c][d]
                part.nbr[c][d], part.nbr[t][(d + 2) % 4] = t, c
                part.set_open(c, d)
            inner, part.exit = part.exit, right[z]
            done = add_loops(part, rng, o["loops"], set(leaves))
            if done:
                break
            part.exit = inner
            for c in leaves:
                part.solid[c] = True
                for d in range(4):
                    t = part.nbr[c][d]
                    if t >= 0:
                        part.nbr[c][d] = part.nbr[t][(d + 2) % 4] = -1
        else:
            return None
        for c in inside:
            for d in range(4):
                if part.open[c][d]:
                    m.open[c][d] = True
    m.drops = {c: t for c, (t, _, _) in holes.items()}
    # Within the first area a hole must not be a short cut.
    first = order[0]
    out = distances_to_exit(m)
    for c, (t, a, b) in holes.items():
        if a == b and out[t] < out[c] + 10:
            m.drops.pop(c)
    path, stuck = m.solve()
    if path is None or stuck or m.hand_on_wall(1) or m.hand_on_wall(-1):
        return None
    return m


def explore(m, rng, memory=None, limit=1000000):
    """Steps of somebody who explores with a plan: always on to the nearest place not looked at yet, holes only when no other is near.
    `memory` None: keeps a perfect map in the head (or on paper); a number: knows only the last so many cells walked through."""
    here, steps, known, falls = m.start, 0, {m.start: 0}, 0
    fallen = {}                                    # hole -> when it was last tried
    while here != m.exit:
        # nearest cell not known, over known ones
        came, todo, goal, hole = {here: None}, deque([here]), None, None
        while todo and goal is None:
            c = todo.popleft()
            if c in m.drops and c not in fallen and hole is None and c != here:
                hole = c
            if c not in known:
                goal = c
                break
            ways = [m.nbr[c][d] for d in range(4) if m.open[c][d]]
            rng.shuffle(ways)
            if c in fallen:
                ways.append(m.drops[c])
            for t in ways:
                if t not in came:
                    came[t] = c
                    todo.append(t)
        if here in m.drops and here not in fallen and goal is None:
            goal = here
        if goal is None:
            goal = hole
        if goal is None:                          # everything seen and forgotten again: any way on
            known = {here: steps}
            fallen = {}
            continue
        way = [goal]
        while came[way[-1]] is not None:
            way.append(came[way[-1]])
        for c in way[::-1][1:]:
            here = c
            steps += 1
            known[c] = steps
        if goal == hole or (goal in m.drops and goal in known and goal == here and rng.random() < .35 and goal not in fallen):
            fallen[here] = steps
            here = m.drops[here]
            steps += 1
            falls += 1
            known[here] = steps
        if memory:
            known = {c: s for c, s in known.items() if s > steps - memory}
            fallen = {c: s for c, s in fallen.items() if s > steps - memory}
        if steps > limit:
            return math.inf, falls
    return steps, falls


def seen_from(m):
    """Per cell: the cells whose inside one sees from there: straight on in every direction until a wall, and beside that what is wide
    open to it (the other half of a broad road)."""
    out = []
    for c in range(len(m.solid)):
        cells = {c}
        for d in range(4):
            a = c
            while m.open[a][d]:
                b = m.nbr[a][d]
                for k in ((d + 1) % 4, (d + 3) % 4):
                    if m.open[a][k] and m.open[b][k] and m.open[m.nbr[a][k]][d]:
                        cells |= {m.nbr[a][k], m.nbr[b][k]}
                a = b
                cells.add(a)
        out.append(cells)
    return out


def search(m, rng, sight, memory=None, limit=1000000):
    """Steps of somebody with eyes: goes on to the nearest place not seen yet, takes keys in sight, doesn't walk into dead ends seen to
    be empty, tries a hole when nothing else is left (or now and then when one is nearer than that). `memory`: forgets every
    place again after so many steps on average (some sooner, some later, like people); None = a perfect map."""
    until = lambda: steps + (rng.expovariate(1 / memory) if memory else math.inf)
    here, steps = m.start, 0
    held = m.taken(here, 0)
    known, fallen = {c: until() for c in sight[here]}, {}   # -> the step at which it is forgotten
    while here != m.exit:
        came, todo, goal, hole = {here: None}, deque([here]), None, None
        while todo and goal is None:
            c = todo.popleft()
            if c not in known or c == m.exit or (c in m.keys and not held >> m.keys[c] & 1):
                goal = c
                break
            if c in m.drops and c not in fallen and hole is None:
                hole = c
            ways = [m.nbr[c][d] for d in range(4) if m.can_go(c, d, held)]
            rng.shuffle(ways)
            if c in fallen:
                ways.append(m.drops[c])            # where that one leads is known
            for t in ways:
                if t not in came:
                    came[t] = c
                    todo.append(t)
        jump = hole is not None and (goal is None or rng.random() < .1)
        if jump:
            goal = hole
        if goal is None:                           # everything seen, the rest forgotten: look again
            known, fallen = {c: until() for c in sight[here]}, {}
            ways = [m.nbr[here][d] for d in range(4) if m.can_go(here, d, held)]
            here = rng.choice(ways)
            steps += 1
            held = m.taken(here, held)
            continue
        way = [goal]
        while came[way[-1]] is not None:
            way.append(came[way[-1]])
        for c in way[::-1][1:]:
            here = c
            steps += 1
            held = m.taken(here, held)
            for v in sight[here]:
                known[v] = max(known.get(v, 0), until())
            if not jump and goal in known and goal != m.exit and goal not in m.keys:
                break                              # seen from here already
        if jump:
            fallen[here] = until()
            here = m.drops[here]
            steps += 1
            for v in sight[here]:
                known[v] = max(known.get(v, 0), until())
        if memory:
            known = {c: s for c, s in known.items() if s > steps}
            fallen = {c: s for c, s in fallen.items() if s > steps}
        if steps > limit:
            return limit
    return steps


MEMORY = 300  # steps after which somebody without pen and paper has forgotten a place, on average


def difficulty(name):
    """(steps with a perfect map, steps from memory), averages of many walks; what the order in the game goes by."""
    m = Maze.parse((OUT / f"{name}.txt").read_text())
    sight = seen_from(m)
    runs = 60
    return tuple(sum(search(m, random.Random(i), sight, mem) for i in range(runs)) / runs for mem in (None, MEMORY))


def design_road(m, rng, o):
    """The easy ones: a winding main road and a few dead ends off it, each a corridor without turnings of its own, at most `deep` cells
    long, so that a wrong way shows itself soon however big the maze is; whatever is left over is solid. The road runs over a coarse
    grid of `pitch` cells, through `share` of it (more = longer). `broad` = it is 2 cells wide, the dead ends only one: one sees at
    every crossing which way it goes on."""
    pitch, broad = o["pitch"], o.get("broad", False)
    cw, ch = (m.w - 1) // pitch + 1, (m.h - 1) // pitch + 1
    a, b = o["start"][0] // pitch, o["exit"][0] // pitch
    a, b = (a, o["start"][1] // pitch), (b, o["exit"][1] // pitch)
    want = o["share"] * cw * ch
    best = None
    for _ in range(300):
        # a random way over the coarse grid, made longer by bulges until it is as long as wanted
        way, seen = [a], {a}
        while way[-1] != b:
            x, y = way[-1]
            on = [(x + DX[d], y + DY[d]) for d in range(4) if 0 <= x + DX[d] < cw and 0 <= y + DY[d] < ch and (x + DX[d], y + DY[d]) not in seen]
            if not on:
                way = None
                break
            way.append(rng.choice(on))
            seen.add(way[-1])
        if not way:
            continue
        for _ in range(3000):
            if len(way) >= want:
                break
            i = rng.randrange(len(way) - 1)
            (x, y), (p, q) = way[i], way[i + 1]
            k = rng.choice((-1, 1))
            side = [(x + (q - y) * k, y + (p - x) * k), (p + (q - y) * k, q + (p - x) * k)]
            if all(0 <= u < cw and 0 <= v < ch and (u, v) not in seen for u, v in side):
                way[i + 1:i + 1] = side
                seen |= set(side)
        if best is None or abs(len(way) - want) < abs(len(best) - want):
            best = way
    m.open = [[False] * 4 for _ in m.solid]
    road = []
    wide = 2 if broad else 1
    for n, (x, y) in enumerate(best):
        ends = [best[n + 1]] if n + 1 < len(best) else [(x, y)]
        for p, q in ends:                          # the piece from this corner to the next, both corners whole
            x0, x1 = sorted((x * pitch, p * pitch))
            y0, y1 = sorted((y * pitch, q * pitch))
            piece = {m.at(u, v) for u in range(x0, x1 + wide) for v in range(y0, y1 + wide)}
            for c in piece:
                for d in (E, S):
                    if m.nbr[c][d] in piece:
                        m.set_open(c, d)
            road += [c for c in piece if c not in road]
    for c in (m.start, m.exit):                    # both at the closed end of a cell of their own
        assert c in road
        ways = [d for d in range(4) if m.open[c][d]]
        for d in ways[1:]:
            m.set_open(c, d, False)
    used = set(road)
    arms = 0
    for shortest in (o["deep"], max(2, o["deep"] - 1), 2, 1):
        for _ in range(4000):
            if arms == o["arms"]:
                break
            c = rng.choice(road)
            free = lambda c: [d for d in range(4) if m.nbr[c][d] >= 0 and m.nbr[c][d] not in used]
            if c in (m.start, m.exit) or not free(c):
                continue
            # (not two mouths next to each other: that would look like a crossing of the road)
            if any(m.open[t][d] and m.nbr[t][d] not in road for t in m.nbr[c] + [c] if t in road for d in range(4)):
                continue
            arm, d = [], rng.choice(free(c))
            t = m.nbr[c][d]
            arm.append((c, d))
            taken = {t}
            while len(arm) < o["deep"]:
                on = [k for k in free(t) if m.nbr[t][k] not in taken]
                if not on:
                    break
                d = d if d in on and rng.random() < .45 else rng.choice(on)
                arm.append((t, d))
                t = m.nbr[t][d]
                taken.add(t)
            if len(arm) < shortest:
                continue
            for t, d in arm:
                m.set_open(t, d)
            used |= taken
            arms += 1
    for c in range(len(m.solid)):
        if c not in used and not m.solid[c]:
            m.remove(c)


# name, title, note, kind, options
SPECS = [
    ("hard_1_long_way", "The long way", "Exit in the very middle.",
     dict(w=25, h=25, start=(0, 24), exit=(12, 12), loops=12, seed=11)),
    ("hard_2_next_door", "Next door", "The exit is only 2 cells from the start.",
     dict(w=25, h=25, start=(12, 12), exit=(14, 12), loops=14, seed=22)),
    ("hard_3_roundabouts", "Roundabouts", "Many loops: easy to walk in circles.",
     dict(w=27, h=27, start=(0, 0), exit=(17, 15), loops=45, seed=33)),
    ("hard_4_round_tower", "Round tower", "Round outline, exit in the middle.",
     dict(w=29, h=29, start=(14, 28), exit=(14, 14), loops=16, round=True, seed=44)),
    ("hard_5_three_keys", "Three keys", "3 locked doors on the way out, each needs its key (a opens A, b opens B, c opens C).",
     dict(w=23, h=23, start=(0, 11), exit=(15, 9), loops=9, keys=True, seed=55)),
    ("hard_6_no_way_back", "No way back", "One-way gates: 4 must be taken, 14 throw you far back.",
     dict(w=25, h=25, start=(24, 0), exit=(9, 14), loops=10, gates=(4, 14), seed=66)),
    ("hard_7_two_storeys", "Two storeys", "2 floors, 9 staircases.",
     dict(w=19, h=19, floors=2, start=(0, 0), exit=(9, 9, 0), loops=14, stairs=9, seed=77)),
    ("hard_8_three_storeys", "Three storeys", "3 floors, 16 staircases; the same size as Labyrinth level 1.",
     dict(w=19, h=19, floors=3, start=(0, 18), exit=(9, 9, 2), loops=22, stairs=8, seed=88)),
    ("hard_9_giant", "The giant", "The biggest on one floor.",
     dict(w=41, h=41, start=(0, 40), exit=(22, 18), loops=36, seed=99)),
    ("hard_10_lost", "Lost", "6 closed areas that wind through each other on 3 floors, joined only by holes in the floor: 5 holes lead on, 40 that look the same throw you back.",
     dict(w=25, h=25, floors=3, stairs=16, zones=6, traps=10, loops=5, rounds=40000, seed=309)),
    ("easy_1_first_steps", "First steps", "Hardly any wrong turnings.",
     dict(w=7, h=7, start=(0, 6), exit=(6, 0), easy=1.6, seed=1)),
    ("easy_2_garden", "Garden", "A few short dead ends.",
     dict(w=10, h=10, start=(0, 9), exit=(9, 0), easy=2.2, seed=2)),
    ("easy_3_warm_up", "Warm-up", "The step up to the hard ones.",
     dict(w=14, h=14, start=(0, 13), exit=(13, 0), easy=3.2, seed=3)),
    # 14-18: very hard, all corridors alike.
    ("l14_endless", "Endless", "Very hard: by far the biggest, 60 loops.",
     dict(w=49, h=49, start=(0, 48), exit=(27, 21), loops=60, rounds=160000, seed=1401)),
    ("l15_stairways", "Stairways", "Very hard: 3 floors, 26 staircases.",
     dict(w=27, h=27, floors=3, start=(0, 26), exit=(13, 13, 2), loops=36, stairs=13, rounds=160000, seed=1502)),
    ("l16_one_way_only", "One way only", "Very hard: 5 one-way gates must be taken, 24 throw you far back.",
     dict(w=37, h=37, start=(36, 0), exit=(15, 20), loops=26, gates=(5, 24), rounds=120000, seed=1603)),
    ("l17_trapdoors", "Trapdoors", "Very hard: 3 closed areas on 2 floors, joined only by holes in the floor; most of them throw you back.",
     dict(w=31, h=31, floors=2, stairs=16, zones=3, traps=9, loops=6, rounds=50000, seed=1700)),
    ("l18_the_abyss", "The abyss", "Very hard: 7 closed areas on 3 floors, joined only by holes in the floor; most of them throw you back.",
     dict(w=29, h=29, floors=3, stairs=19, zones=7, traps=11, loops=5, rounds=40000, seed=1803)),
    # 19-23: big, but very easy.
    ("l19_the_park", "The park", "Very easy, but big: a broad road, short narrow dead ends.",
     dict(w=30, h=30, start=(0, 29), exit=(29, 0), easy=1, broad=True, pitch=4, deep=2, share=.72, arms=34, seed=1901)),
    ("l20_orchard", "The orchard", "Very easy, but big: a broad road, short narrow dead ends.",
     dict(w=34, h=26, start=(0, 12), exit=(33, 13), easy=1, broad=True, pitch=4, deep=2, share=.75, arms=36, seed=2002)),
    ("l21_castle_walk", "Castle walk", "Very easy, but big: a broad road, short narrow dead ends.",
     dict(w=34, h=34, start=(0, 0), exit=(33, 33), easy=1, broad=True, pitch=4, deep=3, share=.66, arms=38, seed=2103)),
    ("l22_old_arena", "The old arena", "Very easy, but big: a broad road, short narrow dead ends.",
     dict(w=30, h=34, start=(12, 33), exit=(17, 0), easy=1, broad=True, pitch=4, deep=3, share=.7, arms=36, seed=2204)),
    ("l23_canyon", "The canyon", "Very easy, but big: a broad road, short narrow dead ends.",
     dict(w=38, h=30, start=(0, 29), exit=(37, 0), easy=1, broad=True, pitch=4, deep=3, share=.7, arms=40, seed=2305)),
    # 24-28: easy.
    ("l24_hedges", "Hedges", "Easy: one road, dead ends without turnings.",
     dict(w=16, h=16, start=(0, 15), exit=(15, 0), easy=1, pitch=3, deep=5, share=.68, arms=16, seed=2401)),
    ("l25_brickyard", "The brickyard", "Easy: one road, dead ends without turnings.",
     dict(w=19, h=16, start=(0, 0), exit=(18, 15), easy=1, pitch=3, deep=5, share=.68, arms=18, seed=2502)),
    ("l26_barn", "The barn", "Easy: one road, dead ends without turnings.",
     dict(w=16, h=19, start=(0, 18), exit=(15, 6), easy=1, pitch=3, deep=6, share=.7, arms=17, seed=2603)),
    ("l27_sandcastle", "The sandcastle", "Easy: one road, dead ends without turnings.",
     dict(w=19, h=19, start=(6, 18), exit=(12, 0), easy=1, pitch=3, deep=6, share=.68, arms=20, seed=2704)),
    ("l28_quarry", "The quarry", "Easy: one road, dead ends without turnings.",
     dict(w=19, h=19, start=(0, 9), exit=(18, 9), easy=1, pitch=3, deep=7, share=.72, arms=20, seed=2805)),
    # 29-33: medium.
    ("l29_moss", "Moss", "Medium: exit inside.",
     dict(w=17, h=17, start=(0, 16), exit=(10, 5), loops=4, rounds=4000, seed=2901)),
    ("l30_bunker", "The bunker", "Medium: exit inside.",
     dict(w=18, h=18, start=(0, 0), exit=(11, 12), loops=5, rounds=4000, seed=3002)),
    ("l31_hollow_tree", "The hollow tree", "Medium: round outline, exit inside.",
     dict(w=20, h=20, start=(10, 19), exit=(9, 7), loops=5, rounds=4000, round=True, seed=3103)),
    ("l32_cobbles", "Cobblestones", "Medium: exit inside.",
     dict(w=19, h=18, start=(0, 9), exit=(13, 6), loops=6, rounds=4000, seed=3204)),
    ("l33_old_wall", "The old wall", "Medium: exit inside.",
     dict(w=20, h=18, start=(19, 17), exit=(7, 7), loops=5, rounds=5000, seed=3305)),
    # 34-38: hard.
    ("l34_stone_cold", "Stone cold", "Hard.",
     dict(w=26, h=26, start=(0, 25), exit=(14, 11), loops=12, seed=3401)),
    ("l35_two_decks", "Two decks", "Hard: 2 floors, 9 staircases.",
     dict(w=19, h=19, floors=2, start=(18, 0), exit=(8, 10, 1), loops=14, stairs=9, seed=3502)),
    ("l36_turnstiles", "Turnstiles", "Hard: 3 one-way gates must be taken, 8 throw you back.",
     dict(w=25, h=25, start=(24, 24), exit=(11, 9), loops=12, gates=(3, 8), seed=3603)),
    ("l37_the_knot", "The knot", "Hard: 40 loops, easy to walk in circles.",
     dict(w=27, h=27, start=(26, 0), exit=(12, 14), loops=40, seed=3704)),
    ("l38_the_coil", "The coil", "Hard: round outline, exit near the middle.",
     dict(w=30, h=30, start=(0, 15), exit=(15, 14), loops=16, round=True, seed=3805)),
    # 39-48: ten more, chosen out of 12 each so that their scores (--rank) go evenly from about 400 to about 4000.
    ("l39_monastery", "The monastery", "Medium: exit inside.",
     dict(w=24, h=20, start=(0, 19), exit=(13, 8), loops=8, rounds=8000, seed=3924)),
    ("l40_old_ship", "The old ship", "Medium: 2 floors, 7 staircases.",
     dict(w=16, h=16, floors=2, start=(0, 0), exit=(8, 8, 1), loops=10, stairs=7, seed=4052)),
    ("l41_red_tower", "The red tower", "Hard: round outline, 26 loops, exit near the middle.",
     dict(w=29, h=29, start=(14, 0), exit=(13, 15), loops=26, round=True, seed=4123)),
    ("l42_treasury", "The treasury", "Hard: 3 locked doors on the way out, each needs its key.",
     dict(w=20, h=20, start=(0, 10), exit=(13, 9), loops=8, keys=True, seed=4221)),
    ("l43_ice_caves", "The ice caves", "Hard: 3 floors, 18 staircases.",
     dict(w=20, h=20, floors=3, start=(19, 0), exit=(10, 10, 2), loops=24, stairs=9, seed=4311)),
    ("l44_night_garden", "The night garden", "Hard: 2 one-way gates must be taken, 5 throw you back.",
     dict(w=23, h=23, start=(0, 0), exit=(12, 12), loops=11, gates=(2, 5), seed=4401)),
    ("l45_sunken_temple", "The sunken temple", "Very hard: 2 big floors, 15 staircases.",
     dict(w=31, h=31, floors=2, start=(0, 30), exit=(15, 15, 1), loops=30, stairs=15, rounds=90000, seed=4511)),
    ("l46_deep_mine", "The deep mine", "Very hard: big, 3 locked doors on the way out, each needs its key.",
     dict(w=31, h=31, start=(0, 15), exit=(20, 13), loops=16, keys=True, rounds=100000, seed=4603)),
    ("l47_storm", "The storm", "Very hard: 4 one-way gates must be taken, 12 throw you far back.",
     dict(w=27, h=27, start=(26, 26), exit=(11, 10), loops=14, gates=(4, 12), rounds=90000, seed=4723)),
    ("l48_pits", "The pits", "Very hard: 2 closed areas on 2 floors, joined only by holes in the floor; most of them throw you back.",
     dict(w=23, h=23, floors=2, stairs=10, zones=2, traps=5, loops=6, rounds=40000, seed=4848)),
]

# From 14 on the files are named after the maze's number.
GROUPS = [("overview_easy", "easy_", 500), ("overview_hard", "hard_", 900), ("overview_14_18_very_hard", ("l14", "l15", "l16", "l17", "l18"), 900),
          ("overview_19_23_very_easy", ("l19", "l20", "l21", "l22", "l23"), 700), ("overview_24_28_easy", ("l24", "l25", "l26", "l27", "l28"), 600),
          ("overview_29_33_medium", ("l29", "l30", "l31", "l32", "l33"), 600), ("overview_34_38_hard", ("l34", "l35", "l36", "l37", "l38"), 700),
          ("overview_39_48_medium_to_very_hard", tuple(f"l{n}" for n in range(39, 49)), 800)]


# Maze 2, 3, 4 ... of the game (maze 1 is made in LabyrinthLayout.cpp; its text here, maze_1_three_tier.txt, is only for --rank). The numbers stay
# for good; the levels are the mazes in the order of LabyrinthRules::MazeOrder (--rank). `First steps` is left out: too easy.
GAME_LEVELS = ["easy_2_garden", "easy_3_warm_up", "hard_1_long_way", "hard_2_next_door", "hard_4_round_tower", "hard_3_roundabouts",
               "hard_5_three_keys", "hard_7_two_storeys", "hard_9_giant", "hard_8_three_storeys", "hard_6_no_way_back",
               "hard_10_lost"] + [s[0] for s in SPECS if s[0].startswith("l")]
GAME_FILE = OUT.parents[1] / "Source" / "AndroidGame2" / "World" / "LabyrinthSketches.inl"


def write_game_file():
    specs = {s[0]: s for s in SPECS}
    out = ["// Made by tools/art/mazes.py --game from SourceArt/Mazes/*.txt (don't edit by hand; text format: README.md there).",
           "// { title, steps of the shortest way out as tools/art/mazes.py found it, the maze }, mazes 2, 3, 4 ..."]
    for name in GAME_LEVELS:
        text = (OUT / f"{name}.txt").read_text()
        path, _ = Maze.parse(text).solve()
        out.append(f'{{ TEXT("{specs[name][1]}"), {len(path) - 1}, // {name}')
        out += [f'\tTEXT("{line}\\n")' for line in text.rstrip("\n").split("\n")]
        out.append("},")
    GAME_FILE.write_text("\n".join(out) + "\n")


def design(spec):
    name, _, _, o = spec
    if "zones" in o:
        m = None
        for seed in range(o["seed"], o["seed"] + o.get("tries", 400)):  # (most seeds don't work out)
            m = design_lost(name, dict(o, seed=seed))
            if m:
                print(name, "with seed", seed, flush=True)
                break
        assert m, f"{name}: no seed works out"
        (OUT / f"{name}.txt").write_text(m.text())
        print("made", name, flush=True)
        return
    rng = random.Random(o["seed"])
    while True:
        m = Maze(o["w"], o["h"], o.get("floors", 1))
        m.start, m.exit = m.at(*o["start"]), m.at(*o["exit"])
        if o.get("round"):
            r = o["w"] / 2
            for c in range(len(m.solid)):
                x, y, _ = m.xyf(c)
                if math.hypot(x + .5 - r, y + .5 - r) > r:
                    m.remove(c)
        if "stairs" not in o or place_stairs(m, rng, o["stairs"]):
            break
    if "pitch" in o:
        design_road(m, rng, o)
    elif "easy" in o:
        # the random maze whose wanderer needs about `easy` times the shortest way
        best = None
        for _ in range(400):
            m.open = [[False] * 4 for _ in m.solid]
            random_tree(m, rng)
            path, _ = m.solve()
            if sum(m.open[m.exit]) != 1 or len(path) < 1.3 * (m.w + m.h):
                continue
            off = abs(m.wander(rng, 60) / len(path) - o["easy"])
            if best is None or off < best[0]:
                best = (off, m.open)
        m.open = best[1]
    else:
        while True:
            m.open = [[False] * 4 for _ in m.solid]
            forced = random_tree(m, rng)
            anneal(m, rng, o.get("rounds", 60000), forced)
            if add_loops(m, rng, o["loops"]):
                break
            print("again:", name, flush=True)
        if o.get("keys"):
            add_keys(m, rng)
        if "gates" in o:
            add_gates(m, rng, *o["gates"])
    (OUT / f"{name}.txt").write_text(m.text())
    print("made", name, flush=True)


# --- pictures -------------------------------------------------------------------------------------------------
KEY_COLOURS = ((214, 48, 49), (30, 110, 220), (232, 150, 10))
FONT = "DejaVuSans-Bold.ttf"


def font(size):
    try:
        return ImageFont.truetype(FONT, size)
    except OSError:
        return ImageFont.load_default(size)


def draw(m, title, path=None, cell=30):
    k = 2                                                        # drawn twice as big, then shrunk
    u, gap, top = cell * k, cell * k, 56 * k
    width = m.floors * (m.w * u + gap) + gap
    im = Image.new("RGB", (width, m.h * u + top + gap), (250, 248, 242))
    g = ImageDraw.Draw(im)
    g.text((gap, 14 * k), title, (30, 30, 40), font(24 * k))
    corner = lambda c: (gap + m.xyf(c)[2] * (m.w * u + gap) + m.xyf(c)[0] * u, top + m.xyf(c)[1] * u)
    mid = lambda c: (corner(c)[0] + u / 2, corner(c)[1] + u / 2)
    if m.floors > 1:
        for f in range(m.floors):
            x = gap + f * (m.w * u + gap)
            g.text((x + m.w * u - 90 * k, 22 * k), f"floor {f + 1}", (110, 110, 120), font(16 * k))
    in_stair = {c for low, _, up in m.stairs for c in (low, up)}
    for c in range(len(m.solid)):
        x, y = corner(c)
        fill = (150, 150, 158) if m.solid[c] else (205, 190, 240) if c in in_stair else (255, 255, 255)
        if not m.solid[c] or m.stairs:
            g.rectangle((x, y, x + u, y + u), fill)
    for c, colour in ((m.start, (60, 180, 90)), (m.exit, (240, 195, 40))):
        x, y = corner(c)
        g.rectangle((x, y, x + u, y + u), colour)
    if path:
        for a, b in zip(path, path[1:]):
            if m.xyf(a)[2] == m.xyf(b)[2]:
                g.line((*mid(a), *mid(b)), (225, 60, 60), 5 * k)
                for c in (a, b):
                    x, y = mid(c)
                    g.ellipse((x - 2.5 * k, y - 2.5 * k, x + 2.5 * k, y + 2.5 * k), (225, 60, 60))
    t = 2 * k
    for c in m.cells():
        x, y = corner(c)
        sides = ((x + u, y, x + u, y + u), (x, y + u, x + u, y + u), (x, y, x, y + u), (x, y, x + u, y))
        for d in range(4):
            q = m.nbr[c][d]
            if q >= 0 and m.xyf(q)[2] != m.xyf(c)[2]:
                continue
            if q < 0 and c in (m.start, m.exit) and m.gate_side(c) == d:
                continue
            x0, y0, x1, y1 = sides[d]
            if not m.open[c][d] and not (q >= 0 and m.open[q][(d + 2) % 4]):
                g.rectangle((x0 - t, y0 - t, x1 + t, y1 + t), (35, 38, 55))
            elif (c, d) in m.doors:
                g.rectangle((x0 - t, y0 - t, x1 + t, y1 + t), KEY_COLOURS[m.doors[c, d]])
            elif m.open[c][d] and not m.open[q][(d + 2) % 4]:    # one-way gate
                cx, cy, r = (x0 + x1) / 2, (y0 + y1) / 2, u * .3
                g.rectangle((x0 - 1, y0 - 1, x1 + 1, y1 + 1), (0, 140, 150))
                g.polygon([(cx + DX[d] * r, cy + DY[d] * r),
                           (cx - DX[d] * r * .5 + DY[d] * r * .8, cy - DY[d] * r * .5 + DX[d] * r * .8),
                           (cx - DX[d] * r * .5 - DY[d] * r * .8, cy - DY[d] * r * .5 - DX[d] * r * .8)], (0, 140, 150))
    label = lambda c, s, colour: g.text(mid(c), s, colour, font(int(u * .62)), anchor="mm")
    label(m.start, "S", (255, 255, 255))
    label(m.exit, "E", (60, 40, 0))
    for c, key in m.keys.items():
        x, y = corner(c)
        g.ellipse((x + 4 * k, y + 4 * k, x + u - 4 * k, y + u - 4 * k), KEY_COLOURS[key])
        label(c, "abc"[key], (255, 255, 255))
    # a hole (black) and the place one lands (ring) carry the same number
    for i, (c, t) in enumerate(sorted(m.drops.items()), 1):
        x, y = corner(c)
        g.ellipse((x + 3 * k, y + 3 * k, x + u - 3 * k, y + u - 3 * k), (25, 25, 35))
        g.text(mid(c), str(i), (255, 255, 255), font(int(u * .42)), anchor="mm")
        x, y = corner(t)
        g.ellipse((x + 3 * k, y + 3 * k, x + u - 3 * k, y + u - 3 * k), None, (200, 110, 40), 2 * k)
        g.text(mid(t), str(i), (200, 110, 40), font(int(u * .42)), anchor="mm")
    # both ends of a staircase carry the same number
    for i, (low, d, up) in enumerate(m.stairs, 1):
        for c, sign in ((low, -1), (up, 1)):
            x, y = mid(c)
            ty, a = y - u * .22, u * .15             # triangle up = the way up starts here
            g.polygon([(x - a, ty - sign * a), (x + a, ty - sign * a), (x, ty + sign * a)], (70, 40, 140))
            g.text((x, y + u * .2), str(i), (70, 40, 140), font(int(u * .42)), anchor="mm")
    return im.resize((im.width // k, im.height // k), Image.LANCZOS)


def sheet(pictures, columns, tile):
    rows = (len(pictures) + columns - 1) // columns
    im = Image.new("RGB", (columns * tile, rows * tile), (250, 248, 242))
    for i, p in enumerate(pictures):
        p = p.copy()
        p.thumbnail((tile - 16, tile - 16), Image.LANCZOS)
        im.paste(p, (i % columns * tile + (tile - p.width) // 2, i // columns * tile + (tile - p.height) // 2))
    return im


def check(spec):
    """Reads the text file back, so what is measured (and drawn) is what the file says."""
    name, title, note, o = spec
    m = Maze.parse((OUT / f"{name}.txt").read_text())
    assert m.text() == (OUT / f"{name}.txt").read_text(), name
    path, stuck = m.solve()
    assert path and not stuck, name
    assert all(m.open[low][(d + 2) % 4] and m.open[up][d] for low, d, up in m.stairs), f"{name}: stairs that end blind"
    left, right = m.hand_on_wall(-1), m.hand_on_wall(1)
    assert "easy" in o or not (left or right), name
    walks = zip(path, path[1:])
    assert all(m.drops.get(a) == b or m.open[a][m.nbr[a].index(b)] for a, b in walks), name
    reached = {m.start}
    todo = [m.start]
    while todo:
        c = todo.pop()
        for d in range(4):
            if m.open[c][d] and m.nbr[c][d] not in reached:
                reached.add(m.nbr[c][d])
                todo.append(m.nbr[c][d])
        if m.drops.get(c, c) not in reached:
            reached.add(m.drops[c])
            todo.append(m.drops[c])
    assert len(reached) == len(m.cells()), f"{name}: closed-off cells"
    return dict(name=name, title=title, note=note, m=m, path=path, steps=len(path) - 1, cells=len(m.cells()),
                lost=m.wander(random.Random(5), 100), hand=left or right,
                mapped=None if m.doors else sum(explore(m, random.Random(i))[0] for i in range(24)) / 24,
                dead=sum(sum(m.open[c]) == 1 for c in m.cells() if c not in (m.start, m.exit)))


def rank():
    """All mazes of the game, easiest first: by the middle (geometric) of the steps with a perfect map and with a normal memory."""
    names = ["maze_1_three_tier"] + GAME_LEVELS
    with Pool() as pool:
        rated = pool.map(difficulty, names, 1)
    rows = sorted((math.sqrt(a * b), a, b, i, n) for i, (n, (a, b)) in enumerate(zip(names, rated), 1))
    for place, (score, a, b, i, n) in enumerate(rows, 1):
        print(f"{place:2}  maze {i:2} {n:24} score {score:7.0f}   with a map {a:6.0f}   from memory {b:7.0f}")
    print("order:", ", ".join(str(r[3]) for r in rows))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if "--rank" in sys.argv:
        rank()
        return
    if "--game" in sys.argv:
        write_game_file()
        return
    with Pool() as pool:
        if not {"--check", "--draw"} & set(sys.argv):
            named = [s for s in SPECS if s[0] in sys.argv]
            pool.map(design, named or SPECS, 1)
        results = pool.map(check, SPECS, 1)
    for r in results:
        print(f"{r['name']:22} cells {r['cells']:5}  way out {r['steps']:4}  with a map {r['mapped'] or 0:6.0f}  wanderer {r['lost']:7.0f}  "
              f"dead ends {r['dead']:4}  hand on wall finds it: {r['hand']}")
    if "--check" in sys.argv:
        return
    plain = []
    for r in results:
        plain.append(draw(r["m"], r["title"]))
        (OUT / f"{r['name']}_dots.txt").write_text(r["m"].dots())
        plain[-1].save(OUT / f"{r['name']}.png", optimize=True)
        draw(r["m"], r["title"] + " - solution", r["path"]).save(OUT / f"{r['name']}_solution.png", optimize=True)
    for file, begins, tile in GROUPS:
        sheet([p for p, r in zip(plain, results) if r["name"].startswith(begins)], 3, tile).save(OUT / f"{file}.png", optimize=True)
    rows = "\n".join(f"| `{r['name']}` | {r['m'].w} x {r['m'].h}{' x %d floors' % r['m'].floors if r['m'].floors > 1 else ''}"
                     f" | {r['steps']} | {'-' if r['mapped'] is None else '%.0f' % r['mapped']} | {'over 2000000' if r['lost'] == math.inf else '%.0f' % r['lost']} | {r['dead']} | {'works' if r['hand'] else 'fails'} | {r['note']} |"
                     for r in results)
    write_game_file()
    (OUT / "README.md").write_text(f"""# Mazes of the LABYRINTH levels

Made by `tools/art/mazes.py` (don't edit by hand; `--check` solves all of them again). Mazes 2-48 of the game are:
{', '.join(f'{i} `{n}`' for i, n in enumerate(GAME_LEVELS, 2))} (`--game` -> `World/LabyrinthSketches.inl`). Which LEVEL a maze is in the menu, easiest first: `LabyrinthRules::MazeOrder`, found with `--rank`.
The pictures are true maps of those levels, seen from above.
Per maze: `.txt` (the data), `.png`, `_solution.png` (shortest way out in red),
`_dots.txt` (to look at: dots = walls, a gap in the outer wall = entrance / exit). `overview_*.png` show them all.

| Maze | Cells | Shortest way out (steps) | With a map drawn on the way (steps) | Lost player (steps) | Dead ends | Hand on the wall | |
|---|---|---|---|---|---|---|---|
{rows}

*With a map drawn on the way* = average of 24 walks by somebody who draws a perfect map while walking and always goes on to the nearest place
not seen yet (without pen and paper it takes far longer). *Lost player* = average of 100 simulated walks by somebody who remembers nothing, turns at random and turns back only at
dead ends. One step = one cell (5 m in Labyrinth level 1). From every place one can get to, the exit can still be reached.

## Text format

A cell is at column `2x+1`, row `2y+1`; the characters between cells are the walls. Row 0 = the top of the picture;
down the picture is +Y in the game. Floors follow each other from the lowest up, with an empty line in between.

- `#` wall / solid, `.` open, `S` start, `E` exit
- `>` `<` `^` `v` in a wall's place: one-way gate, passable only that way
- `a` `b` `c` keys, `A` `B` `C` the doors they open
- `O` a hole in the floor (a dead end): one falls to the same place on the floor below, or, if there is an `o` (closed all round), through
  that to the floor under it
- `U` bottom of a staircase, `D` its top: one cell further AWAY from `U`'s only opening, on the next floor. Two cells
  long like the staircases of `LabyrinthLayout`; the cell under the top and the one over the bottom are solid here.
""")


if __name__ == "__main__":
    main()
