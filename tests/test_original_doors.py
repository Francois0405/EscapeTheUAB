"""Regression tests for the original door visual variants, no graphics context."""
import json
import struct
import unittest
from pathlib import Path
from tools.generate_original_doors import PALETTES, load_glb, values


ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets"


def view_bytes(doc, binary, i):
    view = doc["bufferViews"][i]
    start = view.get("byteOffset", 0)
    return binary[start:start + view["byteLength"]]


class OriginalDoorsTests(unittest.TestCase):
    def setUp(self):
        self.base, self.raw = load_glb(ASSETS / "animations/Puerta_Lab.glb")

    def test_rig_animation_geometry_and_bounds_unchanged(self):
        for style in PALETTES:
            with self.subTest(style=style):
                doc, binary = load_glb(ASSETS / f"animations/Puerta_{style}_original.glb")
                for field in ("scene", "scenes", "nodes", "animations", "meshes"):
                    self.assertEqual(self.base[field], doc[field], field)
                # The only changed accessor is the door leaf UV channel.
                uv = doc["meshes"][2]["primitives"][0]["attributes"]["TEXCOORD_0"]
                for i, a in enumerate(self.base["accessors"]):
                    if i == uv:
                        continue
                    a_new = doc["accessors"][i]
                    self.assertEqual({k:v for k,v in a.items() if k != "bufferView"},
                                     {k:v for k,v in a_new.items() if k != "bufferView"})
                    self.assertEqual(view_bytes(self.base, self.raw, a["bufferView"]),
                                     view_bytes(doc, binary, a_new["bufferView"]))
                self.assertEqual(len(doc["images"]), 3)
                for image in doc["images"]:
                    self.assertEqual(image["mimeType"], "image/png")
                    self.assertTrue(view_bytes(doc,binary,image["bufferView"]).startswith(b"\x89PNG\r\n\x1a\n"))
                self.assertLess(len(binary), 200000)

    def test_leaf_uv_upright_and_not_mirrored_on_each_side(self):
        for style in PALETTES:
            doc, binary = load_glb(ASSETS / f"animations/Puerta_{style}_original.glb")
            attrs = doc["meshes"][2]["primitives"][0]["attributes"]
            uv = values(doc,binary,attrs["TEXCOORD_0"],2)
            xyz = values(doc,binary,attrs["POSITION"],3)
            normals = values(doc,binary,attrs["NORMAL"],3)
            for direction in (-1,1):
                facing = [(p,t) for p,t,n in zip(xyz,uv,normals) if direction*n[2]>.5]
                self.assertEqual(len(facing),4)
                low,high = min(p[1] for p,t in facing),max(p[1] for p,t in facing)
                self.assertTrue(all(t[1]>.99 for p,t in facing if p[1]==low))
                self.assertTrue(all(t[1]<.01 for p,t in facing if p[1]==high))
                left=min(facing,key=lambda pt:direction*pt[0][0])
                right=max(facing,key=lambda pt:direction*pt[0][0])
                self.assertLess(left[1][0],.01)
                self.assertGreater(right[1][0],.99)

    def test_all_five_doors_are_referenced_and_their_colliders_exist(self):
        scene = json.loads((ASSETS / "scenes/aula_informatica_calibrada.json").read_text())
        expected = {"puerta_acceso_laboratorio":"laboratorio", "Puerta_Lab":"laboratorio",
                    "Puerta_Lab_1":"servicio", "Puerta_Lab_2":"pasillo", "Puerta_Lab_3":"pasillo"}
        doors = {d["id"]:d for d in scene["animated"]}
        for door_id, style in expected.items():
            door = doors[door_id]
            self.assertEqual(door["model"],f"../animations/Puerta_{style}_original.glb")
            self.assertEqual([c["node"] for c in door["colliders"]],["DoorFrame"]*3+["Door"])
            self.assertEqual(door["colliders"][-1]["type"],"kinematic")
            self.assertTrue((ASSETS/"scenes"/door["model"]).is_file())


if __name__ == "__main__":
    unittest.main()
