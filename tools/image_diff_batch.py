#!/usr/bin/env python3
"""Compare matching captures of two lighting_bench runs: <dirA>/<run>/<phase>.png vs <dirB>/<run>/... .
Reports per run: mean abs diff (0-255), max, and the % of pixels differing by more than --threshold."""
import argparse, sys
from pathlib import Path
from PIL import Image, ImageChops
ap = argparse.ArgumentParser()
ap.add_argument("a"); ap.add_argument("b"); ap.add_argument("--threshold", type=int, default=8)
ap.add_argument("--phase", default="original"); ap.add_argument("--save", help="folder for amplified diffs")
ap.add_argument("--map", nargs=2, metavar=("FROM", "TO"), help="replace FROM by TO in the run name to find B's run")
a = ap.parse_args()
A, B = Path(a.a), Path(a.b)
rows = []
for ra in sorted(A.glob(f"{a.phase}_*_r0")):
    name = ra.name.replace(*a.map) if a.map else ra.name
    rb = B / name
    fa, fb = ra / f"{a.phase}.png", rb / f"{a.phase}.png"
    if not (fa.exists() and fb.exists()): continue
    x, y = Image.open(fa).convert("RGBA"), Image.open(fb).convert("RGBA")
    d = ImageChops.difference(x, y).convert("L")
    h = d.histogram(); n = sum(h)
    mx = max(i for i, c in enumerate(h) if c) if n else 0
    mean = sum(i * c for i, c in enumerate(h)) / n
    over = sum(h[a.threshold + 1:]) / n * 100
    rows.append((ra.name, mean, mx, over))
    if a.save:
        Path(a.save).mkdir(parents=True, exist_ok=True)
        d.point(lambda v: min(255, v * 8)).save(Path(a.save) / f"{ra.name}.png")
for r in rows: print(f"{r[0]:48s} mean {r[1]:.3f} max {r[2]:3d} >{a.threshold}: {r[3]:.3f}%")
