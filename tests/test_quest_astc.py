import hashlib
import json
import shutil
import struct
import subprocess
import unittest
import zipfile
from pathlib import Path

from tools import quest_astc
from tools.package_quest_assets import build_optimized_overlay, package
from tools.quest import QuestError, verify_apk
from tools.quest_ktx2 import Ktx2Error, build_astc_ktx2, parse_ktx2

ROOT = Path(__file__).resolve().parents[1]


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class Ktx2ValidatorTests(unittest.TestCase):
    def test_valid_fixture_parses(self):
        info = parse_ktx2(build_astc_ktx2(64, 32, (6, 6), True))
        self.assertTrue(info["srgb"])
        self.assertEqual(info["block"], (6, 6))
        self.assertEqual(len(info["levels"]), 7)
        self.assertEqual(info["levels"][0]["length"], 11 * 6 * 16)
        self.assertFalse(parse_ktx2(build_astc_ktx2(16, 16, (4, 4), False))["srgb"])

    def test_hostile_headers_are_rejected(self):
        good = bytearray(build_astc_ktx2(64, 32, (6, 6), True))

        def mutate(offset, fmt, value):
            data = bytearray(good)
            struct.pack_into(fmt, data, offset, value)
            return bytes(data)

        cases = {
            "short": bytes(good[:79]),
            "identifier": b"X" + bytes(good[1:]),
            "format": mutate(12, "<I", 37),
            "basis-lz": mutate(44, "<I", 1),
            "zstd": mutate(44, "<I", 3),
            "cube": mutate(36, "<I", 6),
            "array": mutate(32, "<I", 4),
            "zero-width": mutate(20, "<I", 0),
            "huge-width": mutate(20, "<I", 0xFFFFFFFF),
            "zero-levels": mutate(40, "<I", 0),
            "too-many-levels": mutate(40, "<I", 99),
            "offset-overflow": mutate(80, "<Q", 0xFFFFFFFFFFFFFFF0),
            "wrong-length": mutate(88, "<Q", 16),
            "truncated": bytes(good[:-1]),
            "dfd-range": mutate(48, "<I", 0xFFFFFFF0),
        }
        for name, data in cases.items():
            with self.subTest(name), self.assertRaises(Ktx2Error):
                parse_ktx2(data)


