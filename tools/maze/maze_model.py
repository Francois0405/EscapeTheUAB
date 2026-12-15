"""V7.5 maze model: loads the authored maze walls from the scene, rasterises the nav footprint and measures corridor width.

The maze walls are unit-box `pared.obj` objects (scale = half length, 0.15, 1.45), rotation Z 0 or 90, in both the
`architecture` and `objects` lists of assets/scenes/aula_informatica_calibrada.json.
"""
import json, copy
import numpy as np
from scipy import ndimage

SCENE = "assets/scenes/aula_informatica_calibrada.json"
BOUNDS = (-11.4, 8.3, 7.0, 20.6)
RES = 0.05
INTERIOR = (-10.55, 7.65, 7.25, 19.85)   # free interior used for the narrow-area metric
SAFE_NOOK = (-8.81, 19.09)
ENTRY = (7.30, 10.50)                    # inside the maze, right behind Puerta_Lab_1 (7.82, 10.5)


def load_scene(path=SCENE):
    return json.load(open(path, encoding="utf-8"))


def maze_walls(scene):
    """[{id, list, idx, ax, c, h, t}] for every maze wall (boxes with a 'laberinto' id and the unit-box wall model)."""
    out = []
    for lst in ("architecture", "objects"):
        for i, o in enumerate(scene[lst]):
            if "laberinto" not in o["id"]:
                continue
            if lst == "objects" and "pared.obj" not in o.get("model", ""):
                continue
            rz = o["rotation"][2] % 180
            ax = "y" if abs(rz - 90) < 1 else "x"
            out.append(dict(id=o["id"], list=lst, idx=i, ax=ax, c=[o["position"][0], o["position"][1]],
                            h=o["scale"][0], t=o["scale"][1]))
    return out


def rect_of(w):
    return (w["c"][0], w["c"][1], w["h"] if w["ax"] == "x" else w["t"], w["t"] if w["ax"] == "x" else w["h"])


def fixed_rects(nav, maze_ids):
    """Non-maze static obstacles in the footprint (tables, safe, boundary walls, etc.) from the NAV_RECTS dump."""
    out = []
    x0, x1, y0, y1 = BOUNDS
    for r in nav["rects"]:
        if r["id"] in maze_ids:
            continue
        cx, cy = r["c"]
        if not (x0 - 2 < cx < x1 + 2 and y0 - 2 < cy < y1 + 2):
            continue
        if r["z"][0] > nav["floorZ"] + 1.6 or r["z"][1] < nav["floorZ"] + 0.25:
            continue
        out.append(r)
    return out


def grid_xy():
    x0, x1, y0, y1 = BOUNDS
    w, h = int(round((x1 - x0) / RES)), int(round((y1 - y0) / RES))
    xs = x0 + (np.arange(w) + 0.5) * RES
    ys = y0 + (np.arange(h) + 0.5) * RES
    return np.meshgrid(xs, ys)


_X, _Y = grid_xy()


def raster_box(cx, cy, hx, hy, ax=(1.0, 0.0)):
    dx, dy = _X - cx, _Y - cy
    lx, ly = dx * ax[0] + dy * ax[1], -dx * ax[1] + dy * ax[0]
    return (np.abs(lx) <= hx) & (np.abs(ly) <= hy)


def occupancy(walls, fixed, active=None):
    occ = np.zeros(_X.shape, bool)
    for r in fixed:
        occ |= raster_box(r["c"][0], r["c"][1], r["h"][0], r["h"][1], r["a"])
    for i, w in enumerate(walls):
        if w.get("deleted") or w["h"] <= 0.02:
            continue
        cx, cy, hx, hy = rect_of(w)
        occ |= raster_box(cx, cy, hx, hy)
    return occ


def dist(occ):
    return ndimage.distance_transform_edt(~occ) * RES


def interior_mask():
    x0, x1, y0, y1 = INTERIOR
    return (_X >= x0) & (_X <= x1) & (_Y >= y0) & (_Y <= y1)


def narrow_mask(dt, width, inside=None):
    walk = dt >= 0.25
    fits = dt >= width / 2 - 0.03
    near = ndimage.distance_transform_edt(~fits) * RES <= width / 2 + 0.05
    m = walk & ~near
    return m & inside if inside is not None else m


def cell_of(p):
    x0, _, y0, _ = BOUNDS
    return int((p[0] - x0) / RES), int((p[1] - y0) / RES)


def geodesic(dt, thresh, a, b):
    """BFS (8-connected, metres) length between two points over cells with dt >= thresh, or None."""
    free = dt >= thresh
    ax_, ay_ = cell_of(a); bx, by = cell_of(b)
    if not (free[ay_, ax_] and free[by, bx]):
        # snap to nearest free cell
        def snap(cx, cy):
            for r in range(1, 25):
                ys, xs = np.nonzero(free[max(0, cy - r):cy + r + 1, max(0, cx - r):cx + r + 1])
                if len(xs):
                    return max(0, cx - r) + xs[0], max(0, cy - r) + ys[0]
            return None
        sa, sb = snap(ax_, ay_), snap(bx, by)
        if sa is None or sb is None:
            return None
        ax_, ay_ = sa; bx, by = sb
    lab, n = ndimage.label(free, structure=np.ones((3, 3)))
    if lab[ay_, ax_] != lab[by, bx]:
        return None
    # Dijkstra on the component (fast enough at this size)
    import heapq
    H, W = free.shape
    dmap = np.full(free.shape, np.inf); dmap[ay_, ax_] = 0
    pq = [(0.0, ax_, ay_)]
    nb = [(1, 0, 1.0), (-1, 0, 1.0), (0, 1, 1.0), (0, -1, 1.0), (1, 1, 1.414), (1, -1, 1.414), (-1, 1, 1.414), (-1, -1, 1.414)]
    while pq:
        d, x, y = heapq.heappop(pq)
        if d > dmap[y, x]:
            continue
        if x == bx and y == by:
            return d * RES
        for dx, dy, c in nb:
            nx, ny = x + dx, y + dy
            if 0 <= nx < W and 0 <= ny < H and free[ny, nx] and d + c < dmap[ny, nx]:
                dmap[ny, nx] = d + c
                heapq.heappush(pq, (d + c, nx, ny))
    return None
