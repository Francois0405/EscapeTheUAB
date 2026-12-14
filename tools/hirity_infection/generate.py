#!/usr/bin/env python3
"""HIRITY_CORRUPTION_V9 offline generator (deterministic, seed in config.json).

Space-colonization inspired growth over the real surfaces of the server room:
several roots start at different racks, grow over rack fronts/tops, the back
wall, side walls, floor and ceiling, and compete for irregular attractor
points. The result is written as

  assets/models/hirity_core/infection/infection_roots.bin   3D roots (thick branches)
  assets/models/hirity_core/infection/infection_mask.png    surface atlas (R dark, G core, B appear time, A phase)
  assets/models/hirity_core/infection/infection_stats.json  statistics used by tests
  src/rendering/InfectionLayout.h                           atlas regions + timeline constants (single source of truth)

Usage:  python tools/hirity_infection/generate.py [--config path] [--preview dir]
Needs numpy, scipy and Pillow. No external services, no downloaded assets.
"""
import argparse
import hashlib
import json
import math
import struct
import sys
import types
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage

REPO = Path(__file__).resolve().parents[2]
OUT_MODEL_DIR = REPO / "assets/models/hirity_core/infection"
OUT_HEADER = REPO / "src/rendering/InfectionLayout.h"

AXES = {0: "x", 1: "y", 2: "z"}
TANGENT = {2: (0, 1), 1: (0, 2), 0: (1, 2)}  # normal axis -> (u axis, v axis)


def hex_to_srgb(h):
    h = h.lstrip("#")
    return [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]


class Patch:
    """Axis-aligned rectangular surface. u/v follow TANGENT[normal axis]."""

    def __init__(self, name, group, axis, sign, plane, umin, umax, vmin, vmax, tol=0.06):
        self.name, self.group, self.axis, self.sign, self.plane = name, group, axis, sign, plane
        self.umin, self.umax, self.vmin, self.vmax = umin, umax, vmin, vmax
        self.tol = tol
        self.index = -1

    @property
    def w(self):
        return self.umax - self.umin

    @property
    def h(self):
        return self.vmax - self.vmin

    def to3d(self, u, v):
        ua, va = TANGENT[self.axis]
        p = np.zeros(3)
        p[self.axis] = self.plane
        p[ua] = u
        p[va] = v
        return p

    def normal(self):
        n = np.zeros(3)
        n[self.axis] = self.sign
        return n

    def inside(self, u, v, margin=0.0):
        return (self.umin + margin <= u <= self.umax - margin) and (self.vmin + margin <= v <= self.vmax - margin)


class Edge:
    """Crossing between two patches. param t in [0,1] runs along both segments."""

    def __init__(self, a, b, a0, a1, b0, b1, bridge=False):
        self.a, self.b = a, b
        self.a0, self.a1 = np.array(a0, float), np.array(a1, float)
        self.b0, self.b1 = np.array(b0, float), np.array(b1, float)
        self.bridge = bridge

    def point(self, side, t):
        if side == 0:
            return self.a0 + (self.a1 - self.a0) * t
        return self.b0 + (self.b1 - self.b0) * t

    def side_of(self, patch):
        return 0 if patch is self.a else 1


class Box:
    def __init__(self, lo, hi):
        self.lo, self.hi = np.array(lo, float), np.array(hi, float)

    def contains(self, p):
        return bool(np.all(p >= self.lo) and np.all(p <= self.hi))


