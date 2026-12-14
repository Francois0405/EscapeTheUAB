"""Build the damaged UAB logo used on the classroom wall.

Input: uab_logo.obj (the clean extruded letters, beside this script).
Output: assets/models/uab_logo_danado.{obj,mtl} and assets/textures/logo/uab_logo_desgastado.png.
The result is deterministic. Model space matches the other wall pictures: front face towards -Y,
Z up, origin at the centre of the back face. The wall is WALL_GAP metres behind that face.
Needs numpy, Pillow and shapely (2.1 or newer).
"""
import math
import random
from pathlib import Path

import numpy as np
import shapely
from PIL import Image, ImageDraw, ImageFilter
from shapely import affinity
from shapely.geometry import LineString, Point, Polygon
from shapely.geometry.polygon import orient
from shapely.ops import unary_union

HERE = Path(__file__).resolve().parent
ASSETS = HERE.parents[1] / "assets"
WIDTH, DEPTH, WALL_GAP = 2.2, 0.07, 0.025
TEX_W, TEX_H = 1024, 512
# Atlas: the front paint uses v in [0.25, 1]; the strip below holds four flat swatches.
FRONT_V0 = 0.25
SWATCH = {"side": 0, "core": 1, "crack": 2, "plaster": 3}
rng = random.Random(1968)  # year the UAB was founded


def load_letters():
    vertices, faces = [], []
    for line in (HERE / "uab_logo.obj").read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "v":
            vertices.append(tuple(map(float, parts[1:4])))
        elif parts[0] == "f":
            faces.append([int(p.split("/")[0]) - 1 for p in parts[1:]])
    front_z = max(v[2] for v in vertices)
    scale = WIDTH / (max(v[0] for v in vertices) - min(v[0] for v in vertices))
    triangles = [Polygon([(vertices[i][0] * scale, vertices[i][1] * scale) for i in face])
                 for face in faces if all(abs(vertices[i][2] - front_z) < 1e-6 for i in face)]
    merged = unary_union([t.buffer(1e-5, join_style="mitre") for t in triangles]).buffer(-1e-5, join_style="mitre")
    return sorted(getattr(merged, "geoms", [merged]), key=lambda p: p.centroid.x)


def jagged(center, radius, points=9):
    cx, cy = center
    return Polygon([(cx + math.cos(a) * radius * rng.uniform(0.45, 1.25),
                     cy + math.sin(a) * radius * rng.uniform(0.45, 1.25))
                    for a in (2 * math.pi * i / points for i in range(points))]).buffer(0)


def parts(geometry, minimum=0.0008):
    return [g for g in getattr(geometry, "geoms", [geometry]) if g.geom_type == "Polygon" and g.area > minimum]


def damage(letters):
    """Returns pieces as (polygon, depth offset, original polygon)."""
    u = [p for p in letters if p.centroid.x < -0.36]
    b = [p for p in letters if p.centroid.x > 0.36]
    a = [p for p in letters if p not in u and p not in b]
    original = unary_union(letters)

    def chip(polygons, count, smallest, largest):
        out = unary_union(polygons)
        for _ in range(count):
            ring = rng.choice(parts(out)).exterior
            at = ring.interpolate(rng.random(), normalized=True)
            out = out.difference(jagged((at.x, at.y), rng.uniform(smallest, largest)))
        return out

    pieces = []
    shape_u = chip(u, 7, 0.018, 0.040)
    pieces += [(p, 0.0, original) for p in parts(shape_u)]

    # A crack right through one leg of the A.
    min_x, min_y, max_x, max_y = unary_union(a).bounds
    y = min_y + (max_y - min_y) * 0.34
    crack = LineString([(min_x - 0.02, y - 0.05), (min_x + 0.07, y - 0.005), (min_x + 0.12, y - 0.03),
                        (min_x + 0.19, y + 0.035), (min_x + 0.30, y + 0.04)]).buffer(0.0065, cap_style="flat")
    shape_a = chip(a, 6, 0.016, 0.034).difference(crack)
    pieces += [(p, 0.0, original) for p in parts(shape_a)]

    # The upper corner of the B has broken off, and the whole letter has slipped a little.
    min_x, min_y, max_x, max_y = unary_union(b).bounds
    corner = Polygon([(max_x - 0.22, max_y + 0.05), (max_x - 0.175, max_y - 0.055), (max_x - 0.13, max_y - 0.075),
                      (max_x - 0.095, max_y - 0.14), (max_x + 0.05, max_y - 0.165), (max_x + 0.05, max_y + 0.05)])
    whole = unary_union(b)
    body = chip([whole.difference(corner.buffer(0.004))], 4, 0.016, 0.030)
    pivot = (min_x, max_y)
    slip = lambda g: affinity.translate(affinity.rotate(g, -3.0, origin=pivot), 0.012, -0.018)
    moved_original = unary_union([original, slip(whole)])
    pieces += [(slip(p), -0.010, moved_original) for p in parts(body)]
    for chunk in parts(whole.intersection(corner)):
        fallen = affinity.translate(affinity.rotate(chunk, -13.0, origin="centroid"), 0.040, -0.022)
        pieces.append((fallen, -0.022, affinity.translate(
            affinity.rotate(chunk, -13.0, origin="centroid"), 0.040, -0.022)))
    return pieces


