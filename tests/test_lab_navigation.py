"""Audit the shared scene: solid walls, exact door alignment and walkable routes.

The route test is conservative in XY (rectangular expansion by a 25 cm player
radius + 5 cm clearance); doors are assumed open and their fixed jambs remain.
It is not a substitute for an in-headset Bullet/room-scale test.
"""
import json
import math
from collections import deque
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from validate_lab_layout import SCENE, FLOOR, collider_bounds, mesh_bounds, transform

WEST_SECTIONS = (
    "tabique_oficina_laboratorio_s1_copy_1",
    "tabique_oficina_laboratorio_s1",
    "tabique_oficina_laboratorio_s3",
)
EAST_WALL = "tabique_pasillo_laboratorio_s1_copy"
CROSS_WALLS = ("pared_sur_s3_copy", "pared_sur_s3_copy_copy")
REMOVED_HINT_IDS = ('pista_ruta_aula_salida', 'pista_ruta_aula_puerta', 'pista_ruta_pasillo_sur', 'pista_ruta_pasillo_laboratorio', 'pista_ruta_entrada_laboratorio', 'pista_ruta_laboratorio_giro', 'pista_ruta_laboratorio_puzle', 'pista_ruta_pasillo_norte', 'pista_ruta_pasillo_laberinto', 'pista_ruta_entrada_laberinto', 'pista_ruta_laberinto_inicio', 'pista_ruta_laberinto_giro', 'pista_ruta_laberinto_cruce')


def solid_sections(obj):
    """Same horizontal solid spans as GenerateWallSections at standing height."""
    if "wall" not in obj:
        yield collider_bounds(obj)
        return
    length = obj["scale"][0]
    start = -length
    for opening in sorted(obj["wall"]["apertures"], key=lambda a: a["centerU"]):
        end = opening["centerU"] - opening["width"] / 2
        section = dict(obj, position=transform(obj, ((start + end) / (2 * length), 0, 0)),
                       scale=[(end - start) / 2, *obj["scale"][1:]])
        yield collider_bounds(section)
        # A window or low opening still blocks a standing player's capsule.
        if opening["base"] > .10 or opening["height"] < 1.8:
            section = dict(obj, position=transform(obj, (opening["centerU"] / length, 0, 0)),
                           scale=[opening["width"] / 2, *obj["scale"][1:]])
            yield collider_bounds(section)
        start = opening["centerU"] + opening["width"] / 2
    section = dict(obj, position=transform(obj, ((start + length) / (2 * length), 0, 0)),
                   scale=[(length - start) / 2, *obj["scale"][1:]])
    yield collider_bounds(section)


class LabNavigationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scene = json.loads(SCENE.read_text())
        cls.objects = {o["id"]: o for g in ("architecture", "objects") for o in cls.scene[g]}
        cls.doors = {o["id"]: o for o in cls.scene["animated"]}

    def test_wall_boxes_and_junctions(self):
        for name, obj in self.objects.items():
            if not (name.startswith(("pared_", "tabique_", "laberinto_sala3_pared_"))):
                continue
            with self.subTest(wall=name):
                self.assertEqual(obj["physics"]["type"], "static")
                # All these meshes are unit boxes before scaling and rotating.
                mesh, box = mesh_bounds(obj), collider_bounds(obj)
                for i in range(2):
                    for j in range(3):
                        self.assertAlmostEqual(mesh[i][j], box[i][j], delta=.002)
        east = self.objects[EAST_WALL]
        for name in CROSS_WALLS:
            lo, hi = collider_bounds(self.objects[name])
            self.assertLess(lo[0], -12.0)   # overlap the west exterior wall
            self.assertGreater(hi[0], collider_bounds(east)[0][0])
        south = self.doors["Puerta_Lab_3"]["position"][1]
        north = self.doors["puerta_acceso_laboratorio"]["position"][1]
        for name, expected in zip(WEST_SECTIONS, ((-7, south-.5), (south+.5, north-.5), (north+.5, 7))):
            lo, hi = collider_bounds(self.objects[name])
            self.assertAlmostEqual(lo[1], expected[0], delta=.002)
            self.assertAlmostEqual(hi[1], expected[1], delta=.002)
        for name, y in (("tabique_oficina_laboratorio_dintel_2", north),
                        ("tabique_oficina_laboratorio_dintel_2_copy", south)):
            obj = self.objects[name]
            self.assertAlmostEqual(obj["position"][1], y, delta=.002)

    def test_east_openings_and_cladding(self):
        wall = self.objects[EAST_WALL]
        face = collider_bounds(wall)[0][0]
        for a in wall["wall"]["apertures"]:
            with self.subTest(door=a["doorId"]):
                door = self.doors[a["doorId"]]
                self.assertAlmostEqual(wall["position"][0], door["position"][0], delta=.002)
                self.assertAlmostEqual(wall["position"][1] + a["centerU"], door["position"][1], delta=.002)
        for n, o in self.objects.items():
            if n.startswith("revestimiento_pasillo_"):
                # The editor now gives the cladding matching static collision;
                # the doorway still has to stay free below its lintel.
                self.assertEqual(o.get("physics", {}).get("type"), "static")
                lo, hi = mesh_bounds(o)
                solid_lo, solid_hi = collider_bounds(o)
                # The visual mesh is a plane; its 4 cm thick collider straddles it.
                self.assertAlmostEqual(lo[0], (solid_lo[0] + solid_hi[0]) / 2, delta=.002)
                for axis in (1, 2):
                    self.assertAlmostEqual(lo[axis], solid_lo[axis], delta=.002)
                    self.assertAlmostEqual(hi[axis], solid_hi[axis], delta=.002)
                self.assertAlmostEqual(lo[0], face-.002, delta=.0003)
                # The exact visual cladding never fills the opening under a lintel.
                for a in wall["wall"]["apertures"]:
                    if lo[2] < FLOOR + a["height"] - .002:
                        overlap_y = min(hi[1], a["centerU"]+a["width"]/2) - max(lo[1], a["centerU"]-a["width"]/2)
                        self.assertLess(overlap_y, .002)

    def test_player_routes(self):
        boxes = []
        for o in self.objects.values():
            if o.get("physics", {}).get("type") == "static":
                for lo, hi in solid_sections(o):
                    if lo[2] < FLOOR + 1.8 and hi[2] > FLOOR + .10:
                        boxes.append((lo, hi))
        # Fixed door jambs occupy 10 cm each along their local width. The
        # server-room door is rotated differently from the corridor doors.
        for door in self.doors.values():
            angle = door["rotation"][2] % 360
            self.assertIn(angle, (0, 90))
            x, y, z = door["position"]
            for j in (-.45, .45):
                if angle == 90:
                    boxes.append(((x-.06, y+j-.05, z), (x+.06, y+j+.05, z+2.10)))
                else:
                    boxes.append(((x+j-.05, y-.06, z), (x+j+.05, y+.06, z+2.10)))
        radius = .30
        blocked = set()
        for lo, hi in boxes:
            for i in range(math.ceil((lo[0]-radius)*10), math.floor((hi[0]+radius)*10)+1):
                for j in range(math.ceil((lo[1]-radius)*10), math.floor((hi[1]+radius)*10)+1):
                    blocked.add((i, j))
        def cell(p):
            return tuple(round(v*10) for v in p[:2])
        def free(c):
            return -117 <= c[0] <= 117 and -207 <= c[1] <= 207 and c not in blocked
        def reachable(start):
            initial = cell(start)
            self.assertTrue(free(initial), start)
            seen, queue = {initial}, deque([initial])
            while queue:
                x, y = queue.popleft()
                for n in ((x+1,y), (x-1,y), (x,y+1), (x,y-1)):
                    if n not in seen and free(n):
                        seen.add(n)
                        queue.append(n)
            return seen
        from_spawn = reachable(self.scene["playerSpawn"]["feetPosition"])
        targets = [(5.1,-2.35), (-7.65,3.9), (-7.65,-3.88), (7.0,10.5), (5.2,14.2)]
        for t in targets:
            self.assertIn(cell(t), from_spawn, f"Blocked target {t}")
    def test_removed_floor_hints(self):
        self.assertTrue(set(REMOVED_HINT_IDS).isdisjoint(self.objects))




if __name__ == "__main__":
    unittest.main()