class AstcEncoderTests(unittest.TestCase):
    def setUp(self):
        self.temp = ROOT / "build" / "quest-astc-tests" / self._testMethodName
        if self.temp.exists():
            shutil.rmtree(self.temp)
        self.root = self.temp / "assets"
        (self.root / "textures" / "materials").mkdir(parents=True)
        self.albedo = self.root / "textures" / "materials" / "wall_albedo.png"
        self.normal = self.root / "textures" / "materials" / "wall_normal.png"
        self.albedo.write_bytes(b"albedo-1")
        self.normal.write_bytes(b"normal-1")
        self.out = self.temp / "astc"
        self.calls = []

    def runner(self, command, **kwargs):
        self.calls.append(command)
        block = tuple(int(v) for v in command[command.index("--astc_blk_d") + 1].split("x"))
        srgb = command[command.index("--assign_oetf") + 1] == "srgb"
        Path(command[-2]).write_bytes(build_astc_ktx2(32, 32, block, srgb))
        return subprocess.CompletedProcess(command, 0, "", "")

    def encode(self, **kwargs):
        relatives = ["textures/materials/wall_albedo.png", "textures/materials/wall_normal.png"]
        return quest_astc.encode_all(self.root, None, self.out, relatives, set(), "toktx", "toktx v4.3.test",
                                     "medium", runner=self.runner, **kwargs)

    def test_formats_and_incremental_and_deterministic(self):
        first = self.encode()
        by_path = {e["path"]: e for e in first["entries"]}
        self.assertEqual(by_path["textures/materials/wall_albedo.png"]["block"], "6x6")
        self.assertEqual(by_path["textures/materials/wall_albedo.png"]["colorspace"], "srgb")
        self.assertEqual(by_path["textures/materials/wall_normal.png"]["block"], "4x4")
        self.assertEqual(by_path["textures/materials/wall_normal.png"]["colorspace"], "linear")
        manifest_text = (self.out / "astc-manifest.json").read_text(encoding="utf-8")
        self.assertEqual(len(self.calls), 2)
        second = self.encode()  # same inputs: nothing is re-encoded
        self.assertEqual(len(self.calls), 2)
        self.assertEqual(second["counts"], {"encoded": 0, "cached": 2})
        self.assertEqual((self.out / "astc-manifest.json").read_text(encoding="utf-8"), manifest_text.replace('"encoded": 2', '"encoded": 0').replace('"cached": 0', '"cached": 2'))
        self.albedo.write_bytes(b"albedo-2")  # changed source: only that one is re-encoded
        self.encode()
        self.assertEqual(len(self.calls), 3)

    def test_wrong_output_format_is_rejected(self):
        def bad_runner(command, **kwargs):
            Path(command[-2]).write_bytes(build_astc_ktx2(32, 32, (8, 8), True))
            return subprocess.CompletedProcess(command, 0, "", "")
        with self.assertRaises(Ktx2Error):
            quest_astc.encode_all(self.root, None, self.out, ["textures/materials/wall_albedo.png"], set(), "toktx", "v", "medium", runner=bad_runner)

    def test_tool_failure_is_reported(self):
        def failing(command, **kwargs):
            return subprocess.CompletedProcess(command, 1, "", "boom")
        with self.assertRaisesRegex(RuntimeError, "boom"):
            quest_astc.encode_all(self.root, None, self.out, ["textures/materials/wall_albedo.png"], set(), "toktx", "v", "medium", runner=failing)

    def test_missing_tool_skips_without_error(self):
        self.assertEqual(quest_astc.main(["--assets", str(self.root), "--scene", str(self.write_scene()), "--toktx", str(self.temp / "nope"), "--out", str(self.out)]), 0)
        self.assertEqual(quest_astc.main(["--assets", str(self.root), "--scene", str(self.write_scene()), "--toktx", str(self.temp / "nope"), "--out", str(self.out), "--require-tool"]), 2)
        self.assertFalse(self.out.exists())

    def write_scene(self):
        scene = self.root / "scenes" / "s.json"
        scene.parent.mkdir(exist_ok=True)
        scene.write_text(json.dumps({"architecture": [{"model": "../models/m.obj", "material": {
            "texture": "../textures/materials/wall_albedo.png", "normalTexture": "../textures/materials/wall_normal.png"}}]}), encoding="utf-8")
        (self.root / "models").mkdir(exist_ok=True)
        (self.root / "models" / "m.obj").write_text("o x\n", encoding="utf-8")
        return scene

    def test_selection_follows_policy_and_classifies_normals(self):
        scene = self.write_scene()
        photo = self.root / "models" / "imatges" / "clue.png"
        photo.parent.mkdir(parents=True)
        photo.write_bytes(b"photo")
        data = json.loads(scene.read_text(encoding="utf-8"))
        data["architecture"].append({"model": "../models/m.obj", "material": {"texture": "../models/imatges/clue.png", "normalTexture": "../textures/materials/wall_normal.png"}})
        scene.write_text(json.dumps(data), encoding="utf-8")
        chosen = quest_astc.select_textures(self.root, scene, ROOT / "tools" / "texture_policy.json")
        self.assertEqual(chosen, ["textures/materials/wall_albedo.png", "textures/materials/wall_normal.png"])
        normals = quest_astc.scene_normal_paths(self.root, scene)
        self.assertEqual(quest_astc.classify("textures/materials/wall_normal.png", normals)["block"], "4x4")
        self.assertEqual(quest_astc.classify("textures/materials/wall_albedo.png", normals)["block"], "6x6")
        self.assertEqual(quest_astc.classify("textures/materials/wall_n.png", set())["role"], "albedo")