class Room:
    def __init__(self, cfg):
        self.cfg = cfg
        r = cfg["room"]
        self.x0, self.x1, self.y0, self.y1 = r["x0"], r["x1"], r["y0"], r["y1"]
        self.zf, self.zc = r["floorZ"], r["ceilingZ"]
        rk = cfg["racks"]
        self.rack_ids = rk["ids"]
        self.rack_y = rk["y"]
        self.rack_hw = rk["halfWidth"]
        self.rack_hd = rk["halfDepth"]
        self.rack_h = rk["height"]
        self.rack_x = [self._rack_x(i) for i in range(len(self.rack_ids))]
        self.ztop = self.zf + self.rack_h
        self.yfront = self.rack_y + self.rack_hd   # fronts face +y (towards the door)
        self.yback = self.rack_y - self.rack_hd
        self.patches = {}
        self.edges = []
        self.boxes = []
        self._build()

    def _rack_x(self, i):
        # positions come from the scene file; fall back to the nominal pitch
        return self.cfg["_rackX"][i]

    def add(self, p):
        p.index = len(self.patches)
        self.patches[p.name] = p
        return p

    def _build(self):
        x0, x1, y0, y1, zf, zc = self.x0, self.x1, self.y0, self.y1, self.zf, self.zc
        add = self.add
        add(Patch("ceiling", "ceiling", 2, -1, zc, x0, x1, y0, y1))
        add(Patch("floor", "floor", 2, +1, zf, x0, x1, y0, y1))
        add(Patch("wallS", "wall", 1, +1, y0, x0, x1, zf, zc))
        add(Patch("wallN", "wall", 1, -1, y1, x0, x1, zf, zc))
        add(Patch("wallW", "wall", 0, +1, x0, y0, y1, zf, zc))
        add(Patch("wallE", "wall", 0, -1, x1, y0, y1, zf, zc))
        hw = self.rack_hw
        n = len(self.rack_ids)
        for i in range(n):
            cx = self.rack_x[i]
            add(Patch(f"rack_top{i}", "rack_top", 2, +1, self.ztop, cx - hw, cx + hw, self.yback, self.yfront, tol=0.07))
            add(Patch(f"rack_front{i}", "rack_front", 1, +1, self.yfront, cx - hw, cx + hw, zf, self.ztop, tol=0.09))
        xe = self.rack_x[0] + hw
        xw = self.rack_x[n - 1] - hw
        add(Patch("rack_sideE", "rack_side", 0, +1, xe, self.yback, self.yfront, zf, self.ztop, tol=0.08))
        add(Patch("rack_sideW", "rack_side", 0, -1, xw, self.yback, self.yfront, zf, self.ztop, tol=0.08))

        P = self.patches

        def edge(a, b, a0, a1, b0=None, b1=None, bridge=False):
            self.edges.append(Edge(P[a], P[b], a0, a1, b0 if b0 is not None else a0, b1 if b1 is not None else a1, bridge))

        # room shell
        edge("ceiling", "wallS", (x0, y0, zc), (x1, y0, zc))
        edge("ceiling", "wallN", (x0, y1, zc), (x1, y1, zc))
        edge("ceiling", "wallW", (x0, y0, zc), (x0, y1, zc))
        edge("ceiling", "wallE", (x1, y0, zc), (x1, y1, zc))
        edge("wallS", "wallW", (x0, y0, zf), (x0, y0, zc))
        edge("wallS", "wallE", (x1, y0, zf), (x1, y0, zc))
        edge("wallN", "wallW", (x0, y1, zf), (x0, y1, zc))
        edge("wallN", "wallE", (x1, y1, zf), (x1, y1, zc))
        edge("floor", "wallS", (x0, y0, zf), (x1, y0, zf))
        edge("floor", "wallN", (x0, y1, zf), (x1, y1, zf))
        edge("floor", "wallW", (x0, y0, zf), (x0, y1, zf))
        edge("floor", "wallE", (x1, y0, zf), (x1, y1, zf))
        # racks
        for i in range(n):
            cx = self.rack_x[i]
            xa, xb = cx - hw, cx + hw
            edge(f"rack_front{i}", f"rack_top{i}", (xa, self.yfront, self.ztop), (xb, self.yfront, self.ztop))
            edge(f"rack_front{i}", "floor", (xa, self.yfront, zf), (xb, self.yfront, zf))
            # back edge of the top -> back wall: a short bridge over the ~12 cm gap
            edge(f"rack_top{i}", "wallS", (xa, self.yback, self.ztop), (xb, self.yback, self.ztop),
                 (xa, y0, self.ztop), (xb, y0, self.ztop), bridge=True)
            if i + 1 < n:
                nx = self.rack_x[i + 1]
                # neighbours: bridge over the ~11 cm gap (fronts and tops)
                edge(f"rack_front{i}", f"rack_front{i + 1}", (xa, self.yfront, zf + 0.3), (xa, self.yfront, self.ztop - 0.05),
                     (nx + hw, self.yfront, zf + 0.3), (nx + hw, self.yfront, self.ztop - 0.05), bridge=True)
                edge(f"rack_top{i}", f"rack_top{i + 1}", (xa, self.yback, self.ztop), (xa, self.yfront, self.ztop),
                     (nx + hw, self.yback, self.ztop), (nx + hw, self.yfront, self.ztop), bridge=True)
        # end sides
        edge("rack_sideE", "rack_top0", (xe, self.yback, self.ztop), (xe, self.yfront, self.ztop))
        edge("rack_sideE", "rack_front0", (xe, self.yfront, zf), (xe, self.yfront, self.ztop))
        edge("rack_sideE", "floor", (xe, self.yback, zf), (xe, self.yfront, zf))
        edge("rack_sideW", f"rack_top{n - 1}", (xw, self.yback, self.ztop), (xw, self.yfront, self.ztop))
        edge("rack_sideW", f"rack_front{n - 1}", (xw, self.yfront, zf), (xw, self.yfront, self.ztop))
        edge("rack_sideW", "floor", (xw, self.yback, zf), (xw, self.yfront, zf))
        # the side faces reach the back wall only through the gap (bridge)
        edge("rack_sideE", "wallS", (xe, self.yback, zf + 1.0), (xe, self.yback, self.ztop),
             (xe, y0, zf + 1.0), (xe, y0, self.ztop), bridge=True)

        # exclusion volumes (world AABBs): openings, fixture, hidden or walking space
        d = self.cfg["door"]
        dx, dhw, dh, dm = d["x"], d["halfWidth"], d["height"], d["margin"]
        self.boxes.append(Box((dx - dhw - dm, y1 - 0.4, zf - 0.1), (dx + dhw + dm, y1 + 0.2, zf + dh + dm)))     # doorway
        self.boxes.append(Box((dx - dhw - 0.45, y1 - 1.15, zf - 0.1), (dx + dhw + 0.45, y1 + 0.2, zf + 0.25)))    # floor in front of the door
        f = self.cfg["ceilingFixture"]
        self.boxes.append(Box((f["x"] - f["halfX"], f["y"] - f["halfY"], zc - 0.35), (f["x"] + f["halfX"], f["y"] + f["halfY"], zc + 0.05)))
        xr0, xr1 = self.rack_x[n - 1] - hw + 0.004, self.rack_x[0] + hw - 0.004
        self.boxes.append(Box((xr0, y0 - 0.1, zf - 0.1), (xr1, self.yfront - 0.004, self.ztop - 0.03)))           # hidden behind/under racks

    def excluded(self, p, patch=None):
        for b in self.boxes:
            if b.contains(p):
                # the hidden-behind-racks box must not block the rack patches themselves
                if patch is not None and patch.group in ("rack_top", "rack_front", "rack_side") and b is self.boxes[3]:
                    continue
                return True
        return False

    def valid(self, patch, u, v, margin=0.012):
        if not patch.inside(u, v, margin):
            return False
        p = patch.to3d(u, v)
        if self.excluded(p, patch):
            return False
        if patch.name == "floor":
            return self._floor_band(u, v)
        return True

    def _floor_band(self, u, v):
        g = self.cfg["growth"]
        # floor roots stay near the racks and the walls, never across the walking area
        near_rack = (v <= self.yfront + g["floorBandRackFront"]) and (self.rack_x[-1] - 0.9 <= u <= self.rack_x[0] + 0.9)
        near_wall = (u - self.x0 < g["floorBandWall"]) or (self.x1 - u < g["floorBandWall"]) or (v - self.y0 < 0.25)
        return near_rack or near_wall


def load_rack_positions(cfg):
    scene = json.loads((REPO / cfg["scene"]).read_text(encoding="utf-8"))
    objects = {o["id"]: o for o in scene["objects"]}
    xs = []
    rk = cfg["racks"]
    for rid in rk["ids"]:
        o = objects[rid]
        pos, half, scale = o["position"], o["physics"]["halfSize"], o["scale"]
        xs.append(pos[0])
        assert abs(pos[1] - rk["y"]) < 1e-3 and abs(pos[2] - cfg["room"]["floorZ"]) < 1e-3, rid
        # rotation (90, 0, 180): local x is the width, local y the height and local z the depth
        assert [round(a) for a in o["rotation"]] == [90, 0, 180], rid
        assert abs(half[0] * scale[0] - rk["halfWidth"]) < 1e-3, rid
        assert abs(2 * half[1] * scale[1] - rk["height"]) < 1e-3, rid
        assert abs(half[2] * scale[2] - rk["halfDepth"]) < 1e-3, rid
    # east to west: the end sides and the bridges between neighbours rely on this order
    assert all(a > b for a, b in zip(xs, xs[1:])), "racks must be listed from east to west"
    return xs


# ---------------------------------------------------------------------------------------------
# growth
# ---------------------------------------------------------------------------------------------
class Node:
    __slots__ = ("patch", "u", "v", "pos", "parent", "root", "trunk", "heading", "children", "t", "radius", "leaves", "order", "link", "birth", "drift")

    def __init__(self, patch, u, v, parent, root, trunk, heading, link=False, birth=0):
        self.patch, self.u, self.v = patch, u, v
        self.pos = patch.to3d(u, v)
        self.parent, self.root, self.trunk, self.heading = parent, root, trunk, heading
        self.children = []
        self.t = 0.0
        self.radius = 0.0
        self.leaves = 0
        self.order = 0
        self.link = link      # first node after crossing an edge (joined to its parent by a crossing)
        self.birth = birth
        self.drift = 0.0      # smooth heading drift (curvature variation)


