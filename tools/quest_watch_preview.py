#!/usr/bin/env python3
"""Offline views of the Quest wrist watch (NOT headset captures).

Renders the exact mesh and screen of src/vr/VrWatchModel.h, dumped by the desktop test:

    VrWatchTests --dump watch.txt
    python tools/quest_watch_preview.py watch.txt docs/quest/evidence/watch

Needs numpy and Pillow. Lighting matches QuestWatchRenderer; the forearm is a plain reference cylinder.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

WRIST_Y, WRIST_Z = 0.029, 0.020
KEY = np.array([-0.3, 0.7, 0.6]) / np.linalg.norm([-0.3, 0.7, 0.6])


def load(path):
    vertices, quads = [], []
    for line in Path(path).read_text().splitlines():
        kind, *values = line.split()
        (vertices if kind == "v" else quads).append([float(v) for v in values])
    v = np.array(vertices)
    triangles = []   # (positions 3x3, rgb)
    for i in range(0, len(v), 3):
        normal, color = v[i, 3:6], v[i, 6:10]
        light = 0.55 + 0.45 * max(float(normal @ KEY), 0.0)
        triangles.append((v[i:i + 3, :3], color[:3] * (light + (1.0 - light) * color[3])))
    screen = []
    for x0, y0, x1, y1, z, r, g, b in quads:
        corners = np.array([[x0, y0, z], [x1, y0, z], [x1, y1, z], [x0, y1, z]])
        for pick in ((0, 1, 2), (0, 2, 3)):
            screen.append((corners[list(pick)], np.array([r, g, b])))
    return len(v), triangles, screen


def forearm(sides=28):
    triangles = []
    for i in range(sides):
        a = [2 * np.pi * (i + k) / sides for k in (0, 1)]
        ring = [np.array([0, (WRIST_Y - .0004) * np.cos(t), (WRIST_Z - .0004) * np.sin(t)]) for t in a]
        normal = ring[0] + ring[1]
        normal /= np.linalg.norm(normal)
        color = np.array([0.78, 0.57, 0.47]) * (0.45 + 0.4 * max(float(normal @ KEY), 0.0))
        p = [ring[0] + [-.07, 0, 0], ring[1] + [-.07, 0, 0], ring[1] + [.045, 0, 0], ring[0] + [.045, 0, 0]]
        triangles += [(np.array([p[0], p[1], p[2]]), color), (np.array([p[0], p[2], p[3]]), color)]
    return triangles


def render(layers, yaw, pitch, size=900, span=0.085):
    """Orthographic view. Screen quads are a second layer drawn over equal depth, like the canvas."""
    cy, sy, cp, sp = np.cos(yaw), np.sin(yaw), np.cos(pitch), np.sin(pitch)
    turn = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    tilt = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    rotation = tilt @ turn
    image = np.full((size, size, 3), 0.055)
    depth = np.full((size, size), -np.inf)
    scale = size / span
    for triangles in layers:
        for positions, color in triangles:
            p = positions @ rotation.T
            x = size / 2 + p[:, 0] * scale
            y = size / 2 - p[:, 1] * scale
            x0, x1 = max(int(x.min()), 0), min(int(x.max()) + 1, size - 1)
            y0, y1 = max(int(y.min()), 0), min(int(y.max()) + 1, size - 1)
            area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
            if x1 < x0 or y1 < y0 or abs(area) < 1e-9:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
            w1 = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area
            w2 = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area
            w0 = 1 - w1 - w2
            z = w0 * p[0, 2] + w1 * p[1, 2] + w2 * p[2, 2]
            window = depth[y0:y1 + 1, x0:x1 + 1]
            visible = (w0 >= 0) & (w1 >= 0) & (w2 >= 0) & (z >= window - 1e-7)
            window[visible] = z[visible]
            image[y0:y1 + 1, x0:x1 + 1][visible] = np.clip(color, 0, 1)
    out = Image.fromarray((image * 255).astype(np.uint8))
    return out.resize((size // 2, size // 2), Image.LANCZOS)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    count, mesh, screen = load(sys.argv[1])
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    arm = forearm()
    views = {"front": (0, 0), "quarter": (0.6, -0.7), "side_buttons": (-1.45, -0.25),
             "strap_side": (0.0, -1.45), "underside": (2.7, 0.35)}
    sheet = Image.new("RGB", (450 * 3, 450 * 2), (14, 14, 14))
    for index, (name, (yaw, pitch)) in enumerate(views.items()):
        image = render([arm + mesh, screen], yaw, pitch)
        ImageDraw.Draw(image).text((10, 8), name + " (offline render)", fill=(190, 190, 190))
        image.save(out / f"watch_{name}.png")
        sheet.paste(image, ((index % 3) * 450, (index // 3) * 450))
    sheet.save(out / "watch_views.png")
    positions = np.concatenate([p for p, _ in mesh])
    size = (positions.max(0) - positions.min(0)) * 1000
    print(f"vertices={count} triangles={count // 3} size_mm={size[0]:.1f} x {size[1]:.1f} x {size[2]:.1f} "
          f"vertex_bytes={count * 40}")


if __name__ == "__main__":
    main()
