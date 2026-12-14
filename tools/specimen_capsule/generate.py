"""Writes assets/models/capsula_especimen.{obj,mtl}: the broken containment capsule around the lab specimen.

Own procedural geometry, no external assets. Model space: origin on the floor at the capsule axis, Z up,
metres. The glass cylinder is not in the mesh: it is drawn additively by src/rendering/SpecimenGlass.h with
the same radius and heights.
"""
import math
import random
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "assets" / "models"
SIDES = 24
GLASS_RADIUS, GLASS_BOTTOM, GLASS_TOP = 0.74, 0.17, 2.12

MATERIALS = {  # name: (diffuse, specular, emission, shininess)
    "capsula_metal": ((0.34, 0.37, 0.39), (0.30, 0.30, 0.30), (0.0, 0.0, 0.0), 40),
    "capsula_oscuro": ((0.13, 0.14, 0.16), (0.12, 0.12, 0.12), (0.0, 0.0, 0.0), 24),
    "capsula_luz": ((0.20, 0.55, 0.32), (0.0, 0.0, 0.0), (0.11, 0.62, 0.32), 8),
    "capsula_alarma": ((0.45, 0.05, 0.04), (0.0, 0.0, 0.0), (0.75, 0.05, 0.03), 8),
    "capsula_liquido": ((0.05, 0.20, 0.11), (0.45, 0.55, 0.45), (0.015, 0.09, 0.045), 90),
    "capsula_cristal": ((0.22, 0.36, 0.33), (0.85, 0.95, 0.90), (0.01, 0.035, 0.028), 96),
}


class Mesh:
    def __init__(self):
        self.v, self.n, self.faces = [], [], {name: [] for name in MATERIALS}

    def face(self, material, points, towards):
        """Flat polygon; wound so that its normal agrees with `towards`."""
        a, b, c = points[:3]
        u = [b[i] - a[i] for i in range(3)]
        w = [c[i] - a[i] for i in range(3)]
        normal = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]
        if sum(normal[i] * towards[i] for i in range(3)) < 0:
            points, normal = points[::-1], [-x for x in normal]
        length = math.sqrt(sum(x * x for x in normal))
        if length < 1e-9:
            return
        self.n.append([x / length for x in normal])
        first = len(self.v) + 1
        self.v.extend(points)
        self.faces[material].append([(first + k, len(self.n)) for k in range(len(points))])

    def ring(self, material, inner, outer, z0, z1, sides=SIDES):
        """Closed annular prism (inner = 0 gives a solid disc)."""
        for k in range(sides):
            a, b = 2 * math.pi * k / sides, 2 * math.pi * (k + 1) / sides
            m = (a + b) / 2
            radial = (math.cos(m), math.sin(m), 0.0)
            def p(r, angle, z):
                return (r * math.cos(angle), r * math.sin(angle), z)
            self.face(material, [p(outer, a, z0), p(outer, b, z0), p(outer, b, z1), p(outer, a, z1)], radial)
            if inner > 0:
                self.face(material, [p(inner, a, z0), p(inner, b, z0), p(inner, b, z1), p(inner, a, z1)],
                          (-radial[0], -radial[1], 0.0))
                self.face(material, [p(inner, a, z1), p(outer, a, z1), p(outer, b, z1), p(inner, b, z1)], (0, 0, 1))
                self.face(material, [p(inner, a, z0), p(outer, a, z0), p(outer, b, z0), p(inner, b, z0)], (0, 0, -1))
            else:
                self.face(material, [(0, 0, z1), p(outer, a, z1), p(outer, b, z1)], (0, 0, 1))
                self.face(material, [(0, 0, z0), p(outer, a, z0), p(outer, b, z0)], (0, 0, -1))

    def tube(self, material, path, radius, sides=6):
        """Hose or strut through the points of `path`."""
        rings = []
        for i, point in enumerate(path):
            ahead = path[min(i + 1, len(path) - 1)]
            behind = path[max(i - 1, 0)]
            t = [ahead[k] - behind[k] for k in range(3)]
            length = math.sqrt(sum(x * x for x in t))
            t = [x / length for x in t]
            ref = (0, 0, 1) if abs(t[2]) < 0.9 else (1, 0, 0)
            u = [t[1] * ref[2] - t[2] * ref[1], t[2] * ref[0] - t[0] * ref[2], t[0] * ref[1] - t[1] * ref[0]]
            length = math.sqrt(sum(x * x for x in u))
            u = [x / length for x in u]
            w = [t[1] * u[2] - t[2] * u[1], t[2] * u[0] - t[0] * u[2], t[0] * u[1] - t[1] * u[0]]
            rings.append([tuple(point[k] + radius * (math.cos(2 * math.pi * s / sides) * u[k] +
                                                    math.sin(2 * math.pi * s / sides) * w[k]) for k in range(3))
                          for s in range(sides)])
        for i in range(len(path) - 1):
            for s in range(sides):
                quad = [rings[i][s], rings[i][(s + 1) % sides], rings[i + 1][(s + 1) % sides], rings[i + 1][s]]
                middle = [sum(q[k] for q in quad) / 4 - (path[i][k] + path[i + 1][k]) / 2 for k in range(3)]
                self.face(material, quad, middle)

    def box(self, material, lo, hi):
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        for points, towards in (
                ([(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)], (-1, 0, 0)),
                ([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0)),
                ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
                ([(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], (0, 1, 0)),
                ([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], (0, 0, -1)),
                ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1))):
            self.face(material, points, towards)