class Growth:
    def __init__(self, cfg, room, rng):
        self.cfg, self.room, self.rng = cfg, room, rng
        self.nodes = []
        self.g = cfg["growth"]
        self.attractors = {}  # patch name -> ndarray (m,2)
        self.crossings = []   # (edge, t) used to enforce spacing
        self.by_patch = {name: [] for name in room.patches}
        self.iteration = 0

    # -- helpers -----------------------------------------------------------------------------
    def add_node(self, patch, u, v, parent, root, trunk, heading, link=False):
        n = Node(patch, u, v, parent, root, trunk, heading, link, self.iteration)
        self.nodes.append(n)
        self.by_patch[patch.name].append(n)
        if parent is not None:
            parent.children.append(n)
        return n

    def sample_attractors(self):
        room, g = self.room, self.g
        dens = g["attractorsPerSquareMeter"]
        for name, p in room.patches.items():
            area = p.w * p.h
            n = int(area * dens[p.group] * self.cfg["growth"].get("patchDensityScale", {}).get(name, 1.0))
            pts = []
            tries = 0
            min_d = 0.55 / math.sqrt(max(dens[p.group], 1e-6))
            cand = []
            while len(pts) < n and tries < n * 30:
                tries += 1
                u = self.rng.uniform(p.umin, p.umax)
                v = self.rng.uniform(p.vmin, p.vmax)
                if not room.valid(p, u, v, 0.02):
                    continue
                if pts:
                    a = np.array(pts)
                    if np.min((a[:, 0] - u) ** 2 + (a[:, 1] - v) ** 2) < min_d * min_d:
                        continue
                pts.append((u, v))
            self.attractors[name] = np.array(pts, float).reshape(-1, 2)

    def _step_valid(self, patch, u, v):
        return self.room.valid(patch, u, v, 0.012)

    def _try_step(self, node, dirvec, length):
        """Move from a node along a 2D direction; rotate away from invalid spots."""
        p = node.patch
        for ang in (0.0, 0.5, -0.5, 1.0, -1.0, 1.5, -1.5):
            c, s = math.cos(ang), math.sin(ang)
            d = np.array([dirvec[0] * c - dirvec[1] * s, dirvec[0] * s + dirvec[1] * c])
            u, v = node.u + d[0] * length, node.v + d[1] * length
            if self._step_valid(p, u, v):
                return u, v, d
        return None

    def _rand_unit(self):
        a = self.rng.uniform(0, 2 * math.pi)
        return np.array([math.cos(a), math.sin(a)])

    # -- trunks (explicit routes: coherent paths from rack to wall to ceiling) ------------------
    def find_edge(self, a, b):
        for e in self.room.edges:
            if (e.a is a and e.b is b) or (e.a is b and e.b is a):
                return e
        return None

    def resolve_route(self, root_cfg):
        room = self.room
        i = root_cfg["rack"]
        n = len(room.rack_ids)
        seq = []
        for tag in root_cfg["route"]:
            if tag == "rack_front":
                seq.append(room.patches[f"rack_front{i}"])
            elif tag == "rack_top":
                seq.append(room.patches[f"rack_top{i}"])
            elif tag == "rack_side":
                seq.append(room.patches["rack_sideE" if i == 0 else "rack_sideW"])
            else:
                seq.append(room.patches[tag])
        return seq

    def grow_trunk(self, root_id, root_cfg, start_time):
        room, rng = self.room, self.rng
        route = self.resolve_route(root_cfg)
        first = route[0]
        u0 = (first.umin + first.umax) / 2 + rng.uniform(-0.12, 0.12)
        v0 = first.vmin + 0.25 * first.h + rng.uniform(0.0, 0.2)
        if first.group == "rack_front":
            v0 = room.zf + rng.uniform(0.55, 0.95)
        while not room.valid(first, u0, v0):
            u0 += 0.02
        cur = self.add_node(first, u0, v0, None, root_id, True, np.array([0.0, 1.0]))
        cur.t = start_time
        for k in range(len(route) - 1):
            a, b = route[k], route[k + 1]
            edge = self.find_edge(a, b)
            if edge is None:
                raise RuntimeError(f"no edge between {a.name} and {b.name}")
            side = edge.side_of(a)
            # choose a crossing point valid on both sides, biased towards the final target
            best = None
            tx, ty = root_cfg["target"]
            cands = []
            for _ in range(60):
                t = rng.uniform(0.12, 0.88)
                pa = edge.point(0 if side == 0 else 1, t)
                pb = edge.point(1 - side, t)
                ua, va = TANGENT[a.axis]
                ub, vb = TANGENT[b.axis]
                if not room.valid(a, pa[ua], pa[va], 0.0) or not room.valid(b, pb[ub], pb[vb], 0.0):
                    continue
                dist = math.hypot(pb[0] - tx, pb[1] - ty)
                cands.append((dist + rng.uniform(0, 0.8), t))
            if not cands:
                raise RuntimeError(f"no valid crossing for {a.name}->{b.name}")
            t = sorted(cands)[0][1] if k == len(route) - 2 else rng.choice([c[1] for c in cands])
            pa = edge.point(side, t)
            ua, va = TANGENT[a.axis]
            target = np.array([pa[ua], pa[va]])
            cur = self.walk(cur, a, target, root_id, True)
            # crossing: a node on a at the edge point, then its twin on b
            n_edge = self.add_node(a, target[0], target[1], cur, root_id, True, cur.heading)
            pb = edge.point(1 - side, t)
            ub, vb = TANGENT[b.axis]
            cur = self.add_node(b, pb[ub], pb[vb], n_edge, root_id, True, cur.heading, link=True)
            self.crossings.append((edge, t))
        # last patch: wander toward the final target
        last = route[-1]
        ua, va = TANGENT[last.axis]
        tx, ty = root_cfg["target"]
        goal = np.array([tx, ty]) if last.axis == 2 else np.array([last.umin + last.w * rng.uniform(0.3, 0.7), last.vmin + last.h * rng.uniform(0.3, 0.7)])
        goal[0] = min(max(goal[0], last.umin + 0.1), last.umax - 0.1)
        goal[1] = min(max(goal[1], last.vmin + 0.1), last.vmax - 0.1)
        if not room.valid(last, goal[0], goal[1]):
            goal = np.array([cur.u, cur.v]) + rng.uniform(-0.3, 0.3, 2)
        self.walk(cur, last, goal, root_id, True)

    def walk(self, cur, patch, target, root_id, trunk):
        """Wander toward a 2D target in a patch with a smoothly varying heading (curvature variation)."""
        rng = self.rng
        step = self.g["stepLength"]
        angle_noise = 0.0
        for _ in range(400):
            to = target - np.array([cur.u, cur.v])
            dist = float(np.linalg.norm(to))
            if dist < step * 0.9:
                break
            direct = to / dist
            w = self.cfg["growth"]["trunkWander"]
            angle_noise = w["decay"] * angle_noise + rng.normal(0, w["sigma"])
            angle_noise = max(-w["clip"], min(w["clip"], angle_noise))
            c, s = math.cos(angle_noise), math.sin(angle_noise)
            d = np.array([direct[0] * c - direct[1] * s, direct[0] * s + direct[1] * c])
            d = d * 0.7 + cur.heading * 0.3
            d /= np.linalg.norm(d)
            res = self._try_step(cur, d, step * rng.uniform(0.8, 1.2))
            if res is None:
                break
            u, v, d = res
            cur = self.add_node(patch, u, v, cur, root_id, trunk, d)
        return cur

    # -- space colonization ----------------------------------------------------------------------
    def colonize(self):
        g, room, rng = self.g, self.room, self.rng
        R, K = g["influenceRadius"], g["killDistance"]
        split_ang = math.radians(g["splitAngleDegrees"])
        for it in range(g["maxIterations"]):
            self.iteration = it + 1
            grew = 0
            for name, patch in room.patches.items():
                A = self.attractors[name]
                if len(A) == 0:
                    continue
                idx = list(self.by_patch[name])
                if not idx:
                    continue
                N = np.array([[n.u, n.v] for n in idx])
                d2 = ((A[:, None, :] - N[None, :, :]) ** 2).sum(-1)
                near = d2.argmin(1)
                dmin = np.sqrt(d2[np.arange(len(A)), near])
                alive = np.ones(len(A), bool)
                alive[dmin < K] = False
                pull = {}
                for a_i in np.nonzero((dmin < R) & alive)[0]:
                    pull.setdefault(int(near[a_i]), []).append(A[a_i] - N[near[a_i]])
                new_nodes = []
                for local, vecs in pull.items():
                    if len(self.nodes) + len(new_nodes) > g["maxNodes"]:
                        break
                    node = idx[local]
                    vecs = [v / max(np.linalg.norm(v), 1e-9) for v in vecs]
                    mean = np.mean(vecs, axis=0)
                    if np.linalg.norm(mean) < 1e-6:
                        mean = vecs[0]
                    groups = [vecs]
                    if len(vecs) >= 2:
                        ang = [math.atan2(v[1], v[0]) for v in vecs]
                        spread = max(ang) - min(ang)
                        spread = min(spread, 2 * math.pi - spread)
                        if spread > split_ang and rng.random() < g["splitChance"]:
                            ref = vecs[0]
                            side = [ref[0] * v[1] - ref[1] * v[0] >= 0 and np.dot(ref, v) > -0.2 for v in vecs]
                            left = [v for v, s_ in zip(vecs, side) if s_]
                            right = [v for v, s_ in zip(vecs, side) if not s_]
                            if left and right:
                                groups = [left, right]
                    for gi, grp in enumerate(groups):
                        m = np.mean(grp, axis=0)
                        if np.linalg.norm(m) < 1e-6:
                            continue
                        m /= np.linalg.norm(m)
                        d = m * (1.0 - g["momentum"]) + node.heading * g["momentum"]
                        if np.linalg.norm(d) < 1e-6:
                            continue
                        d /= np.linalg.norm(d)
                        drift = node.drift * g["driftDecay"] + rng.normal(0, g["noise"]) + (0.0 if gi == 0 else (0.35 if rng.random() < 0.5 else -0.35))
                        drift = max(-0.8, min(0.8, drift))
                        cs, sn = math.cos(drift), math.sin(drift)
                        d = np.array([d[0] * cs - d[1] * sn, d[0] * sn + d[1] * cs])
                        length = g["stepLength"] * rng.uniform(0.75, 1.3) * (g["sideStepFactor"] if gi else 1.0)
                        res = self._try_step(node, d, length)
                        if res is None:
                            continue
                        u, v, dd = res
                        # avoid piling up nodes
                        too_close = np.min(((N[:, 0] - u) ** 2 + (N[:, 1] - v) ** 2)) < (g["stepLength"] * 0.45) ** 2
                        if too_close:
                            continue
                        new_nodes.append((node, u, v, dd, drift))
                self.attractors[name] = A[alive]
                for node, u, v, dd, drift in new_nodes:
                    child = self.add_node(patch, u, v, node, node.root, False, dd)
                    child.drift = drift
                    grew += 1
                    self._maybe_cross(child)
            if grew == 0:
                break
        return self.iteration

    def _maybe_cross(self, node):
        g, room, rng = self.g, self.room, self.rng
        patch = node.patch
        for e in room.edges:
            if e.a is not patch and e.b is not patch:
                continue
            side = e.side_of(patch)
            a, b = e.point(side, 0.0), e.point(side, 1.0)
            ab = b - a
            L = float(np.dot(ab, ab))
            t = float(np.clip(np.dot(node.pos - a, ab) / max(L, 1e-9), 0.0, 1.0))
            q = a + ab * t
            if np.linalg.norm(node.pos - q) > g["crossDistance"]:
                continue
            if rng.random() > g["crossChance"] * (0.45 if e.bridge else 1.0):
                continue
            if any(ed is e and abs(tt - t) * math.sqrt(L) < g["crossMinSpacing"] for ed, tt in self.crossings):
                continue
            other = e.b if side == 0 else e.a
            pb = e.point(1 - side, t)
            ub, vb = TANGENT[other.axis]
            if not room.valid(other, pb[ub], pb[vb], 0.0):
                continue
            att = self.attractors[other.name]
            if len(att) == 0 or np.sum(((att - np.array([pb[ub], pb[vb]])) ** 2).sum(1) < 1.6 ** 2) < 3:
                continue
            ua, va = TANGENT[patch.axis]
            n_edge = self.add_node(patch, q[ua], q[va], node, node.root, False, node.heading)
            self.add_node(other, pb[ub], pb[vb], n_edge, node.root, False, node.heading, link=True)
            self.crossings.append((e, t))
            return


