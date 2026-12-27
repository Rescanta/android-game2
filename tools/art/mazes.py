#!/usr/bin/env python3
"""Designs the maze collection of the LABYRINTH levels -> SourceArt/Mazes (text, pictures, solutions, README).

Levels 2-12 of the game are these mazes (GAME_LEVELS, `--game`). Seeded, so a rerun gives the same mazes. Every maze starts as a random spanning tree, is
improved by simulated annealing (long way out + many DEEP wrong turnings), then gets extra openings (loops) that
hardly shorten the way out, chosen so that keeping a hand on the left or right wall never leads to the exit.
Each text file is read back in and solved again from scratch before the README is written (`check`).

    tools/art/mazes.py [name ...] all mazes, or only the named ones (~10 minutes for all)
    tools/art/mazes.py --draw     only the pictures, dots and README again, from the text files
    tools/art/mazes.py --game     only Source/AndroidGame2/World/LabyrinthSketches.inl (what the game is compiled with), from the text files
    tools/art/mazes.py --check    only solve the existing text files again
"""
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
        """turn +1 = right hand on the wall, -1 = left hand. True if that finds the exit, whichever way one sets off."""
        for d0 in range(4):
            (c, held), d, seen = self.begin(), d0, set()
            while (c, held, d) not in seen:
                seen.add((c, held, d))
                for k in (turn, 0, -turn, 2):
                    if self.can_go(c, (d + k) % 4, held):
                        d = (d + k) % 4
                        c = self.nbr[c][d]
                        held = self.taken(c, held)
                        break
                if c == self.exit:
                    return True
        return False

    def wander(self, rng, runs):
        """Average steps of somebody who remembers nothing: random turnings, turns back only at dead ends.
        Infinite if a walk of 2,000,000 steps isn't enough."""
        total = 0
        for _ in range(runs):
            s, d, begun = self.begin(), -9, total
            while s[0] != self.exit:
                ways = list(self.moves(s))
                ahead = [m for m in ways if m[0] != (d + 2) % 4] if d >= 0 else ways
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
                        continue
                    g[2 * y + 1][2 * x + 1] = ("S" if c == self.start else "E" if c == self.exit else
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
            m.solid[c] = s == "#"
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


def add_loops(m, rng, count):
    """Opens walls, each making a loop of 12+ cells. The first one cuts the exit's walls off from the start's, so that both
    hand-on-wall rules fail (further openings can't undo that): the one that shortens the way out least. The others
    never shorten it. False if there is no good first one."""
    length = distances(m, m.start)[m.exit]
    walls = [(c, d) for c in m.cells() for d in (E, S)
             if m.nbr[c][d] >= 0 and not m.open[c][d] and m.exit not in (c, m.nbr[c][d])]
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
    ("easy_1_first_steps", "First steps", "Hardly any wrong turnings.",
     dict(w=7, h=7, start=(0, 6), exit=(6, 0), easy=1.6, seed=1)),
    ("easy_2_garden", "Garden", "A few short dead ends.",
     dict(w=10, h=10, start=(0, 9), exit=(9, 0), easy=2.2, seed=2)),
    ("easy_3_warm_up", "Warm-up", "The step up to the hard ones.",
     dict(w=14, h=14, start=(0, 13), exit=(13, 0), easy=3.2, seed=3)),
]


# Level 2, 3, 4 ... of the game, easiest first (level 1 is made in LabyrinthLayout.cpp). `First steps` is left out: too easy.
GAME_LEVELS = ["easy_2_garden", "easy_3_warm_up", "hard_1_long_way", "hard_2_next_door", "hard_4_round_tower", "hard_3_roundabouts",
               "hard_5_three_keys", "hard_7_two_storeys", "hard_9_giant", "hard_8_three_storeys", "hard_6_no_way_back"]
GAME_FILE = OUT.parents[1] / "Source" / "AndroidGame2" / "World" / "LabyrinthSketches.inl"


def write_game_file():
    specs = {s[0]: s for s in SPECS}
    out = ["// Made by tools/art/mazes.py --game from SourceArt/Mazes/*.txt (don't edit by hand; text format: README.md there).",
           "// { title, steps of the shortest way out as tools/art/mazes.py found it, the maze }, levels 2, 3, 4 ..."]
    for name in GAME_LEVELS:
        text = (OUT / f"{name}.txt").read_text()
        path, _ = Maze.parse(text).solve()
        out.append(f'{{ TEXT("{specs[name][1]}"), {len(path) - 1}, // {name}')
        out += [f'\tTEXT("{line}\\n")' for line in text.rstrip("\n").split("\n")]
        out.append("},")
    GAME_FILE.write_text("\n".join(out) + "\n")


