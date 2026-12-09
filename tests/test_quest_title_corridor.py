"""Keep the Quest title camera's safety envelope inside the shipped corridor."""
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class TitleCorridorTests(unittest.TestCase):
    def test_title_envelope_matches_scene(self):
        scene = json.loads(
            (ROOT / "assets/scenes/aula_informatica_calibrada.json").read_text()
        )
        objects = {
            obj["id"]: obj for key in ("architecture", "objects") for obj in scene[key]
        }
        header = (ROOT / "src/vr/VrTitleCorridor.h").read_text()

        def vec(name):
            match = re.search(r"glm::vec3\s+" + name + r"\{([^}]+)\}", header)
            self.assertIsNotNone(match)
            return tuple(float(value.strip().rstrip("f")) for value in match[1].split(","))

        eye, lower, upper = vec("Eye"), vec("Min"), vec("Max")
        left = objects["tabique_pasillo_laboratorio_s1_copy"]
        right = objects["pared_este_s1"]
        floor, ceiling = objects["suelo"], objects["techo"]
        # Both lateral wall boxes are rotated 90 degrees about Z.
        for wall in (left, right):
            self.assertAlmostEqual(wall["rotation"][2], 90.0, delta=0.01)
        wall_left = left["position"][0] + left["scale"][1]
        wall_right = right["position"][0] - right["scale"][1]
        floor_top = floor["position"][2] + floor["scale"][2]
        ceiling_bottom = ceiling["position"][2] - ceiling["scale"][2]
        self.assertAlmostEqual(eye[2] - floor_top, 1.70, delta=0.05)
        for margin in (eye[0] - wall_left, wall_right - eye[0]):
            self.assertGreater(margin, 1.8)
        self.assertGreater(lower[0] - wall_left, 0.25)
        self.assertGreater(wall_right - upper[0], 0.25)
        self.assertGreater(lower[2] - floor_top, 0.25)
        self.assertGreater(ceiling_bottom - upper[2], 0.25)
        self.assertTrue(all(lo < p < hi for lo, p, hi in zip(lower, eye, upper)))
        self.assertAlmostEqual(vec("Heading")[0], 0.0)


if __name__ == "__main__":
    unittest.main()
