#!/usr/bin/env python3
"""Genera assets/models/puzzle3/microondas.obj/.mtl: el dispositivo de codigo del puzle 3.

Geometria propia (cajas), sin recursos de terceros. Ejes Z-up, origen en la base, frente hacia +Y.
Uso: python tools/gen_puzzle3_device.py
"""
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "models", "puzzle3")
MATS = {
    "mw_body": (0.60, 0.62, 0.64),
    "mw_glass": (0.04, 0.06, 0.08),
    "mw_panel": (0.10, 0.11, 0.13),
    "mw_display": (0.10, 0.85, 0.95),
    "mw_key": (0.80, 0.82, 0.84),
    "mw_handle": (0.30, 0.31, 0.33),
}
boxes = []  # (material, x0,x1, y0,y1, z0,z1)
boxes.append(("mw_body", -0.25, 0.25, -0.19, 0.19, 0.0, 0.30))
boxes.append(("mw_glass", -0.21, 0.07, 0.19, 0.205, 0.04, 0.26))
boxes.append(("mw_handle", 0.075, 0.09, 0.19, 0.215, 0.06, 0.24))
boxes.append(("mw_panel", 0.10, 0.23, 0.19, 0.20, 0.04, 0.26))
boxes.append(("mw_display", 0.12, 0.21, 0.20, 0.205, 0.215, 0.245))
for r in range(4):
    for c in range(3):
        x = 0.125 + c * 0.034
        z = 0.185 - r * 0.036
        boxes.append(("mw_key", x, x + 0.026, 0.20, 0.206, z, z + 0.024))
boxes = [b for b in boxes if b[1] < b[2] and b[3] < b[4] and b[5] < b[6]]

faces = [  # normal, 4 corner picks (xi, yi, zi) indices into (x0,x1)(y0,y1)(z0,z1)
    ((1, 0, 0), [(1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1)]),
    ((-1, 0, 0), [(0, 1, 0), (0, 0, 0), (0, 0, 1), (0, 1, 1)]),
    ((0, 1, 0), [(1, 1, 0), (0, 1, 0), (0, 1, 1), (1, 1, 1)]),
    ((0, -1, 0), [(0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1)]),
    ((0, 0, 1), [(0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1)]),
    ((0, 0, -1), [(0, 1, 0), (1, 1, 0), (1, 0, 0), (0, 0, 0)]),
]
os.makedirs(OUT, exist_ok=True)
with open(os.path.join(OUT, "microondas.mtl"), "w", newline="\n") as f:
    f.write("# Material del dispositivo del puzle 3 (generado por tools/gen_puzzle3_device.py)\n")
    for name, (r, g, b) in MATS.items():
        f.write(f"newmtl {name}\nKa {r*0.4:.3f} {g*0.4:.3f} {b*0.4:.3f}\nKd {r:.3f} {g:.3f} {b:.3f}\nKs 0.050 0.050 0.050\nNs 16\n\n")
with open(os.path.join(OUT, "microondas.obj"), "w", newline="\n") as f:
    f.write("# Dispositivo de codigo del puzle 3: caja con ventana y teclado (generado, geometria propia)\n")
    f.write("mtllib microondas.mtl\no microondas\n")
    vi = ni = 0
    last = None
    for mat, x0, x1, y0, y1, z0, z1 in boxes:
        if mat != last:
            f.write(f"usemtl {mat}\n"); last = mat
        xs, ys, zs = (x0, x1), (y0, y1), (z0, z1)
        for n, corners in faces:
            f.write(f"vn {n[0]} {n[1]} {n[2]}\n"); ni += 1
            for xi, yi, zi in corners:
                f.write(f"v {xs[xi]:.4f} {ys[yi]:.4f} {zs[zi]:.4f}\n")
            base = vi + 1
            f.write(f"f {base}//{ni} {base+1}//{ni} {base+2}//{ni}\nf {base}//{ni} {base+2}//{ni} {base+3}//{ni}\n")
            vi += 4
print("ok", len(boxes), "boxes")
