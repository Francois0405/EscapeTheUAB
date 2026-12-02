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

    def test_packaging_removes_stale_generated_assets(self):
        output = self.temp / "generated"
        stale = output / "quest" / "assets" / "old" / "obsolete.png"
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b"stale")

        package(self.root, self.scene, output)

        self.assertFalse(stale.exists())
        self.assertTrue((output / "quest" / "assets" / "models" / "diffuse map.png").is_file())


if __name__ == "__main__":
    unittest.main()