class Mesh:
    """OBJ with shared v/vt/vn lines. Materials: lit front paint, unlit sides, unlit wall damage."""

    def __init__(self):
        self.tables = {"v": {}, "vt": {}, "vn": {}}
        self.faces = {"uab_luz": [], "uab_canto": [], "uab_pared": []}

    def index(self, kind, values):
        line = kind + "".join(" %.4f" % value for value in values)
        return self.tables[kind].setdefault(line, len(self.tables[kind]) + 1)

    def triangle(self, material, points, uvs, normal):
        n = self.index("vn", normal)
        self.faces[material].append("f " + " ".join(
            "%d/%d/%d" % (self.index("v", p), self.index("vt", uv), n) for p, uv in zip(points, uvs)))


def front_uv(x, z, height):
    return (min(max(x / WIDTH + 0.5, 0.0), 1.0),
            FRONT_V0 + (1 - FRONT_V0) * min(max(z / height + 0.5, 0.0), 1.0))


def swatch_uv(name):
    u0 = SWATCH[name] * 0.25
    return [(u0 + 0.04, 0.04), (u0 + 0.21, 0.05), (u0 + 0.12, 0.21)]


def flat(mesh, material, polygon, y, uv_of):
    """Triangulate a polygon in the XZ plane, visible from -Y."""
    for tri in shapely.constrained_delaunay_triangles(polygon).geoms:
        ring = list(orient(tri, 1.0).exterior.coords)[:3]
        mesh.triangle(material, [(x, y, z) for x, z in ring], uv_of(ring), (0, -1, 0))


def extrude(mesh, polygon, offset, original, height):
    polygon = orient(polygon.simplify(0.0045), 1.0)
    front, back = -DEPTH + offset, offset if offset > -0.001 else offset * 0.5
    # No back face: it always faces the wall.
    flat(mesh, "uab_luz", polygon, front, lambda ring: [front_uv(x, z, height) for x, z in ring])
    edge = original.boundary
    for ring in [polygon.exterior, *polygon.interiors]:
        points = list(ring.coords)
        for (ax, az), (bx, bz) in zip(points, points[1:]):
            length = math.hypot(bx - ax, bz - az)
            if length < 1e-6:
                continue
            # A side that is not on the clean outline is a break: it shows the pale core.
            broken = edge.distance(Point((ax + bx) / 2, (az + bz) / 2)) > 0.003
            uv = swatch_uv("core" if broken else "side")
            normal = ((bz - az) / length, 0, -(bx - ax) / length)
            quad = [(ax, back, az), (bx, back, bz), (bx, front, bz), (ax, front, az)]
            mesh.triangle("uab_canto", [quad[0], quad[1], quad[2]], uv, normal)
            mesh.triangle("uab_canto", [quad[0], quad[2], quad[3]], uv, normal)


def wall_damage(mesh):
    """Fissures and two patches of bare plaster on the wall around the logo."""
    patches = [jagged((1.00, 0.33), 0.15, 13), jagged((-0.80, -0.36), 0.11, 11), jagged((0.34, -0.40), 0.05, 9)]
    for patch in patches:
        flat(mesh, "uab_pared", patch, WALL_GAP - 0.0015, lambda ring: swatch_uv("plaster"))
    seeds = [((0.98, 0.36), 62, 0.46), ((1.03, 0.30), -12, 0.40), ((0.92, 0.30), 128, 0.34),
             ((-0.84, -0.39), 214, 0.44), ((-0.76, -0.38), 292, 0.28), ((0.34, -0.40), 262, 0.20)]
    ribbons = []
    for start, heading, length in seeds:
        def walk(origin, angle, total, width):
            points = [origin]
            steps = 4
            for _ in range(steps):
                angle += rng.uniform(-34, 34)
                x, z = points[-1]
                points.append((x + math.cos(math.radians(angle)) * total / steps,
                               z + math.sin(math.radians(angle)) * total / steps))
            for i in range(steps):
                ribbons.append(LineString(points[i:i + 2]).buffer(width * (1 - i / steps) + 0.0012,
                                                                  cap_style="round", quad_segs=1))
            return points
        trunk = walk(start, heading, length, 0.0070)
        walk(trunk[2], heading + rng.choice((-55, 55)), length * 0.45, 0.0035)
    for crack in parts(unary_union(ribbons), 1e-6):
        flat(mesh, "uab_pared", crack.simplify(0.003), WALL_GAP - 0.002, lambda ring: swatch_uv("crack"))


def noise(width, height, cells, seed):
    values = np.random.default_rng(seed).random((cells[1], cells[0]))
    image = Image.fromarray((values * 255).astype(np.uint8)).resize((width, height), Image.BICUBIC)
    return np.asarray(image, dtype=np.float32) / 255.0


