#!/usr/bin/env python3
"""V7.5 maze layout generator.

Rebuilds the interior walls of the maze on a regular grid whose corridors are >= 1.35 m wide (walls are 0.30 m thick),
keeping the authored footprint: entry door Puerta_Lab_1 (7.82, 10.5), the safe nook with its table in the north-west
corner, the east wall and the building shell. Deterministic for a given seed.

usage: generate_maze.py <seed> -> prints layout metrics; import `build_layout(seed)` for the full structure.
"""
import random, sys, math, heapq

WEST, EAST = -10.74, 7.82           # centre lines of the west and east boundary walls
SOUTH, NORTH = 8.025, 19.96         # south wall of the maze / north boundary
NX, NY = 11, 7
XS = [WEST + k * (EAST - WEST) / NX for k in range(NX + 1)]
YS = [SOUTH + k * (NORTH - SOUTH) / NY for k in range(NY + 1)]
T = 0.15                            # half thickness
ENTRY = (NX - 1, 1)                 # cell behind Puerta_Lab_1
NOOK = {(0, 5), (1, 5), (0, 6), (1, 6)}
NOOKN = (-1, -1)


def node(c):
    return NOOKN if c in NOOK else c


def neighbours(c):
    i, j = c
    for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        n = (i + di, j + dj)
        if 0 <= n[0] < NX and 0 <= n[1] < NY:
            yield n


def edges():
    out = []
    for i in range(NX):
        for j in range(NY):
            for n in ((i + 1, j), (i, j + 1)):
                if n[0] < NX and n[1] < NY and not ((i, j) in NOOK and n in NOOK):
                    out.append(((i, j), n))
    return out


def build_layout(seed, braid=0.35):
    rnd = random.Random(seed)
    cells = [(i, j) for i in range(NX) for j in range(NY)]
    visited = {ENTRY: True}
    passages = set()
    stack = [ENTRY]
    nook_gate = None
    # randomised DFS over cells; the nook is reached through exactly one gate
    while stack:
        c = stack[-1]
        opts = [n for n in neighbours(c) if n not in visited and not (c in NOOK and n in NOOK)]
        if c in NOOK:
            opts = [n for n in opts if n not in NOOK]
        # the nook behaves as one node: once any nook cell is visited, the others count as visited
        opts = [n for n in opts if not (n in NOOK and any(k in visited for k in NOOK))]
        if not opts:
            stack.pop()
            continue
        # prefer continuing straight (longer corridors)
        prev = stack[-2] if len(stack) > 1 else None
        straight = None
        if prev:
            straight = (c[0] + (c[0] - prev[0]), c[1] + (c[1] - prev[1]))
        n = straight if straight in opts and rnd.random() < 0.45 else rnd.choice(opts)
        passages.add(frozenset((c, n)))
        visited[n] = True
        if n in NOOK:
            nook_gate = (c, n)
            for k in NOOK:
                visited[k] = True
        stack.append(n)
    # cells of the nook are all one room
    for a in NOOK:
        for b in NOOK:
            if a != b and b in neighbours(a):
                passages.add(frozenset((a, b)))
    # braiding: open some dead ends to create loops (never a second nook gate)
    deg = {}
    for p in passages:
        for c in p:
            deg[c] = deg.get(c, 0) + 1
    for c in cells:
        if c in NOOK or c == ENTRY or deg.get(c, 0) != 1 or rnd.random() > braid:
            continue
        opts = [n for n in neighbours(c) if n not in NOOK and frozenset((c, n)) not in passages]
        if opts:
            passages.add(frozenset((c, rnd.choice(opts))))
    return dict(passages=passages, nook_gate=nook_gate, seed=seed)


def graph(layout):
    g = {}
    for p in layout["passages"]:
        a, b = tuple(p)
        g.setdefault(node(a), []).append(node(b))
        g.setdefault(node(b), []).append(node(a))
    return g


def cell_centre(c):
    return ((XS[c[0]] + XS[c[0] + 1]) / 2, (YS[c[1]] + YS[c[1] + 1]) / 2)


def shortest(layout):
    g = graph(layout)
    dist = {node(ENTRY): 0}
    pq = [(0, node(ENTRY))]
    prev = {}
    while pq:
        d, u = heapq.heappop(pq)
        if d > dist[u]:
            continue
        for v in g.get(u, []):
            if d + 1 < dist.get(v, 1e9):
                dist[v] = d + 1; prev[v] = u
                heapq.heappush(pq, (d + 1, v))
    path = [NOOKN]
    while path[-1] != node(ENTRY):
        path.append(prev[path[-1]])
    return dist.get(NOOKN), path[::-1], g


def wall_segments(layout):
    """Merged straight wall segments [(ax, c, h)] for every closed grid edge plus the boundaries."""
    segs = []
    passages = layout["passages"]
    # vertical internal lines x_k between cells (k-1, j) and (k, j)
    for k in range(1, NX):
        run = None
        for j in range(NY + 1):
            closed = j < NY and frozenset(((k - 1, j), (k, j))) not in passages and not ((k - 1, j) in NOOK and (k, j) in NOOK)
            if closed and run is None:
                run = j
            if not closed and run is not None:
                segs.append(("y", XS[k], YS[run], YS[j])); run = None
    for k in range(1, NY):
        run = None
        for i in range(NX + 1):
            closed = i < NX and frozenset(((i, k - 1), (i, k))) not in passages and not ((i, k - 1) in NOOK and (i, k) in NOOK)
            if closed and run is None:
                run = i
            if not closed and run is not None:
                segs.append(("x", YS[k], XS[run], XS[i])); run = None
    # boundaries: south, north, west (the east wall and the door belong to the building)
    segs.append(("x", YS[0], XS[0], XS[NX]))
    segs.append(("x", YS[NY], XS[0], XS[NX]))
    segs.append(("y", XS[0], YS[0], YS[NY]))
    out = []
    for ax, line, a, b in segs:
        a -= T; b += T
        h = (b - a) / 2
        c = (line, (a + b) / 2) if ax == "y" else ((a + b) / 2, line)
        out.append(dict(ax=ax, c=list(c), h=h))
    return out


def score(layout):
    length, path, g = shortest(layout)
    if length is None:
        return -1e9, None
    dead = sum(1 for u, n in g.items() if len(n) == 1 and u != NOOKN)
    junc = sum(1 for u, n in g.items() if len(n) >= 3)
    turns = 0
    for a, b, c in zip(path, path[1:], path[2:]):
        ca = cell_centre((0, 5) if a == NOOKN else a); cb = cell_centre((0, 5) if b == NOOKN else b); cc = cell_centre((0, 5) if c == NOOKN else c)
        if abs((cb[0] - ca[0]) * (cc[1] - cb[1]) - (cb[1] - ca[1]) * (cc[0] - cb[0])) > 1e-6:
            turns += 1
    s = -abs(length - 28) * 2 + min(dead, 14) + 0.6 * min(junc, 16) + 0.8 * min(turns, 12)
    return s, dict(length_cells=length, dead_ends=dead, junctions=junc, turns=turns, walls=len(wall_segments(layout)))


if __name__ == "__main__":
    best = None
    for seed in range(int(sys.argv[1]) if len(sys.argv) > 1 else 300):
        lay = build_layout(seed)
        if lay["nook_gate"] is None:
            continue
        s, info = score(lay)
        if best is None or s > best[0]:
            best = (s, seed, info)
    print(best)
