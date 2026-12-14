"""HIRITY_CORRUPTION_V9 generator: determinism, surfaces, distribution, timeline monotonicity."""
import importlib.util
import json
import math
import os
import shutil
import sys
import tempfile
import unittest
import uuid
from contextlib import contextmanager
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/hirity_infection"
spec = importlib.util.spec_from_file_location("hirity_generate", TOOL / "generate.py")
gen = importlib.util.module_from_spec(spec)
sys.modules["hirity_generate"] = gen
spec.loader.exec_module(gen)


def make():
    return gen.build(gen.load_config(TOOL / "config.json"))


@contextmanager
def generator_output_directory():
    # CTest can point this at an explicitly accessible isolated temp root. Creating the
    # child directory with pathlib preserves the inherited Windows ACL for the generator
    # subprocess (TemporaryDirectory's restrictive ACL can deny that child in sandboxes).
    configured_root = os.environ.get("ESCAPETHEUAB_TEST_TMPDIR")
    if not configured_root:
        with tempfile.TemporaryDirectory() as directory:
            yield directory
        return

    root = Path(configured_root).resolve()
    root.mkdir(parents=True, exist_ok=True)
    directory = root / f"hirity-generator-{uuid.uuid4().hex}"
    directory.mkdir()
    try:
        yield str(directory)
    finally:
        shutil.rmtree(directory)


class InfectionGeneratorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.a = make()
        cls.b = make()

    def test_deterministic(self):
        def sig(r):
            return [(round(float(n.pos[0]), 5), round(float(n.pos[1]), 5), round(float(n.pos[2]), 5), round(n.t, 3)) for n in r.nodes]
        self.assertEqual(sig(self.a), sig(self.b))
        self.assertEqual(self.a.stats, self.b.stats)
        self.assertEqual(self.a.cfg["seed"], 2307)

    def test_committed_assets_match_the_config(self):
        stats = json.loads((ROOT / "assets/models/hirity_core/infection/infection_stats.json").read_text(encoding="utf-8"))
        for key in ("seed", "nodes", "principalRoots", "secondaryBranches", "triangles3d", "totalLengthMeters"):
            self.assertEqual(stats[key], self.a.stats[key], key)

    def test_roots_branches_and_budget(self):
        s = self.a.stats
        self.assertTrue(5 <= s["principalRoots"] <= 7, s["principalRoots"])
        self.assertTrue(20 <= s["secondaryBranches"] <= 35, s["secondaryBranches"])
        self.assertGreater(s["tertiaryBranches"], 20)
        self.assertLessEqual(s["triangles3d"], 10000)

    def test_distribution_is_near_the_targets(self):
        share = self.a.stats["lengthShare"]
        target = self.a.cfg["targetShare"]
        for k, v in target.items():
            self.assertLess(abs(share[k] - v), 0.10, (k, share[k], v))
        self.assertGreater(share["ceiling"], 0.25)   # the ceiling is a main visual element

    def test_every_group_has_branches(self):
        groups = self.a.stats["nodeCountByGroup"]
        for g in ("ceiling", "wall", "rack_front", "rack_top", "floor"):
            self.assertGreater(groups.get(g, 0), 20, g)

    def test_nodes_stay_on_valid_surfaces_and_out_of_exclusions(self):
        room = self.a.room
        self.assertEqual(self.a.stats["nodesInExclusion"], 0)
        door_x, hw = self.a.cfg["door"]["x"], self.a.cfg["door"]["halfWidth"]
        for n in self.a.nodes:
            p = n.pos
            self.assertTrue(room.x0 - 1e-6 <= p[0] <= room.x1 + 1e-6 and room.y0 - 1e-6 <= p[1] <= room.y1 + 1e-6, "inside the room")
            self.assertTrue(room.zf - 1e-6 <= p[2] <= room.zc + 1e-6, "between floor and ceiling")
            # doorway: nothing in or around the opening of the front wall
            if abs(p[1] - room.y1) < 0.15 and abs(p[0] - door_x) < hw + 0.1 and p[2] < room.zf + self.a.cfg["door"]["height"]:
                self.fail("node in the doorway")
            # ceiling fixture
            f = self.a.cfg["ceilingFixture"]
            if abs(p[2] - room.zc) < 0.02 and abs(p[0] - f["x"]) < f["halfX"] and abs(p[1] - f["y"]) < f["halfY"]:
                self.fail("node under the ceiling fixture")

    def test_the_door_does_not_attract_everything(self):
        room = self.a.room
        near = sum(1 for n in self.a.nodes if math.hypot(n.pos[0] - self.a.cfg["door"]["x"], n.pos[1] - room.y1) < 1.2)
        self.assertLess(near / len(self.a.nodes), 0.15)

    def test_roots_start_at_different_racks_and_cross_surfaces(self):
        racks = {self.a.cfg["roots"][r.root]["rack"] for r in self.a.roots}
        self.assertGreaterEqual(len(racks), 5)
        groups = set()
        for n in self.a.nodes:
            if n.root == 0:
                groups.add(n.patch.group)
        self.assertTrue({"rack_front", "rack_top", "wall", "ceiling"} <= groups, groups)

    def test_growth_is_monotone_along_every_branch(self):
        for n in self.a.nodes:
            if n.parent is not None:
                self.assertGreaterEqual(n.t + 1e-9, n.parent.t)
        self.assertLessEqual(max(n.t for n in self.a.nodes), self.a.cfg["growthEndSeconds"] + 1e-6)

    def test_the_progression_phases(self):
        r = self.a.stats["revealedLengthShare"]
        self.assertEqual(r["0"], 0.0)
        self.assertGreater(r["60"], 0.0)
        self.assertLess(r["60"], 0.2)          # only the first roots around the servers
        self.assertLess(r["60"], r["120"])
        self.assertLess(r["120"], 0.45)
        self.assertGreater(r["420"], 0.9)

    def test_ceiling_not_before_walls(self):
        gate = self.a.cfg["gating"]
        for n in self.a.nodes:
            if n.parent is None:
                continue
            self.assertGreaterEqual(n.t + 1e-9, gate[n.patch.group], n.patch.name)

    def test_rack_origins_match_the_scene(self):
        scene = json.loads((ROOT / self.a.cfg["scene"]).read_text(encoding="utf-8"))
        xs = {o["id"]: o["position"][0] for o in scene["objects"]}
        for i, rid in enumerate(self.a.cfg["racks"]["ids"]):
            self.assertAlmostEqual(xs[rid], self.a.room.rack_x[i], places=4)
        model = "../models/hirity_core/optimizado/rack.obj"
        in_scene = sorted(o["id"] for o in scene["objects"] if o.get("model") == model)
        self.assertEqual(sorted(self.a.cfg["racks"]["ids"]), in_scene)
        self.assertEqual(len(in_scene), 8)

    def test_writers_reproduce_the_committed_files(self):
        with generator_output_directory() as d:
            import subprocess
            subprocess.run([sys.executable, "-I", str(TOOL / "generate.py"), "--out-dir", d, "--header", str(Path(d) / "h.h")],
                           check=True, capture_output=True)
            self.assertEqual((Path(d) / "infection_roots.bin").read_bytes(),
                             (ROOT / "assets/models/hirity_core/infection/infection_roots.bin").read_bytes())
            with Image.open(Path(d) / "infection_mask.png") as generated_mask, Image.open(
                ROOT / "assets/models/hirity_core/infection/infection_mask.png"
            ) as committed_mask:
                self.assertEqual(generated_mask.format, committed_mask.format)
                self.assertEqual(generated_mask.mode, committed_mask.mode)
                self.assertEqual(generated_mask.size, committed_mask.size)
                self.assertEqual(generated_mask.tobytes(), committed_mask.tobytes())
            self.assertEqual((Path(d) / "h.h").read_text(encoding="utf-8").replace("\r\n", "\n"),
                             (ROOT / "src/rendering/InfectionLayout.h").read_text(encoding="utf-8").replace("\r\n", "\n"))


if __name__ == "__main__":
    unittest.main()