# ---------------------------------------------------------------------------------------------
# post processing: radii, times, chains
# ---------------------------------------------------------------------------------------------
def finish_tree(cfg, room, gr, rng):
    nodes = gr.nodes
    # leaf counts (children are always created after their parent)
    for n in reversed(nodes):
        n.leaves = 1 if not n.children else sum(c.leaves for c in n.children)
    roots = [n for n in nodes if n.parent is None]
    rc = cfg["radius"]
    for r in roots:
        base = rng.uniform(0.016, rc["rootMax"])
        stack = [r]
        while stack:
            n = stack.pop()
            n.radius = max(0.0018, base * (n.leaves / r.leaves) ** rc["exponent"])
            stack.extend(n.children)
    # branch order: the child with most leaves continues the chain
    for n in nodes:
        if n.children:
            main = max(n.children, key=lambda c: c.leaves)
            for c in n.children:
                c.order = n.order if c is main else n.order + 1
    return roots


def assign_times(cfg, nodes, roots, rng, starts):
    gate = cfg["gating"]
    end_target = cfg["growthEndSeconds"]

    def compute(v):
        for n in nodes:
            if n.parent is None:
                n.t = starts[n.root]
                continue
            seglen = float(np.linalg.norm(n.pos - n.parent.pos))
            speed = v * (1.55 if n.trunk else (1.0 if n.order <= 1 else 0.85))
            g = gate[n.patch.group]
            n.t = max(n.parent.t + seglen / speed, g)
        return max(n.t for n in nodes)

    lo, hi = 0.002, 2.0
    for _ in range(50):
        mid = math.sqrt(lo * hi)
        if compute(mid) > end_target:
            lo = mid
        else:
            hi = mid
    compute(hi)
    return hi


