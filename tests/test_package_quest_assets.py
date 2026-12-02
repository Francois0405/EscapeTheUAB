import json
import shutil
import unittest
from pathlib import Path

from tools.package_quest_assets import collect_assets, package


class QuestAssetPackagingTests(unittest.TestCase):
    def setUp(self):
        self.temp = Path(__file__).resolve().parents[1] / "build" / "quest-assets-tests" / "fixture"
        if self.temp.exists():
            shutil.rmtree(self.temp)
        self.temp.mkdir(parents=True)
        self.root = self.temp / "assets"
        self.scene = self.root / "scenes" / "test.json"
        self.model = self.root / "models" / "model.obj"
        self.material = self.root / "models" / "model.mtl"
        self.texture = self.root / "models" / "diffuse map.png"
        self.scene.parent.mkdir(parents=True)
        self.model.parent.mkdir(parents=True)
        self.scene.write_text(json.dumps({"objects": [{"model": "../models/model.obj"}]}), encoding="utf-8")
        self.model.write_text("mtllib model.mtl\n", encoding="utf-8")
        self.material.write_text('newmtl wall\nmap_Kd -o 1 0 0 "diffuse map.png"\n', encoding="utf-8")
        self.texture.write_bytes(b"texture")

    def test_mtl_map_reference_is_included_in_bundle(self):
        _, assets = collect_assets(self.root, self.scene)

        self.assertIn(self.texture.resolve(), assets)
        self.assertEqual({self.scene.resolve(), self.model.resolve(), self.material.resolve(), self.texture.resolve()}, set(assets))

    def test_hidden_placeholder_files_are_not_indexed(self):
        dialogue = self.root / "audio" / "hirity" / "dialogue" / "intro"
        dialogue.mkdir(parents=True)
        (dialogue / ".gitkeep").write_bytes(b"")
        voice = self.root / "audio" / "hirity" / "ambient" / "cough.ogg"
        voice.parent.mkdir(parents=True)
        voice.write_bytes(b"ogg")

        _, assets = collect_assets(self.root, self.scene)

        self.assertNotIn((dialogue / ".gitkeep").resolve(), assets)
        self.assertIn(voice.resolve(), assets)

    def test_local_hirity_faces_are_opt_in_and_marked_local_only(self):
        faces = self.temp / "faces"
        faces.mkdir()
        for index in range(13):
            (faces / f"face_{index:02d}.obj").write_text(f"mtllib face_{index:02d}.mtl\n", encoding="utf-8")
            (faces / f"face_{index:02d}.mtl").write_text(f"newmtl m\nmap_Kd image_{index:02d}.png\n", encoding="utf-8")
            (faces / f"image_{index:02d}.png").write_bytes(b"png")

        plain = package(self.root, self.scene, self.temp / "plain")
        local = package(self.root, self.scene, self.temp / "local", faces)

        plain_index = json.loads((self.temp / "plain" / "quest" / "asset-index.json").read_text(encoding="utf-8"))
        local_index = json.loads((self.temp / "local" / "quest" / "asset-index.json").read_text(encoding="utf-8"))
        self.assertNotIn("localOnlyHirityFaces", plain_index)
        self.assertFalse(any("hirity-local" in entry["path"] for entry in plain_index["assets"]))
        self.assertTrue(local_index["localOnlyHirityFaces"])
        self.assertTrue((self.temp / "local" / "quest" / "assets" / "models" / "hirity-local" / "face_10.obj").is_file())
        self.assertEqual(plain["count"] + 39, local["count"])
        self.assertNotEqual(plain["bundleSha256"], local["bundleSha256"])

    def test_incomplete_local_face_set_is_rejected(self):
        faces = self.temp / "faces"
        faces.mkdir()
        (faces / "face_00.obj").write_text("", encoding="utf-8")
        with self.assertRaises(ValueError):
            package(self.root, self.scene, self.temp / "bad", faces)

    def test_packaging_removes_stale_generated_assets(self):
        output = self.temp / "generated"
        stale = output / "quest" / "assets" / "old" / "obsolete.png"
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b"stale")

        package(self.root, self.scene, output)

        self.assertFalse(stale.exists())
        self.assertTrue((output / "quest" / "assets" / "models" / "diffuse map.png").is_file())

    def test_repack_tracks_scene_shader_and_removed_runtime_asset(self):
        shader = self.root / "shaders" / "phong_shdrML.frag"
        shader.parent.mkdir()
        shader.write_text("first", encoding="utf-8")
        voice = self.root / "audio" / "hirity" / "old.ogg"
        voice.parent.mkdir(parents=True)
        voice.write_bytes(b"old")
        output = self.temp / "generated"
        before = package(self.root, self.scene, output)
        self.scene.write_text(json.dumps({"objects": [{"model": "../models/model.obj", "id": "new"}]}), encoding="utf-8")
        shader.write_text("second", encoding="utf-8")
        voice.unlink()
        after = package(self.root, self.scene, output)
        bundled = output / "quest" / "assets"
        self.assertNotEqual(before["bundleSha256"], after["bundleSha256"])
        self.assertEqual(self.scene.read_bytes(), (bundled / "scenes" / "test.json").read_bytes())
        self.assertEqual(shader.read_bytes(), (bundled / "shaders" / shader.name).read_bytes())
        self.assertFalse((bundled / "audio" / "hirity" / "old.ogg").exists())


if __name__ == "__main__":
    unittest.main()
