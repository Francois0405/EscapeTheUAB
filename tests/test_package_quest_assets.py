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

    def test_environment_audio_is_included_in_bundle(self):
        names = [f"audio/paso_{i}.wav" for i in range(1, 4)]
        names += ["audio/sfx/door_open.wav", "audio/sfx/door_close.wav", "audio/sfx/wind.wav"]
        for name in names:
            asset = self.root / name
            asset.parent.mkdir(parents=True, exist_ok=True)
            asset.write_bytes(b"wav")
        output = self.temp / "generated"
        package(self.root, self.scene, output)
        for name in names:
            self.assertEqual((output / "quest" / "assets" / name).read_bytes(), b"wav")

    def test_hirity_faces_and_materials_are_packaged_from_assets(self):
        faces = self.root / "models" / "hirity"
        faces.mkdir()
        self.scene.write_text(json.dumps({"objects": [{"id": "hiriti", "model": "../models/model.obj"}]}), encoding="utf-8")
        for index in range(13):
            (faces / f"face_{index:02d}.obj").write_text(f"mtllib face_{index:02d}.mtl\n", encoding="utf-8")
            (faces / f"face_{index:02d}.mtl").write_text(f"newmtl m\nmap_Kd image_{index:02d}.png\n", encoding="utf-8")
            (faces / f"image_{index:02d}.png").write_bytes(b"png")

        package(self.root, self.scene, self.temp / "output")
        output = self.temp / "output" / "quest" / "assets" / "models" / "hirity"
        self.assertEqual((output / "face_10.obj").read_bytes(), (faces / "face_10.obj").read_bytes())
        self.assertEqual(len(list(output.glob("*.obj"))), 13)
        self.assertEqual(len(list(output.glob("*.png"))), 13)

    def test_incomplete_hirity_face_set_is_rejected(self):
        self.scene.write_text(json.dumps({"objects": [{"id": "hiriti", "model": "../models/model.obj"}]}), encoding="utf-8")
        with self.assertRaises(FileNotFoundError):
            package(self.root, self.scene, self.temp / "bad")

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