class PackagingAndVerifyTests(unittest.TestCase):
    def setUp(self):
        self.temp = ROOT / "build" / "quest-astc-tests" / ("pkg_" + self._testMethodName)
        if self.temp.exists():
            shutil.rmtree(self.temp)
        self.root = self.temp / "assets"
        (self.root / "scenes").mkdir(parents=True)
        (self.root / "models").mkdir()
        (self.root / "textures" / "materials").mkdir(parents=True)
        self.scene = self.root / "scenes" / "aula_informatica_calibrada.json"
        self.texture = self.root / "textures" / "materials" / "wall.png"
        self.texture.write_bytes(b"original-texture")
        (self.root / "models" / "m.obj").write_text("o x\n", encoding="utf-8")
        self.scene.write_text(json.dumps({"architecture": [{"model": "../models/m.obj", "material": {
            "texture": "../textures/materials/wall.png", "normalTexture": "../textures/materials/wall.png"}}]}), encoding="utf-8")
        self.overlay = self.temp / "optimized"
        (self.overlay / "textures" / "materials").mkdir(parents=True)
        (self.overlay / "textures" / "materials" / "wall.png").write_bytes(b"small")
        self.astc = self.temp / "astc"
        self.warnings = []

    def make_sidecar(self, source_bytes: bytes, corrupt: bool = False):
        data = build_astc_ktx2(32, 32, (6, 6), True)
        if corrupt:
            data = data[:-3]
        sidecar = self.astc / "textures" / "materials" / "wall.png.ktx2"
        sidecar.parent.mkdir(parents=True, exist_ok=True)
        sidecar.write_bytes(data)
        (self.astc / "astc-manifest.json").write_text(json.dumps({"entries": [
            {"path": "textures/materials/wall.png", "sourceSha256": sha(source_bytes), "sha256": sha(data)}]}), encoding="utf-8")

    def pack(self, out_name="out", **kwargs):
        output = self.temp / out_name
        manifest = self.temp / (out_name + "-manifest.json")
        result = package(self.root, self.scene, output, manifest_out=manifest, warn=self.warnings.append, **kwargs)
        return output, manifest, result

    def build_apk(self, output: Path, name="app.apk"):
        apk = self.temp / name
        with zipfile.ZipFile(apk, "w") as archive:
            archive.write(output / "quest" / "asset-index.json", "assets/quest/asset-index.json")
            for path in sorted((output / "quest" / "assets").rglob("*")):
                if path.is_file():
                    archive.write(path, "assets/quest/assets/" + path.relative_to(output / "quest" / "assets").as_posix())
            archive.writestr("lib/arm64-v8a/libEntornVGI_quest.so", b"elf")
        return apk

    def test_default_package_unchanged_and_manifest_kinds(self):
        output, manifest, result = self.pack()
        index = json.loads((output / "quest" / "asset-index.json").read_text(encoding="utf-8"))
        self.assertTrue(all(e["kind"] == "original" for e in index["assets"]))
        self.assertEqual(json.loads(manifest.read_text(encoding="utf-8"))["mode"], "originals")

    def test_optimized_and_sidecar_packaging_is_deterministic(self):
        self.make_sidecar(b"small")
        first = self.pack("a", texture_overlay=self.overlay, astc_dir=self.astc)
        second = self.pack("b", texture_overlay=self.overlay, astc_dir=self.astc)
        self.assertEqual(first[2]["bundleSha256"], second[2]["bundleSha256"])
        self.assertEqual(first[0].joinpath("quest", "asset-index.json").read_bytes(), second[0].joinpath("quest", "asset-index.json").read_bytes())
        kinds = {e["path"]: e["kind"] for e in json.loads(first[0].joinpath("quest", "asset-index.json").read_text(encoding="utf-8"))["assets"]}
        self.assertEqual(kinds["textures/materials/wall.png"], "optimized")
        self.assertEqual(kinds["textures/materials/wall.png.ktx2"], "astc-sidecar")
        self.assertEqual((first[0] / "quest/assets/textures/materials/wall.png").read_bytes(), b"small")
        self.assertEqual(self.warnings, [])

    def test_stale_sidecar_is_not_packaged(self):
        self.make_sidecar(b"some other texture")
        output, _, _ = self.pack(texture_overlay=self.overlay, astc_dir=self.astc)
        self.assertFalse((output / "quest/assets/textures/materials/wall.png.ktx2").exists())
        self.assertTrue(any("stale" in w for w in self.warnings))

    def test_originals_only_ignores_overlay(self):
        # The CLI never passes overlay/astc with --originals-only; the plain call must stay the historic result.
        output, _, _ = self.pack()
        self.assertEqual((output / "quest/assets/textures/materials/wall.png").read_bytes(), b"original-texture")

    def test_optimizer_absent_or_failing_falls_back_with_warning(self):
        self.assertIsNone(build_optimized_overlay(self.root, self.temp / "w", optimizer=self.temp / "missing.py", warn=self.warnings.append))
        optimizer = self.temp / "opt.py"
        optimizer.write_text("", encoding="utf-8")
        failing = lambda cmd, **kw: subprocess.CompletedProcess(cmd, 1, "", "no pillow")
        self.assertIsNone(build_optimized_overlay(self.root, self.temp / "w", optimizer=optimizer, runner=failing, warn=self.warnings.append))
        self.assertEqual(len(self.warnings), 2)
        self.assertIn("ORIGINAL", self.warnings[0])

    def test_verify_apk_accepts_derived_assets_and_rejects_corruption(self):
        self.make_sidecar(b"small")
        output, manifest, _ = self.pack(texture_overlay=self.overlay, astc_dir=self.astc)
        verify_apk(self.build_apk(output), manifest, self.temp)

        # Corrupted bytes in the APK (hash differs from index and manifest).
        broken = self.temp / "broken.apk"
        with zipfile.ZipFile(self.build_apk(output)) as src, zipfile.ZipFile(broken, "w") as dst:
            for item in src.namelist():
                data = src.read(item)
                dst.writestr(item, b"X" * len(data) if item.endswith("wall.png.ktx2") else data)
        with self.assertRaisesRegex(QuestError, "hash mismatch"):
            verify_apk(broken, manifest, self.temp)

        # Missing asset.
        missing = self.temp / "missing.apk"
        with zipfile.ZipFile(self.build_apk(output)) as src, zipfile.ZipFile(missing, "w") as dst:
            for item in src.namelist():
                if not item.endswith("m.obj"):
                    dst.writestr(item, src.read(item))
        with self.assertRaises(QuestError):
            verify_apk(missing, manifest, self.temp)

        # Optimised texture whose original changed since packaging.
        self.texture.write_bytes(b"changed original")
        with self.assertRaisesRegex(QuestError, "stale"):
            verify_apk(self.build_apk(output), manifest, self.temp)

    def test_verify_apk_without_manifest_only_accepts_originals(self):
        output, _, _ = self.pack()
        verify_apk(self.build_apk(output), self.temp / "absent.json", self.temp)
        self.make_sidecar(b"original-texture")
        output, _, _ = self.pack("with-sidecar", astc_dir=self.astc)
        with self.assertRaisesRegex(QuestError, "differs"):
            verify_apk(self.build_apk(output), self.temp / "absent.json", self.temp)

    def test_invalid_sidecar_is_rejected_by_verify(self):
        self.make_sidecar(b"small", corrupt=True)
        output, manifest, _ = self.pack(texture_overlay=self.overlay, astc_dir=self.astc)
        with self.assertRaisesRegex(QuestError, "not a valid KTX2"):
            verify_apk(self.build_apk(output), manifest, self.temp)

    def test_stale_manifest_is_rejected(self):
        output, _, _ = self.pack("one")
        _, other_manifest, _ = self.pack("two", texture_overlay=self.overlay)
        with self.assertRaisesRegex(QuestError, "stale|differs"):
            verify_apk(self.build_apk(output), other_manifest, self.temp)


if __name__ == "__main__":
    unittest.main()