def chains_of(nodes):
    """Chains: sequences of nodes starting at a root or a branch child."""
    chains = []
    starts = [n for n in nodes if n.parent is None]
    for n in nodes:
        if n.parent is not None and len(n.parent.children) > 1:
            main = max(n.parent.children, key=lambda c: c.leaves)
            if n is not main:
                starts.append(n)
    for s in starts:
        seq = [s]
        cur = s
        while cur.children:
            cur = max(cur.children, key=lambda c: c.leaves)
            seq.append(cur)
        chains.append(seq)
    return chains


# ---------------------------------------------------------------------------------------------
# 3D tubes
# ---------------------------------------------------------------------------------------------
def catmull(p0, p1, p2, p3, t):
    t2, t3 = t * t, t * t * t
    return 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3)


def chain_polyline(cfg, chain):
    """Centre line points (offset from the surface), radius, time, patch normal per node."""
    embed = cfg["radius"]["surfaceEmbed"]
    pts, rad, tim, nor = [], [], [], []
    first = chain[0]
    seq = chain
    if first.parent is not None:
        seq = [first.parent] + chain
    for n in seq:
        nrm = n.patch.normal()
        pts.append(n.pos + nrm * (n.radius * embed))
        rad.append(n.radius)
        tim.append(n.t)
        nor.append(nrm)
    return np.array(pts), np.array(rad), np.array(tim), np.array(nor)


def build_tube(cfg, chain, sides, spacing, rng, vertex_base, phase):
    pts, rad, tim, nor = chain_polyline(cfg, chain)
    if len(pts) < 2:
        return None
    n = len(pts)
    ext = np.vstack([2 * pts[0] - pts[1], pts, 2 * pts[-1] - pts[-2]])
    # arc length per input segment to place rings
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    total = float(seg.sum())
    if total < 1e-4:
        return None
    rings = max(2, int(math.ceil(total / spacing)) + 1)
    samples = []
    cum = np.concatenate([[0], np.cumsum(seg)])
    for k in range(rings):
        s = total * k / (rings - 1)
        i = int(np.clip(np.searchsorted(cum, s, side="right") - 1, 0, n - 2))
        t = (s - cum[i]) / max(seg[i], 1e-9)
        c = catmull(ext[i], ext[i + 1], ext[i + 2], ext[i + 3], t)
        r = rad[i] + (rad[i + 1] - rad[i]) * t
        tm = tim[i] + (tim[i + 1] - tim[i]) * t
        nm = nor[i] + (nor[i + 1] - nor[i]) * t
        samples.append((c, r, tm, nm / max(np.linalg.norm(nm), 1e-9), s))
    verts, tris = [], []
    prevT = None
    ring_idx = []
    for k, (c, r, tm, nm, s) in enumerate(samples):
        if k + 1 < len(samples):
            T = samples[k + 1][0] - c
        else:
            T = c - samples[k - 1][0]
        T = T / max(np.linalg.norm(T), 1e-9)
        up = nm - T * np.dot(nm, T)
        if np.linalg.norm(up) < 1e-4:
            up = np.array([0, 0, 1.0]) - T * T[2]
        up /= np.linalg.norm(up)
        B = np.cross(T, up)
        kn = cfg["geometry"]["knot"]
        knot = 1.0 + kn * math.sin(s * 17.0 + phase * 6.28) + 0.5 * kn * math.sin(s * 41.0 + phase * 11.0)
        taper = 1.0
        if k == len(samples) - 1:
            taper = 0.35
        base = len(verts)
        for j in range(sides):
            th = 2 * math.pi * j / sides + 0.35 * math.sin(phase * 9.0)
            d = up * math.cos(th) + B * math.sin(th)
            verts.append((c, d, r * knot * taper, tm, phase, s, th))
        ring_idx.append(base)
    for k in range(len(ring_idx) - 1):
        a, b = ring_idx[k], ring_idx[k + 1]
        for j in range(sides):
            j2 = (j + 1) % sides
            tris.append((a + j, b + j, b + j2))
            tris.append((a + j, b + j2, a + j2))
    # closing cap at the tip
    tip_c, _, tip_t, _, tip_s = samples[-1]
    tip_idx = len(verts)
    verts.append((samples[-1][0] + (samples[-1][0] - samples[-2][0]) / max(np.linalg.norm(samples[-1][0] - samples[-2][0]), 1e-9) * samples[-1][1] * 0.6,
                  (samples[-1][0] - samples[-2][0]) / max(np.linalg.norm(samples[-1][0] - samples[-2][0]), 1e-9), 0.0, tip_t, phase, tip_s, 0.0))
    last = ring_idx[-1]
    for j in range(sides):
        tris.append((last + j, tip_idx, last + (j + 1) % sides))
    return verts, [(a + vertex_base, b + vertex_base, c + vertex_base) for a, b, c in tris], samples


def pack_roots(cfg, chains, rng):
    gcfg = cfg["geometry"]
    rcfg = cfg["radius"]
    budget = gcfg["budgetTriangles"]
    # priority: principal roots first, then thickest
    cand = []
    for ch in chains:
        base = ch[0]
        r = max(c.radius for c in ch)
        if r < rcfg["min3d"]:
            continue
        cand.append((0 if base.trunk or base.order == 0 else 1, base.order, -r, ch))
    cand.sort(key=lambda x: (x[0], x[1], x[2]))
    V, T, kept, sector_of = [], [], [], []
    tri_count = 0
    for _, _, _, ch in cand:
        r = max(c.radius for c in ch)
        sides = gcfg["sidesThick"] if r >= gcfg["thickRadius"] else gcfg["sidesThin"]
        est = (int(sum(np.linalg.norm(a.pos - b.pos) for a, b in zip(ch[:-1], ch[1:])) / gcfg["ringSpacing"]) + 2) * sides * 2 + sides
        if tri_count + est > budget:
            continue
        phase = (int(hashlib.md5(f"{ch[0].root}-{ch[0].u:.4f}-{ch[0].v:.4f}-{ch[0].patch.name}".encode()).hexdigest()[:6], 16) % 997) / 997.0
        res = build_tube(cfg, ch, sides, gcfg["ringSpacing"], rng, len(V), phase)
        if res is None:
            continue
        verts, tris, samples = res
        if tri_count + len(tris) > budget:
            continue
        V.extend(verts)
        T.extend(tris)
        tri_count += len(tris)
        kept.append(ch)
        sector_of.append((len(V) - len(verts), len(V), len(T) - len(tris), len(T), ch))
    return V, T, kept, sector_of


