#!/usr/bin/env python3
"""Pixel diff of two PNG captures (same pose, same size). Prints max/mean abs difference and differing-pixel count.
Exit code 1 when the max difference exceeds --tolerance (default 0 = bit-identical)."""
import argparse, sys
try:
    from PIL import Image, ImageChops
except ImportError:
    sys.exit("Pillow is required: python -m pip install pillow")

ap = argparse.ArgumentParser()
ap.add_argument("a"); ap.add_argument("b")
ap.add_argument("--tolerance", type=int, default=0)
ap.add_argument("--save", help="write an amplified difference image")
a = ap.parse_args()
x, y = Image.open(a.a).convert("RGBA"), Image.open(a.b).convert("RGBA")
if x.size != y.size: sys.exit(f"size mismatch {x.size} vs {y.size}")
d = ImageChops.difference(x, y)
px = list(d.get_flattened_data() if hasattr(d, "get_flattened_data") else d.getdata())
mx = max(max(p) for p in px)
n = sum(1 for p in px if max(p) > 0)
mean = sum(sum(p) for p in px) / (4.0 * len(px))
print(f"max={mx} mean={mean:.5f} differing_pixels={n}/{len(px)} ({100.0*n/len(px):.4f}%)")
if a.save: d.convert("RGB").point(lambda v: min(255, v * 16)).save(a.save)
sys.exit(1 if mx > a.tolerance else 0)