def design(spec):
    name, _, _, o = spec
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
    if "easy" in o:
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
            anneal(m, rng, 60000, forced)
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
    left, right = m.hand_on_wall(-1), m.hand_on_wall(1)
    assert "easy" in o or not (left or right), name
    walks = zip(path, path[1:])
    assert all(m.nbr[a][d] == b and m.open[a][d] for a, b in walks for d in [m.nbr[a].index(b)]), name
    reached = {m.start}
    todo = [m.start]
    while todo:
        c = todo.pop()
        for d in range(4):
            if m.open[c][d] and m.nbr[c][d] not in reached:
                reached.add(m.nbr[c][d])
                todo.append(m.nbr[c][d])
    assert len(reached) == len(m.cells()), f"{name}: closed-off cells"
    return dict(name=name, title=title, note=note, m=m, path=path, steps=len(path) - 1, cells=len(m.cells()),
                lost=m.wander(random.Random(5), 100), hand=left or right,
                dead=sum(sum(m.open[c]) == 1 for c in m.cells() if c not in (m.start, m.exit)))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if "--game" in sys.argv:
        write_game_file()
        return
    with Pool() as pool:
        if not {"--check", "--draw"} & set(sys.argv):
            named = [s for s in SPECS if s[0] in sys.argv]
            pool.map(design, named or SPECS, 1)
        results = pool.map(check, SPECS, 1)
    for r in results:
        print(f"{r['name']:22} cells {r['cells']:5}  way out {r['steps']:4}  wanderer {r['lost']:7.0f}  "
              f"dead ends {r['dead']:4}  hand on wall finds it: {r['hand']}")
    if "--check" in sys.argv:
        return
    plain = []
    for r in results:
        plain.append(draw(r["m"], r["title"]))
        (OUT / f"{r['name']}_dots.txt").write_text(r["m"].dots())
        plain[-1].save(OUT / f"{r['name']}.png", optimize=True)
        draw(r["m"], r["title"] + " - solution", r["path"]).save(OUT / f"{r['name']}_solution.png", optimize=True)
    sheet(plain[:9], 3, 900).save(OUT / "overview_hard.png", optimize=True)
    sheet(plain[9:], 3, 500).save(OUT / "overview_easy.png", optimize=True)
    rows = "\n".join(f"| `{r['name']}` | {r['m'].w} x {r['m'].h}{' x %d floors' % r['m'].floors if r['m'].floors > 1 else ''}"
                     f" | {r['steps']} | {'over 2000000' if r['lost'] == math.inf else '%.0f' % r['lost']} | {r['dead']} | {'works' if r['hand'] else 'fails'} | {r['note']} |"
                     for r in results)
    write_game_file()
    (OUT / "README.md").write_text(f"""# Mazes of the LABYRINTH levels

Made by `tools/art/mazes.py` (don't edit by hand; `--check` solves all of them again). Levels 2-12 of the game are, in this order:
{', '.join(f'{i} `{n}`' for i, n in enumerate(GAME_LEVELS, 2))} (`--game` -> `World/LabyrinthSketches.inl`).
The pictures are true maps of those levels, seen from above.
Per maze: `.txt` (the data), `.png`, `_solution.png` (shortest way out in red),
`_dots.txt` (to look at: dots = walls, a gap in the outer wall = entrance / exit). `overview_*.png` show them all.

| Maze | Cells | Shortest way out (steps) | Lost player (steps) | Dead ends | Hand on the wall | |
|---|---|---|---|---|---|---|
{rows}

*Lost player* = average of 100 simulated walks by somebody who remembers nothing, turns at random and turns back only at
dead ends. One step = one cell (5 m in Labyrinth level 1). From every place one can get to, the exit can still be reached.

## Text format

A cell is at column `2x+1`, row `2y+1`; the characters between cells are the walls. Row 0 = the top of the picture;
down the picture is +Y in the game. Floors follow each other from the lowest up, with an empty line in between.

- `#` wall / solid, `.` open, `S` start, `E` exit
- `>` `<` `^` `v` in a wall's place: one-way gate, passable only that way
- `a` `b` `c` keys, `A` `B` `C` the doors they open
- `U` bottom of a staircase, `D` its top: one cell further AWAY from `U`'s only opening, on the next floor. Two cells
  long like the staircases of `LabyrinthLayout`; the cell under the top and the one over the bottom are solid here.
""")


if __name__ == "__main__":
    main()