def sector_key(room, ch):
    first = ch[len(ch) // 2]
    grp = first.patch.group
    if grp == "ceiling":
        return 0 if first.pos[0] < (room.x0 + room.x1) / 2 else 1
    if grp == "wall":
        return 2
    return 3


def write_bin(path, room, V, T, sector_of):
    sectors = {}
    for vs, ve, ts, te, ch in sector_of:
        sectors.setdefault(sector_key(room, ch), []).append((ts, te))
    # reorder triangles so every sector is contiguous
    order, secdesc, tris_sorted = [], [], []
    for key in sorted(sectors):
        first = len(tris_sorted)
        for ts, te in sectors[key]:
            tris_sorted.extend(T[ts:te])
        cnt = len(tris_sorted) - first
        used = set()
        for tri in tris_sorted[first:]:
            used.update(tri)
        pts = np.array([V[i][0] for i in used])
        c = pts.mean(0)
        rad = float(np.max(np.linalg.norm(pts - c, axis=1))) + 0.1
        secdesc.append((first * 3, cnt * 3, c, rad))
    with open(path, "wb") as f:
        f.write(b"HIN9")
        f.write(struct.pack("<IIII", 1, len(V), len(tris_sorted) * 3, len(secdesc)))
        for first, cnt, c, rad in secdesc:
            f.write(struct.pack("<IIffff", first, cnt, c[0], c[1], c[2], rad))
        for c, d, r, tm, phase, s, ang in V:
            f.write(struct.pack("<11f", c[0], c[1], c[2], d[0], d[1], d[2], r, tm, phase, s, ang))
        for tri in tris_sorted:
            f.write(struct.pack("<III", *tri))
    return len(tris_sorted)


# ---------------------------------------------------------------------------------------------
# surface masks (atlas)
# ---------------------------------------------------------------------------------------------
def smooth_noise(shape, scale, rng):
    small = rng.random((max(2, shape[0] // scale + 2), max(2, shape[1] // scale + 2)))
    big = ndimage.zoom(small, (shape[0] / small.shape[0] * 1.0, shape[1] / small.shape[1] * 1.0), order=3)
    return big[:shape[0], :shape[1]]


def pack_atlas(patches, size, ppm, pad):
    """Shelf packing; returns placements or None when it does not fit."""
    items = []
    for p in patches:
        w = int(math.ceil(p.w * ppm)) + 2 * pad
        h = int(math.ceil(p.h * ppm)) + 2 * pad
        items.append((h, w, p))
    items.sort(key=lambda x: (-x[0], -x[1]))
    x = y = shelf = 0
    out = {}
    for h, w, p in items:
        if x + w > size:
            x, y, shelf = 0, y + shelf, 0
        if y + h > size or w > size:
            return None
        out[p.name] = (x, y, w, h)
        x += w
        shelf = max(shelf, h)
    return out


def chaikin(points, iterations):
    """Corner cutting on (u, v, r, t) tuples; endpoints are kept."""
    pts = list(points)
    for _ in range(iterations):
        if len(pts) < 3:
            break
        out = [pts[0]]
        for p, q in zip(pts[:-1], pts[1:]):
            out.append(tuple(0.75 * a + 0.25 * b for a, b in zip(p, q)))
            out.append(tuple(0.25 * a + 0.75 * b for a, b in zip(p, q)))
        out.append(pts[-1])
        pts = out
    return pts


def surface_runs(chains):
    """Per chain, maximal runs of consecutive nodes on the same patch (no crossing links inside a run)."""
    runs = []
    for ch in chains:
        seq = list(ch)
        if seq[0].parent is not None and seq[0].parent.patch is seq[0].patch and not seq[0].link:
            seq = [seq[0].parent] + seq
        cur = [seq[0]]
        for n in seq[1:]:
            if n.patch is cur[-1].patch and not n.link:
                cur.append(n)
            else:
                if len(cur) >= 2:
                    runs.append(cur)
                cur = [n]
        if len(cur) >= 2:
            runs.append(cur)
    return runs


def rasterize_masks(cfg, room, nodes, chains, rng, placements, ppm, pad, size):
    atlas = np.zeros((size, size, 4), np.uint8)
    atlas[..., 2] = 255
    rc = cfg["raster"]
    runs_by_patch = {}
    for run in surface_runs(chains):
        runs_by_patch.setdefault(run[0].patch.name, []).append(run)
    children_by_patch = {}
    for n in nodes:
        if len(n.children) >= 2:
            children_by_patch.setdefault(n.patch.name, []).append(n)
    for name, patch in room.patches.items():
        x0, y0, w, h = placements[name]
        R = np.zeros((h, w), np.float32)
        G = np.zeros((h, w), np.float32)
        T = np.full((h, w), np.float32(1e9))
        PH = np.zeros((h, w), np.float32)
        yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
        U = patch.umin + (xx - pad + 0.5) / ppm
        V = patch.vmin + (yy - pad + 0.5) / ppm
        # domain warp: organic meander and ragged halo edges
        wob = smooth_noise((h, w), 16, rng).astype(np.float32) - 0.5
        wob2 = smooth_noise((h, w), 9, rng).astype(np.float32) - 0.5
        rag = smooth_noise((h, w), 4, rng).astype(np.float32) - 0.5
        Uw = U + rc["warp"] * wob
        Vw = V + rc["warp"] * wob2

        def paint(a, b, ra, rb, ta, tb, ph):
            hw_dark = (ra + rb) * 0.5 * rc["darkScale"] + rc["darkBase"]
            hw_core = max((ra + rb) * 0.5 * rc["coreScale"], rc["coreMin"])
            margin = hw_dark * 1.5 + rc["warp"]
            ulo, uhi = min(a[0], b[0]) - margin, max(a[0], b[0]) + margin
            vlo, vhi = min(a[1], b[1]) - margin, max(a[1], b[1]) + margin
            i0 = max(0, int((ulo - patch.umin) * ppm) + pad - 1)
            i1 = min(w, int((uhi - patch.umin) * ppm) + pad + 2)
            j0 = max(0, int((vlo - patch.vmin) * ppm) + pad - 1)
            j1 = min(h, int((vhi - patch.vmin) * ppm) + pad + 2)
            if i1 <= i0 or j1 <= j0:
                return
            u = Uw[j0:j1, i0:i1]
            v = Vw[j0:j1, i0:i1]
            ab = (b[0] - a[0], b[1] - a[1])
            L2 = ab[0] * ab[0] + ab[1] * ab[1]
            s = np.clip(((u - a[0]) * ab[0] + (v - a[1]) * ab[1]) / max(L2, 1e-9), 0, 1)
            d = np.hypot(u - (a[0] + s * ab[0]), v - (a[1] + s * ab[1]))
            dd = d * (1.0 + rc["ragged"] * rag[j0:j1, i0:i1])
            rdark = 1.0 - np.clip((dd - hw_dark * 0.25) / (hw_dark * 0.75), 0, 1)
            rdark = rdark * rdark * (3 - 2 * rdark)
            gcore = 1.0 - np.clip((dd - hw_core * 0.5) / (hw_core * 0.7), 0, 1)
            gcore = gcore * gcore * (3 - 2 * gcore)
            tl = ta + (tb - ta) * s
            Rs, Gs, Ts, Ps = R[j0:j1, i0:i1], G[j0:j1, i0:i1], T[j0:j1, i0:i1], PH[j0:j1, i0:i1]
            better = (rdark > 0.02) & (tl < Ts)
            Ts[better] = tl[better]
            Ps[better] = ph
            np.maximum(Rs, rdark, out=Rs)
            np.maximum(Gs, gcore, out=Gs)

        for run in runs_by_patch.get(name, []):
            pts = [(n.u, n.v, n.radius, n.t) for n in run]
            ph = (int(hashlib.md5(f"{run[0].root}-{run[0].u:.3f}-{run[0].v:.3f}".encode()).hexdigest()[:6], 16) % 997) / 997.0
            sm = chaikin(pts, rc["smoothing"])
            for p0, p1 in zip(sm[:-1], sm[1:]):
                paint((p0[0], p0[1]), (p1[0], p1[1]), p0[2], p1[2], p0[3], p1[3], ph)
        # ganglia: small luminous nodules where a branch splits (organic, not a plain wire)
        for n in children_by_patch.get(name, []):
            if n.radius < rc["noduleMinRadius"] or rng.random() > rc["noduleChance"]:
                continue
            paint((n.u, n.v), (n.u, n.v), n.radius * rc["noduleScale"], n.radius * rc["noduleScale"], n.t, n.t,
                  (int(hashlib.md5(f"{n.u:.3f}{n.v:.3f}".encode()).hexdigest()[:6], 16) % 997) / 997.0)
        covered = T < 1e8
        if covered.any():
            idx = ndimage.distance_transform_edt(~covered, return_distances=False, return_indices=True)
            T = T[idx[0], idx[1]]
            PH = PH[idx[0], idx[1]]
        else:
            T[:] = cfg["timeline"]["maskSeconds"]
        tm = np.clip(T / cfg["timeline"]["maskSeconds"], 0, 1)
        tile = np.zeros((h, w, 4), np.uint8)
        tile[..., 0] = np.round(R * 255)
        tile[..., 1] = np.round(G * 255)
        tile[..., 2] = np.round(tm * 255)
        tile[..., 3] = np.round(PH * 255)
        atlas[y0:y0 + h, x0:x0 + w] = tile
    return atlas


# ---------------------------------------------------------------------------------------------
# header
# ---------------------------------------------------------------------------------------------
def write_header(cfg, room, placements, size, ppm, pad, stats, out_path=OUT_HEADER):
    c = cfg["colors"]
    tl = cfg["timeline"]
    lines = ["// GENERATED by tools/hirity_infection/generate.py from tools/hirity_infection/config.json. DO NOT EDIT.",
             "// HIRITY_CORRUPTION_V9: atlas regions and timeline constants shared by desktop and Quest.",
             "#pragma once",
             "#include <array>",
             "",
             "namespace rendering::infection {",
             f"inline constexpr unsigned kSeed = {cfg['seed']}u;",
             f"inline constexpr float kGreenSrgb[3] = {{{', '.join('%.5ff' % x for x in hex_to_srgb(c['greenSrgb']))}}};",
             f"inline constexpr float kLilacSrgb[3] = {{{', '.join('%.5ff' % x for x in hex_to_srgb(c['lilacSrgb']))}}};",
             f"inline constexpr float kBaseSrgb[3] = {{{', '.join('%.5ff' % x for x in hex_to_srgb(c['baseSrgb']))}}};",
             f"inline constexpr float kTransitionStart = {tl['transitionStart']:.1f}f;",
             f"inline constexpr float kTransitionEnd = {tl['transitionEnd']:.1f}f;",
             f"inline constexpr float kSpatialSpreadSeconds = {tl['spatialSpreadSeconds']:.1f}f;",
             f"inline constexpr float kRevealSoftSeconds = {tl['revealSoftSeconds']:.1f}f;",
             f"inline constexpr float kRootGrowSeconds = {tl['rootGrowSeconds']:.1f}f;",
             f"inline constexpr float kMaskSeconds = {tl['maskSeconds']:.1f}f;",
             f"inline constexpr float kGrowthEndSeconds = {cfg['growthEndSeconds']:.1f}f;",
             f"inline constexpr int kAtlasSize = {size};",
             "",
             "struct Region {",
             "    const char* name;",
             "    int axis;           // normal axis: 0=x 1=y 2=z",
             "    float sign;         // +1 / -1 along the axis (towards the room)",
             "    float plane;        // coordinate of the surface along the axis",
             "    float uMin, uMax, vMin, vMax;   // tangent axes: axis 2 -> (x,y), 1 -> (x,z), 0 -> (y,z)",
             "    float atlasX, atlasY, atlasW, atlasH; // normalised rectangle of the island (without padding)",
             "    float tolerance;",
             "};",
             f"inline constexpr int kRegionCount = {len(room.patches)};",
             "inline constexpr Region kRegions[kRegionCount] = {"]
    for name, p in room.patches.items():
        x0, y0, w, h = placements[name]
        ax = (x0 + pad) / size
        ay = (y0 + pad) / size
        aw = math.ceil(p.w * ppm) / size
        ah = math.ceil(p.h * ppm) / size
        # the shader maps u in [uMin, uMax] onto the island; keep the extent that was rasterised
        lines.append(f'    {{"{name}", {p.axis}, {p.sign:.1f}f, {p.plane:.5f}f, {p.umin:.5f}f, {p.umin + math.ceil(p.w * ppm) / ppm:.5f}f, '
                     f'{p.vmin:.5f}f, {p.vmin + math.ceil(p.h * ppm) / ppm:.5f}f, {ax:.6f}f, {ay:.6f}f, {aw:.6f}f, {ah:.6f}f, {p.tol:.3f}f}},')
    lines.append("};")
    recv = ["suelo", "techo", "pared_sur_s3_copy", "hirity_core_left_wall", "hirity_core_front_wall",
            "tabique_pasillo_laboratorio_s1_copy", "revestimiento_pasillo_laboratorio_01"] + cfg["racks"]["ids"]
    lines.append("inline constexpr const char* kReceivers[] = {" + ", ".join(f'"{r}"' for r in recv) + "};")
    lines.append(f"inline constexpr int kReceiverCount = {len(recv)};")
    lines.append(f"inline constexpr const char* kRootsFile = \"assets/models/hirity_core/infection/infection_roots.bin\";")
    lines.append(f"inline constexpr const char* kMaskFile = \"assets/models/hirity_core/infection/infection_mask.png\";")
    lines.append("} // namespace rendering::infection")
    Path(out_path).write_text("\n".join(lines) + "\n", encoding="utf-8")


# ---------------------------------------------------------------------------------------------
def segment_length(a, b):
    return float(np.linalg.norm(a.pos - b.pos))


def load_config(path):
    cfg = json.loads(Path(path).read_text(encoding="utf-8"))
    cfg.setdefault("scene", "assets/scenes/aula_informatica_calibrada.json")
    cfg["_rackX"] = load_rack_positions(cfg)
    return cfg


def build(cfg):
    """Deterministic pipeline: returns everything the writers and the tests need."""
    cfg.setdefault("scene", "assets/scenes/aula_informatica_calibrada.json")
    cfg["_rackX"] = load_rack_positions(cfg)
    rng = np.random.default_rng(cfg["seed"])
    room = Room(cfg)
    gr = Growth(cfg, room, rng)
    gr.sample_attractors()
    starts = {}
    for i, rc in enumerate(cfg["roots"]):
        starts[i] = [0.0, 5.0, 11.0, 17.0, 25.0, 33.0][i % 6]
        gr.grow_trunk(i, rc, starts[i])
    iters = gr.colonize()
    nodes = gr.nodes
    roots = finish_tree(cfg, room, gr, rng)
    speed = assign_times(cfg, nodes, roots, rng, starts)
    chains = chains_of(nodes)
    V, T, kept, sector_of = pack_roots(cfg, chains, rng)

    # statistics -------------------------------------------------------------------------------
    share = {"ceiling": 0.0, "wall": 0.0, "rack": 0.0, "floor": 0.0}
    total = 0.0
    for n in nodes:
        if n.parent is None or n.link:
            continue
        L = segment_length(n, n.parent)
        g = n.patch.group
        key = "rack" if g.startswith("rack") else g
        share[key] += L
        total += L
    def chain_len(c):
        return sum(segment_length(a, b) for a, b in zip(c[:-1], c[1:]))
    # secondary: first-order branches long enough to read as a branch of a principal root; the rest is fine detail
    sec = sum(1 for c in chains if c[0].parent is not None and c[0].order == 1 and chain_len(c) >= cfg["geometry"]["secondaryMinLength"])
    ter = sum(1 for c in chains if c[0].parent is not None and not (c[0].order == 1 and chain_len(c) >= cfg["geometry"]["secondaryMinLength"]))
    stats = {
        "seed": cfg["seed"], "iterations": iters, "nodes": len(nodes), "principalRoots": len(roots),
        "secondaryBranches": sec, "tertiaryBranches": ter, "totalLengthMeters": round(total, 2),
        "lengthShare": {k: round(v / total, 3) for k, v in share.items()},
        "triangles3d": len(T), "vertices3d": len(V), "rootChains3d": len(kept), "growthSpeedMetersPerSecond": round(speed, 4),
        "maxAppearSeconds": round(max(n.t for n in nodes), 1),
        "nodeCountByGroup": {},
    }
    for n in nodes:
        stats["nodeCountByGroup"][n.patch.group] = stats["nodeCountByGroup"].get(n.patch.group, 0) + 1
    stats["rootsFirstNode"] = [{"root": cfg["roots"][r.root]["name"], "rack": cfg["roots"][r.root]["rack"],
                                  "start": r.t, "baseRadius": round(r.radius, 4)} for r in roots]
    # growth timeline sampled at the preview states
    stats["revealedLengthShare"] = {}
    for s in cfg["timeline"]["phases"]:
        L = sum(segment_length(n, n.parent) for n in nodes if n.parent is not None and not n.link and n.t <= s)
        stats["revealedLengthShare"][str(s)] = round(L / total, 3)
    # same-patch segment crossings with excluded boxes (should be zero)
    bad = 0
    for n in nodes:
        if not room.valid(n.patch, n.u, n.v, 0.0) and not n.link and n.parent is not None:
            bad += 1
    stats["nodesInExclusion"] = bad

    return types.SimpleNamespace(cfg=cfg, room=room, nodes=nodes, roots=roots, chains=chains, V=V, T=T, kept=kept,
                                 sector_of=sector_of, stats=stats, speed=speed, starts=starts, rng=rng)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", default=str(Path(__file__).with_name("config.json")))
    ap.add_argument("--preview", default="")
    ap.add_argument("--no-write", action="store_true")
    ap.add_argument("--out-dir", default="", help="write the model/mask/stats here instead of assets/models/hirity_core/infection")
    ap.add_argument("--header", default="", help="write the layout header here instead of src/rendering/InfectionLayout.h")
    args = ap.parse_args()
    cfg = load_config(args.config)
    r = build(cfg)
    room, nodes, chains, V, T, sector_of, stats, rng = r.room, r.nodes, r.chains, r.V, r.T, r.sector_of, r.stats, r.rng
    # atlas ---------------------------------------------------------------------------------------
    size, pad = cfg["atlas"]["size"], cfg["atlas"]["padding"]
    ppm = float(cfg["atlas"]["pixelsPerMeter"])
    placements = None
    while placements is None:
        placements = pack_atlas(list(room.patches.values()), size, ppm, pad)
        if placements is None:
            ppm *= 0.95
    stats["atlasPixelsPerMeter"] = round(ppm, 1)
    atlas = rasterize_masks(cfg, room, nodes, chains, rng, placements, ppm, pad, size)

    if not args.no_write:
        out_dir = Path(args.out_dir) if args.out_dir else OUT_MODEL_DIR
        out_dir.mkdir(parents=True, exist_ok=True)
        tri_written = write_bin(out_dir / "infection_roots.bin", room, V, T, sector_of)
        stats["trianglesWritten"] = tri_written
        Image.fromarray(atlas, "RGBA").save(out_dir / "infection_mask.png", optimize=True)
        write_header(cfg, room, placements, size, ppm, pad, stats, Path(args.header) if args.header else OUT_HEADER)
        (out_dir / "infection_stats.json").write_text(json.dumps(stats, indent=2), encoding="utf-8")
        digest = hashlib.sha256()
        for f in ("infection_roots.bin", "infection_mask.png"):
            digest.update((out_dir / f).read_bytes())
        print("sha256", digest.hexdigest()[:16])
    print(json.dumps(stats, indent=2))

    if args.preview:
        prev = Path(args.preview)
        prev.mkdir(parents=True, exist_ok=True)
        Image.fromarray(atlas[..., :3], "RGB").save(prev / "atlas_rgb.png")
        # top-down plot of nodes (ceiling projection)
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        fig, axs = plt.subplots(1, 2, figsize=(16, 6))
        for ax, filt, title in ((axs[0], lambda n: True, "all (top-down)"), (axs[1], lambda n: n.patch.group == "ceiling", "ceiling")):
            for n in nodes:
                if n.parent is None or not filt(n) or n.link:
                    continue
                col = {"ceiling": "c", "wall": "m", "floor": "g", "rack_top": "r", "rack_front": "orange", "rack_side": "b"}[n.patch.group]
                ax.plot([n.parent.pos[0], n.pos[0]], [n.parent.pos[1], n.pos[1]], color=col, lw=0.4 + 90 * n.radius)
            ax.set_aspect("equal"); ax.set_title(title)
        fig.savefig(prev / "topdown.png", dpi=110)


if __name__ == "__main__":
    sys.exit(main())