def build():
    mesh = Mesh()
    rng = random.Random(7)
    # Plinth around the specimen: the floor stays where the specimen's feet are.
    mesh.ring("capsula_oscuro", 0.0, 0.70, 0.0, 0.012)
    mesh.ring("capsula_metal", 0.70, 0.86, 0.0, 0.11)
    mesh.ring("capsula_oscuro", 0.70, 0.80, 0.11, 0.17)
    mesh.ring("capsula_luz", 0.695, 0.735, 0.17, 0.185)
    # Cap with the upper lamp ring, pipes to the ceiling.
    mesh.ring("capsula_luz", 0.62, 0.72, GLASS_TOP - 0.015, GLASS_TOP)
    mesh.ring("capsula_oscuro", 0.60, 0.80, GLASS_TOP, GLASS_TOP + 0.08)
    mesh.ring("capsula_metal", 0.0, 0.66, GLASS_TOP + 0.08, GLASS_TOP + 0.20)
    mesh.ring("capsula_oscuro", 0.0, 0.30, GLASS_TOP + 0.20, GLASS_TOP + 0.30)
    mesh.tube("capsula_metal", [(0.0, 0.0, 2.40), (0.0, 0.0, 2.90)], 0.085, 8)
    mesh.tube("capsula_oscuro", [(-0.36, 0.20, 2.30), (-0.50, 0.28, 2.52), (-0.52, 0.30, 2.90)], 0.04)
    mesh.tube("capsula_oscuro", [(0.30, 0.34, 2.30), (0.42, 0.48, 2.55), (0.42, 0.50, 2.90)], 0.028)
    for degrees in (45, 135, 225, 315):
        a = math.radians(degrees)
        x, y = 0.765 * math.cos(a), 0.765 * math.sin(a)
        mesh.tube("capsula_metal", [(x, y, 0.11), (x, y, GLASS_TOP + 0.04)], 0.028)
    # Alarm panel facing south and a torn feed hose on the floor.
    mesh.box("capsula_oscuro", (-0.17, -0.90, 0.02), (0.17, -0.83, 0.20))
    mesh.box("capsula_alarma", (-0.12, -0.906, 0.12), (-0.04, -0.90, 0.16))
    mesh.box("capsula_luz", (0.01, -0.906, 0.12), (0.12, -0.90, 0.14))
    mesh.tube("capsula_oscuro", [(-0.80, 0.14, 0.07), (-1.02, 0.02, 0.035), (-1.12, -0.24, 0.035),
                                 (-1.00, -0.46, 0.035)], 0.035)
    # Leaked culture medium and the glass that fell through the broken pane (towards south-east).
    centre = (0.64, -0.78)
    rim = []
    for k in range(14):
        a = 2 * math.pi * k / 14
        r = 0.34 * (0.62 + 0.55 * rng.random())
        rim.append((centre[0] + r * math.cos(a), centre[1] + r * 0.72 * math.sin(a), 0.006))
    for k in range(14):
        mesh.face("capsula_liquido", [(centre[0], centre[1], 0.006), rim[k], rim[(k + 1) % 14]], (0, 0, 1))
    for _ in range(16):
        x, y = centre[0] + rng.uniform(-0.42, 0.42), centre[1] + rng.uniform(-0.30, 0.30)
        if math.hypot(x, y) < 0.90:
            x, y = x * 0.90 / math.hypot(x, y), y * 0.90 / math.hypot(x, y)
        a, size = rng.uniform(0, 2 * math.pi), rng.uniform(0.04, 0.11)
        points = [(x + size * math.cos(a + t) * s, y + size * math.sin(a + t) * s, z)
                  for t, s, z in ((0.0, 1.0, 0.012), (2.4, 0.55, 0.008), (3.9, 0.7, 0.012 + rng.random() * 0.03))]
        mesh.face("capsula_cristal", points, (0, 0, 1))
    return mesh


def main():
    mesh = build()
    header = "# Generated by tools/specimen_capsule/generate.py\n"
    mtl = [header]
    for name, (kd, ks, ke, ns) in MATERIALS.items():
        mtl.append(f"newmtl {name}\nKa {kd[0]} {kd[1]} {kd[2]}\nKd {kd[0]} {kd[1]} {kd[2]}\n"
                   f"Ks {ks[0]} {ks[1]} {ks[2]}\nKe {ke[0]} {ke[1]} {ke[2]}\nNs {ns}\nd 1.0\nillum 2\n")
    obj = [header, "mtllib capsula_especimen.mtl\n", "o capsula_especimen\n"]
    obj += [f"v {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}\n" for p in mesh.v]
    obj += ["vt 0 0\n"]
    obj += [f"vn {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}\n" for p in mesh.n]
    triangles = 0
    for name, faces in mesh.faces.items():
        obj.append(f"usemtl {name}\n")
        for face in faces:
            obj.append("f " + " ".join(f"{v}/1/{n}" for v, n in face) + "\n")
            triangles += len(face) - 2
    (OUT / "capsula_especimen.obj").write_text("".join(obj), encoding="utf-8", newline="\n")
    (OUT / "capsula_especimen.mtl").write_text("".join(mtl), encoding="utf-8", newline="\n")
    print(f"{len(mesh.v)} vertices, {triangles} triangles")


if __name__ == "__main__":
    main()
