#!/usr/bin/env python3
"""Recolour Hirity's skin from the original green to the muted server blue.

Only pixels that are a blend of the green skin with black/white are touched, so eyes, mouth and every
other authored colour stay as they are. Running it twice changes nothing (no green pixel is left).
The geometry, UVs and the 13 variants are not modified. Re-run after tools/setup_hirity_faces.py.

Usage: python tools/recolor_hirity.py [--check]
"""
import argparse
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
FACES = ROOT / "assets/models/hirity"

# Flat skin colour of the imported textures.
GREEN = (128.0, 229.0, 145.0)
# Reference: the server rack LED "led_sky" (Kd 0.205 0.485 0.807, hue ~212), kept at that hue but
# desaturated so that it never looks emissive and the black features keep their contrast.
BLUE = (112.0, 158.0, 204.0)


def recolour(rgb: np.ndarray) -> tuple[np.ndarray, int]:
    p = rgb.astype(np.float32)
    r, g, b = p[..., 0], p[..., 1], p[..., 2]
    # pixel = a * GREEN + w * white (the rest is black)
    a = (g - r) / (GREEN[1] - GREEN[0])
    w = (r - a * GREEN[0]) / 255.0
    residual = np.abs(a * GREEN[2] + w * 255.0 - b)
    skin = (a > 0.08) & (a < 1.08) & (w > -0.08) & (a + w < 1.10) & (residual < 14.0)
    out = p.copy()
    for channel in range(3):
        out[..., channel] = np.where(skin, a * BLUE[channel] + w * 255.0, p[..., channel])
    return np.clip(np.rint(out), 0, 255).astype(np.uint8), int(skin.sum())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="fail if any green skin pixel remains")
    args = parser.parse_args()
    textures = sorted(FACES.glob("image_*.png"))
    if not textures:
        print("No Hirity textures found in " + str(FACES), file=sys.stderr)
        return 2
    total = 0
    for path in textures:
        with Image.open(path) as image:
            rgba = image.convert("RGBA")
        data = np.array(rgba)
        rgb, changed = recolour(data[..., :3])
        total += changed
        if changed and not args.check:
            opaque = bool((data[..., 3] == 255).all())
            data[..., :3] = rgb
            result = Image.fromarray(data, "RGBA")
            (result.convert("RGB") if opaque else result).save(path, optimize=True)
        print(f"{path.name}: {changed} skin pixels {'still green' if args.check else 'recoloured'}")
    if args.check and total:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
