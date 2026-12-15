#!/usr/bin/env python3
"""Maze evidence for V7.5: free-corridor widths from the NavigationTests rect dump (env NAV_RECTS).

usage: maze_report.py rects.json out_png [title] [signs.json]
signs.json (optional, env NAV_SIGNS dump): {"routes":{"ida":{"route":[[x,y]..],"signs":[{p,n,dir,...}]}, ...}}
"""
import json, sys
import numpy as np
from scipy import ndimage
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

BOUNDS = (-11.4, 8.3, 7.7, 20.5)  # x0 x1 y0 y1 (maze footprint plus a margin)
RES = 0.025
CLEAR = 0.0


def occupancy(rects):
    x0, x1, y0, y1 = BOUNDS
    w, h = int((x1 - x0) / RES), int((y1 - y0) / RES)
    xs = x0 + (np.arange(w) + 0.5) * RES
    ys = y0 + (np.arange(h) + 0.5) * RES
    X, Y = np.meshgrid(xs, ys)
    occ = np.zeros((h, w), bool)
    for r in rects:
        cx, cy = r["c"]; hx, hy = r["h"]; ax, ay = r["a"]
        dx, dy = X - cx, Y - cy
        lx, ly = dx * ax + dy * ay, -dx * ay + dy * ax
        occ |= (np.abs(lx) <= hx + CLEAR) & (np.abs(ly) <= hy + CLEAR)
    return occ, (x0, x1, y0, y1)


def classify(occ, width):
    """True where a free point belongs only to corridors narrower than `width` (no disk of that diameter fits nearby)."""
    dt = ndimage.distance_transform_edt(~occ) * RES
    walk = dt >= 0.25            # player capsule radius
    fits = dt >= width / 2
    near_fit = ndimage.distance_transform_edt(~fits) * RES <= width / 2 + 0.05
    return walk & ~near_fit, walk, dt


def region_rects(data):
    out = []
    x0, x1, y0, y1 = BOUNDS
    for r in data["rects"]:
        cx, cy = r["c"]
        if x0 - 3 < cx < x1 + 3 and y0 - 3 < cy < y1 + 3 and r["z"][0] < data["floorZ"] + 1.6 and r["z"][1] > data["floorZ"] + 0.25:
            out.append(r)
    return out


def main():
    data = json.load(open(sys.argv[1]))
    out = sys.argv[2]
    title = sys.argv[3] if len(sys.argv) > 3 else "laberinto"
    sig = json.load(open(sys.argv[4])) if len(sys.argv) > 4 else None
    only = sys.argv[5] if len(sys.argv) > 5 else None
    rects = region_rects(data)
    occ, (x0, x1, y0, y1) = occupancy(rects)
    n120, walk, dt = classify(occ, 1.20)
    n140, _, _ = classify(occ, 1.40)
    img = np.ones(occ.shape + (3,))
    img[occ] = (0.15, 0.15, 0.15)
    img[walk] = (0.93, 0.93, 0.93)
    img[n140 & ~n120] = (0.98, 0.78, 0.40)
    img[n120] = (0.90, 0.20, 0.20)
    fig, ax = plt.subplots(1, 1, figsize=(14, 9.5))
    ax.imshow(img, extent=(x0, x1, y0, y1), origin="lower")
    area = walk.sum()
    ww = (n120.sum() / area, (n140 & ~n120).sum() / area)
    ax.set_title(f"{title}: rojo = pasillo <1.20 m ({100*ww[0]:.1f}% del area), naranja = 1.20-1.40 m ({100*ww[1]:.1f}%)")
    if sig:
        for name, r in sig["routes"].items():
            if only and name != only:
                continue
            if "route" in r:
                rr = np.array(r["route"])
                ax.plot(rr[:, 0], rr[:, 1], "-", color="#2060ff", lw=1.6, label=f"ruta {name}")
            for s in r.get("signs", []):
                px, py = s["p"]; dx, dy = s["dir"]
                ax.annotate("", xy=(px + dx * 0.6, py + dy * 0.6), xytext=(px, py),
                            arrowprops=dict(arrowstyle="-|>", color="#b00000", lw=2.2))
                ax.plot([px], [py], "o", color="#b00000", ms=4)
                ax.text(px, py, f" {s.get('i','')}", fontsize=7, color="#600000")
        ax.legend(loc="lower right")
    ax.set_xlim(x0, x1); ax.set_ylim(y0, y1); ax.set_aspect("equal")
    fig.tight_layout(); fig.savefig(out, dpi=110)
    print(json.dumps({"narrow_lt_1_20": round(float(ww[0]), 4), "narrow_1_20_1_40": round(float(ww[1]), 4)}))


if __name__ == "__main__":
    main()
