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

    def test_scene_material_normal_maps_are_packaged(self):
        names = ["ceiling normal.jpg", "wall normal.png", "animated normal.png"]
        for name in names:
            (self.model.parent / name).write_bytes(b"normal")
        data = {
            "architecture": [{"model": "../models/model.obj", "material": {
                "texture": "../models/diffuse map.png", "normalTexture": "../models/" + names[0]}}],
            "objects": [{"model": "../models/model.obj", "material": {
                "normalTexture": "../models/" + names[1]}}],
            "animated": [{"material": {"normalTexture": "../models/" + names[2]}}],
        }
        self.scene.write_text(json.dumps(data), encoding="utf-8")
        output = self.temp / "generated"
        package(self.root, self.scene, output)
        bundled = output / "quest" / "assets" / "models"
        for name in names:
            self.assertEqual((bundled / name).read_bytes(), b"normal")
        index = json.loads((output / "quest" / "asset-index.json").read_text(encoding="utf-8"))
        self.assertTrue({"models/" + name for name in names}.issubset({e["path"] for e in index["assets"]}))

    def test_missing_scene_material_normal_is_rejected(self):
        self.scene.write_text(json.dumps({"architecture": [{"model": "../models/model.obj",
            "material": {"normalTexture": "../models/missing.png"}}]}), encoding="utf-8")
        with self.assertRaises(FileNotFoundError):
            package(self.root, self.scene, self.temp / "bad")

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
        names += ["audio/sfx/door_open.wav", "audio/sfx/door_close.wav", "audio/sfx/wind.wav", "audio/sfx/hourly_chime.wav", "audio/sanity/heartbeat.wav"]
        for name in names:
            asset = self.root / name
            asset.parent.mkdir(parents=True, exist_ok=True)
            asset.write_bytes(b"wav")
        output = self.temp / "generated"
        package(self.root, self.scene, output)
        for name in names:
            self.assertEqual((output / "quest" / "assets" / name).read_bytes(), b"wav")

    def test_hiro_source_wavs_are_not_packed_twice(self):
        source = self.root / "audio/hirity/AudiosNuevosHirity/audioHirity-04.wav"
        runtime = self.root / "audio/hirity/dialogue/intro/phone.ogg"
        source.parent.mkdir(parents=True)
        runtime.parent.mkdir(parents=True)
        source.write_bytes(b"original wav")
        runtime.write_bytes(b"OggSruntime")
        _, assets = collect_assets(self.root, self.scene)
        self.assertNotIn(source.resolve(), assets)
        self.assertIn(runtime.resolve(), assets)

    def test_quest_blood_arrow_decals_are_packaged(self):
        navigation = self.root / "textures" / "navigation"
        navigation.mkdir(parents=True)
        names = [f"blood_arrow_{index:02d}.png" for index in range(1, 5)]
        for name in names:
            (navigation / name).write_bytes(name.encode("ascii"))

        output = self.temp / "generated-arrows"
        package(self.root, self.scene, output)

        bundled = output / "quest" / "assets" / "textures" / "navigation"
        for name in names:
            self.assertEqual((bundled / name).read_bytes(), name.encode("ascii"))
        index = json.loads((output / "quest" / "asset-index.json").read_text(encoding="utf-8"))
        self.assertTrue({"textures/navigation/" + name for name in names}.issubset(
            {entry["path"] for entry in index["assets"]}))

    def test_custom_audio_mix_and_heartbeat_are_packaged(self):
        names = ["custom/steps/a.ogg", "custom/steps/b.ogg", "custom/steps/c.ogg",
                 "custom/wind.wav", "custom/open.wav", "custom/close.wav",
                 "music/laboratory.ogg", "sanity/heartbeat.wav"]
        for name in names:
            asset = self.root / "audio" / name
            asset.parent.mkdir(parents=True, exist_ok=True)
            asset.write_bytes(name.encode())
        mix = self.root / "audio" / "editor_mix.json"
        mix.write_text(json.dumps({"footsteps": names[:3], "wind": names[3],
                                   "door_open": names[4], "door_close": names[5], "music": names[6]}))
        output = self.temp / "generated"
        package(self.root, self.scene, output)
        bundled = output / "quest" / "assets" / "audio"
        self.assertEqual((bundled / "editor_mix.json").read_bytes(), mix.read_bytes())
        for name in names:
            self.assertEqual((bundled / name).read_bytes(), name.encode())

    def test_every_mixer_channel_is_packaged_from_any_folder(self):
        keys = ("music", "music_start", "music_middle", "music_end", "chemical_bottle_pickup",
                "glassware_pickup")
        names = {key: f"custom/{key} with spaces.ogg" for key in keys}
        for name in names.values():
            asset = self.root / "audio" / name
            asset.parent.mkdir(parents=True, exist_ok=True)
            asset.write_bytes(name.encode())
        (self.root / "audio" / "editor_mix.json").write_text(json.dumps(names))
        output = self.temp / "channels"
        package(self.root, self.scene, output)
        for name in names.values():
            self.assertEqual((output / "quest" / "assets" / "audio" / name).read_bytes(), name.encode())

    def test_invalid_audio_reference_is_rejected(self):
        audio = self.root / "audio"
        audio.mkdir()
        (audio / "editor_mix.json").write_text(json.dumps({"music": "../models/model.obj"}))
        with self.assertRaises(ValueError):
            collect_assets(self.root, self.scene)

    def test_missing_selected_audio_is_rejected(self):
        audio = self.root / "audio"
        audio.mkdir()
        (audio / "editor_mix.json").write_text(json.dumps({"wind": "custom/missing.wav"}))
        with self.assertRaises(FileNotFoundError):
            collect_assets(self.root, self.scene)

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