def texture(path):
    height = int(TEX_H * (1 - FRONT_V0))
    size = (height, TEX_W)
    green = np.array([14, 112, 62], np.float32)  # corporate #008539, faded
    paint = np.zeros(size + (3,), np.float32) + green
    paint *= (0.80 + 0.35 * noise(TEX_W, height, (14, 6), 1))[..., None]
    paint *= (0.90 + 0.20 * noise(TEX_W, height, (90, 40), 2))[..., None]
    fade = np.clip((noise(TEX_W, height, (8, 4), 3) - 0.55) * 3.0, 0, 1)[..., None]
    paint = paint * (1 - 0.45 * fade) + np.array([118, 140, 116], np.float32) * 0.45 * fade
    grime = np.clip(np.linspace(-0.45, 1.0, height)[:, None] + (noise(TEX_W, height, (24, 12), 4) - 0.5), 0, 1)[..., None]
    paint = paint * (1 - 0.55 * grime) + np.array([46, 40, 26], np.float32) * 0.55 * grime
    image = Image.fromarray(np.clip(paint, 0, 255).astype(np.uint8))

    draw = ImageDraw.Draw(image, "RGBA")
    for _ in range(46):  # dirty drips
        x, y, length = rng.randrange(TEX_W), rng.randrange(height // 2), rng.randrange(30, 190)
        draw.line([(x, y), (x + rng.randrange(-3, 4), y + length)], fill=(34, 30, 20, rng.randrange(35, 95)),
                  width=rng.randrange(2, 7))
    for _ in range(70):  # scratches
        x, y = rng.randrange(TEX_W), rng.randrange(height)
        dx, dy = rng.randrange(-46, 47), rng.randrange(-20, 21)
        draw.line([(x, y), (x + dx, y + dy)], fill=(188, 196, 176, rng.randrange(60, 150)), width=1)
    for _ in range(95):  # flaked paint showing the primer
        x, y, r = rng.randrange(TEX_W), rng.randrange(height), rng.choice((2, 3, 3, 4, 5, 7, 11))
        blob = [(x + math.cos(a) * r * rng.uniform(0.4, 1.4), y + math.sin(a) * r * rng.uniform(0.4, 1.4))
                for a in (2 * math.pi * i / 8 for i in range(8))]
        draw.polygon([(px + 1, py + 2) for px, py in blob], fill=(20, 24, 14, 160))
        draw.polygon(blob, fill=(rng.randrange(150, 190), rng.randrange(146, 176), rng.randrange(120, 150), 235))

    atlas = Image.new("RGB", (TEX_W, TEX_H))
    atlas.paste(image.filter(ImageFilter.GaussianBlur(0.4)), (0, 0))
    strip = TEX_H - height
    colours = {"side": (20, 62, 36), "core": (164, 158, 138), "crack": (9, 8, 7), "plaster": (118, 112, 98)}
    for name, index in SWATCH.items():
        grain = (0.78 + 0.44 * noise(TEX_W // 4, strip, (40, 20), 10 + index))[..., None]
        block = np.clip(np.array(colours[name], np.float32) * grain, 0, 255).astype(np.uint8)
        atlas.paste(Image.fromarray(block), (index * TEX_W // 4, height))
    path.parent.mkdir(parents=True, exist_ok=True)
    atlas.save(path, optimize=True)


def main():
    letters = load_letters()
    bounds = unary_union(letters).bounds
    height = bounds[3] - bounds[1]
    mesh = Mesh()
    for polygon, offset, original in damage(letters):
        extrude(mesh, polygon, offset, original, height)
    wall_damage(mesh)
    model = ASSETS / "models" / "uab_logo_danado.obj"
    lines = ["# Generated by tools/uab_logo/generate.py", "mtllib uab_logo_danado.mtl", "o uab_logo_danado"]
    for table in mesh.tables.values():
        lines += list(table)
    for material, faces in mesh.faces.items():
        lines += ["usemtl " + material] + faces
    model.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    materials = ["# Generated by tools/uab_logo/generate.py"]
    for material in mesh.faces:
        # The front glows with its own paint (desktop multiplies emission by the texture).
        emission = "0.2500 1.0000 0.6000" if material == "uab_luz" else "0.0000 0.0000 0.0000"
        materials += ["newmtl " + material, "Ka 0.35 0.35 0.35", "Kd 1.0 1.0 1.0", "Ks 0.06 0.06 0.06",
                      "Ke " + emission, "Ns 12.0", "d 1.0", "illum 2",
                      "map_Kd ../textures/logo/uab_logo_desgastado.png"]
    model.with_suffix(".mtl").write_text("\n".join(materials) + "\n", encoding="utf-8", newline="\n")
    texture(ASSETS / "textures" / "logo" / "uab_logo_desgastado.png")
    print("triangles", {name: len(faces) for name, faces in mesh.faces.items()},
          "total", sum(map(len, mesh.faces.values())), {k: len(v) for k, v in mesh.tables.items()})


if __name__ == "__main__":
    main()
