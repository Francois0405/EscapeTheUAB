"""Pruebas de tools/texture_optimize.py con un arbol de assets sintetico (sin tocar assets/ reales).

Ejecutar desde la raiz del repositorio:
    python -I -m unittest tests/test_texture_optimize.py
"""
import hashlib
import json
import shutil
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

from tools.package_quest_assets import package
from tools.texture_optimize import run

ROOT = Path(__file__).resolve().parents[1]
POLICY = ROOT / "tools" / "texture_policy.json"


def load_image(path):
    with Image.open(path) as im:
        im.load()
        return im.copy()


def noise_rgb(size, seed):
    rng = np.random.default_rng(seed)
    base = np.linspace(0, 255, size[0], dtype=np.float32)[None, :, None] * np.ones((size[1], 1, 3), np.float32)
    return Image.fromarray(np.clip(base + rng.normal(0, 20, (size[1], size[0], 3)), 0, 255).astype(np.uint8))


def normal_map(size, seed):
    rng = np.random.default_rng(seed)
    v = rng.normal(0, 0.35, (size[1], size[0], 3)).astype(np.float32)
    v[..., 2] = 1.0
    v /= np.linalg.norm(v, axis=-1, keepdims=True)
    return Image.fromarray(np.rint((v + 1) * 127.5).astype(np.uint8))


class TextureOptimizeTests(unittest.TestCase):
    def setUp(self):
        self.base = ROOT / "build" / "texture-optimize-tests" / self._testMethodName
        if self.base.exists():
            shutil.rmtree(self.base)
        self.assets = self.base / "assets"
        mats = self.assets / "textures" / "materials"
        (self.assets / "scenes").mkdir(parents=True)
        mats.mkdir(parents=True)
        (self.assets / "models" / "imatges").mkdir(parents=True)
        (self.assets / "models" / "hirity").mkdir(parents=True)
        (self.assets / "ui").mkdir(parents=True)
        noise_rgb((1024, 1024), 1).save(mats / "rock_diff.jpg", quality=92)
        noise_rgb((1024, 512), 2).save(mats / "wide_diff.jpg", quality=92)
        normal_map((1024, 1024), 3).save(mats / "rock_nor.png")
        rgba = np.asarray(noise_rgb((1024, 1024), 4)).copy()
        alpha = np.tile(np.linspace(0, 255, 1024, dtype=np.uint8), (1024, 1))
        Image.fromarray(np.dstack([rgba, alpha]), "RGBA").save(mats / "cutout_diff.png")
        noise_rgb((2048, 2048), 5).save(self.assets / "models" / "imatges" / "photo.png")
        noise_rgb((1024, 1024), 6).save(self.assets / "models" / "hirity" / "image_01.png")
        noise_rgb((1024, 1024), 7).save(self.assets / "ui" / "hand.png")
        noise_rgb((1024, 1024), 8).save(mats / "sign_text_diff.png")
        objects = []
        for name, key in (("rock_diff.jpg", "texture"), ("wide_diff.jpg", "texture"), ("cutout_diff.png", "texture"),
                          ("sign_text_diff.png", "texture"), ("rock_nor.png", "normalTexture")):
            objects.append({"id": name, "material": {"tileSize": [1.0, 1.0], key: f"../textures/materials/{name}"}})
        objects.append({"id": "photo", "material": {"tileSize": [1.0, 1.0], "texture": "../models/imatges/photo.png"}})
        objects.append({"id": "face", "material": {"tileSize": [1.0, 1.0], "texture": "../models/hirity/image_01.png"}})
        (self.assets / "scenes" / "aula_informatica_calibrada.json").write_text(
            json.dumps({"objects": objects}), encoding="utf-8")

    def generate(self, name):
        out = self.base / name
        manifest, text, _ = run(self.assets, out, POLICY, False, False)
        return out, manifest, text

    def test_manifest_and_outputs_are_deterministic(self):
        out_a, _, text_a = self.generate("out_a")
        out_b, _, text_b = self.generate("out_b")
        self.assertEqual(text_a, text_b)
        self.assertEqual((out_a / "manifest.json").read_bytes(), (out_b / "manifest.json").read_bytes())
        files = sorted(p.relative_to(out_a).as_posix() for p in out_a.rglob("*") if p.is_file())
        self.assertEqual(files, sorted(p.relative_to(out_b).as_posix() for p in out_b.rglob("*") if p.is_file()))
        for rel in files:
            self.assertEqual((out_a / rel).read_bytes(), (out_b / rel).read_bytes(), rel)

    def test_incremental_run_skips_unchanged(self):
        out, first, _ = self.generate("out_inc")
        _, text, stats = run(self.assets, out, POLICY, False, False)
        self.assertEqual(stats["processed"], 0)
        self.assertGreater(stats["skipped_unchanged"], 0)
        self.assertEqual(text, (out / "manifest.json").read_text(encoding="utf-8"))

    def test_protected_textures_are_never_reduced(self):
        out, manifest, _ = self.generate("out_prot")
        by_path = {e["path"]: e for e in manifest["entries"]}
        for rel in ("models/imatges/photo.png", "models/hirity/image_01.png", "ui/hand.png",
                    "textures/materials/sign_text_diff.png"):
            self.assertEqual(by_path[rel]["decision"], "protected", rel)
            self.assertIsNone(by_path[rel]["new_size"], rel)
            self.assertFalse((out / rel).exists(), rel)
        # Con --copy-unchanged los protegidos salen byte a byte iguales.
        out2 = self.base / "out_copy"
        run(self.assets, out2, POLICY, False, True)
        for rel in ("models/imatges/photo.png", "models/hirity/image_01.png", "ui/hand.png"):
            self.assertEqual((out2 / rel).read_bytes(), (self.assets / rel).read_bytes(), rel)

    def test_eligible_textures_keep_aspect_alpha_and_extension(self):
        out, manifest, _ = self.generate("out_elig")
        by_path = {e["path"]: e for e in manifest["entries"]}
        rock = load_image(out / "textures/materials/rock_diff.jpg")
        self.assertEqual(rock.size, (512, 512))
        wide = load_image(out / "textures/materials/wide_diff.jpg")
        self.assertEqual(wide.size, (512, 256))
        cut = load_image(out / "textures/materials/cutout_diff.png")
        self.assertEqual(cut.mode, "RGBA")
        self.assertEqual(cut.size, (512, 512))
        alpha = np.asarray(cut)[..., 3]
        self.assertLess(int(alpha[:, 0].max()), 8)
        self.assertGreater(int(alpha[:, -1].min()), 247)
        self.assertEqual(by_path["textures/materials/rock_diff.jpg"]["decision"], "reduce")
        # el original no se toca
        self.assertEqual(load_image(self.assets / "textures/materials/rock_diff.jpg").size, (1024, 1024))

    def test_normal_maps_are_renormalised(self):
        out, manifest, _ = self.generate("out_nor")
        img = load_image(out / "textures/materials/rock_nor.png")
        self.assertEqual(img.size, (512, 512))
        v = np.asarray(img, dtype=np.float32) / 255.0 * 2.0 - 1.0
        length = np.linalg.norm(v, axis=-1)
        self.assertLess(float(np.abs(length - 1.0).max()), 0.03)  # solo cuantizacion a 8 bits

    def test_manifest_records_input_hash(self):
        _, manifest, _ = self.generate("out_hash")
        for e in manifest["entries"]:
            if e["path"] == "textures/materials/rock_diff.jpg":
                src = (self.assets / e["path"]).read_bytes()
                self.assertEqual(e["original_sha256"], hashlib.sha256(src).hexdigest())

    def test_quest_overlay_is_opt_in_and_default_is_unchanged(self):
        out, _, _ = self.generate("out_q")
        scene = self.assets / "scenes" / "aula_informatica_calibrada.json"
        plain = package(self.assets, scene, self.base / "pkg_plain")
        again = package(self.assets, scene, self.base / "pkg_again")
        self.assertEqual(plain["bundleSha256"], again["bundleSha256"])
        with_overlay = package(self.assets, scene, self.base / "pkg_overlay", out)
        self.assertNotEqual(plain["bundleSha256"], with_overlay["bundleSha256"])
        self.assertEqual(plain["count"], with_overlay["count"])
        self.assertLess(with_overlay["bytes"], plain["bytes"])

    def test_policy_change_removes_stale_outputs_and_rollback_is_clean(self):
        out, manifest, _ = self.generate("out_stale")
        self.assertTrue((out / "textures/materials/rock_diff.jpg").is_file())
        none = self.base / "policy_none.json"
        policy = json.loads(POLICY.read_text(encoding="utf-8"))
        policy["eligible_globs"] = []
        none.write_text(json.dumps(policy), encoding="utf-8")
        run(self.assets, out, none, False, False)
        images = [p for p in out.rglob("*") if p.is_file() and p.suffix.lower() in (".jpg", ".png")]
        self.assertEqual(images, [])
        scene = self.assets / "scenes" / "aula_informatica_calibrada.json"
        plain = package(self.assets, scene, self.base / "pkg_p")
        rolled = package(self.assets, scene, self.base / "pkg_r", out)
        self.assertEqual(plain["bundleSha256"], rolled["bundleSha256"])

    def test_runtime_overlay_restore_works_after_policy_change(self):
        from tools.texture_overlay import main as overlay_main
        out, _, _ = self.generate("out_rb")
        runtime = self.base / "runtime_assets"
        shutil.copytree(self.assets, runtime)
        args = ["--runtime", str(runtime), "--overlay", str(out), "--assets", str(self.assets)]
        overlay_main(["apply", *args])
        none = self.base / "policy_none.json"
        policy = json.loads(POLICY.read_text(encoding="utf-8"))
        policy["eligible_globs"] = []
        none.write_text(json.dumps(policy), encoding="utf-8")
        run(self.assets, out, none, False, False)  # el manifiesto ya no lista reducciones
        overlay_main(["restore", *args])
        rel = "textures/materials/rock_diff.jpg"
        self.assertEqual((runtime / rel).read_bytes(), (self.assets / rel).read_bytes())

    def test_runtime_overlay_applies_and_restores_but_refuses_source_tree(self):
        from tools.texture_overlay import main as overlay_main
        out, _, _ = self.generate("out_ov")
        runtime = self.base / "runtime_assets"
        shutil.copytree(self.assets, runtime)
        rel = "textures/materials/rock_diff.jpg"
        original = (runtime / rel).read_bytes()
        args = ["--runtime", str(runtime), "--overlay", str(out), "--assets", str(self.assets)]
        self.assertEqual(overlay_main(["apply", *args]), 0)
        self.assertEqual(load_image(runtime / rel).size, (512, 512))
        self.assertEqual(overlay_main(["restore", *args]), 0)
        self.assertEqual((runtime / rel).read_bytes(), original)
        self.assertEqual(overlay_main(["apply", "--runtime", str(self.assets), "--overlay", str(out),
                                       "--assets", str(self.assets)]), 2)

    # ------------------------------------------------------------ perfiles y paso de compilacion
    def generate_profile(self, name, profile):
        out = self.base / name
        manifest, text, _ = run(self.assets, out, POLICY, False, False, profile)
        return out, manifest, text

    def test_default_profile_is_conservative(self):
        _, default, _ = self.generate("out_default")
        _, explicit, _ = self.generate_profile("out_explicit", "conservative")
        self.assertEqual(default["profile"], "conservative")
        self.assertEqual(default["policy_sha256"], explicit["policy_sha256"])

    def test_profiles_differ_and_off_reduces_nothing(self):
        rel = "textures/materials/rock_diff.jpg"
        sizes = {}
        for profile in ("conservative", "ps1", "off"):
            out, manifest, _ = self.generate_profile(f"out_{profile}", profile)
            by_path = {e["path"]: e for e in manifest["entries"]}
            sizes[profile] = by_path[rel]["new_size"]
            self.assertEqual(manifest["profile"], profile)
        self.assertEqual(sizes["conservative"], [512, 512])
        self.assertEqual(sizes["ps1"], [256, 256])
        self.assertIsNone(sizes["off"])
        files = [p for p in (self.base / "out_off").rglob("*") if p.is_file() and p.suffix in (".jpg", ".png")]
        self.assertEqual(files, [])

    def test_protected_textures_stay_protected_in_every_profile(self):
        protected = ("models/imatges/photo.png", "models/hirity/image_01.png", "ui/hand.png",
                     "textures/materials/sign_text_diff.png")
        for profile in ("conservative", "ps1", "off"):
            out, manifest, _ = self.generate_profile(f"out_p_{profile}", profile)
            by_path = {e["path"]: e for e in manifest["entries"]}
            for rel in protected:
                self.assertIsNone(by_path[rel]["new_size"], (profile, rel))
                self.assertFalse((out / rel).exists(), (profile, rel))

    def test_unknown_profile_is_rejected(self):
        with self.assertRaises(ValueError):
            run(self.assets, self.base / "out_bad", POLICY, False, False, "nope")

    def test_every_profile_is_deterministic(self):
        for profile in ("conservative", "ps1"):
            a, _, ta = self.generate_profile(f"da_{profile}", profile)
            b, _, tb = self.generate_profile(f"db_{profile}", profile)
            self.assertEqual(ta, tb)
            for p in sorted(a.rglob("*")):
                if p.is_file():
                    self.assertEqual(p.read_bytes(), (b / p.relative_to(a)).read_bytes(), (profile, p.name))

    def test_manifest_records_inputs_profile_and_tool_version(self):
        out, manifest, text = self.generate_profile("out_meta", "ps1")
        self.assertEqual(manifest["profile"], "ps1")
        self.assertRegex(manifest["tool_version"], r"^\d+\.\d+\.\d+$")
        self.assertEqual(len(manifest["inputs_sha256"]), 64)
        self.assertEqual(manifest["input_count"], len(manifest["entries"]))
        for e in manifest["entries"]:
            self.assertEqual(len(e["original_sha256"]), 64)
        self.assertNotIn(str(ROOT), text)  # sin rutas absolutas personales
        # cambiar un original cambia el resumen de entradas
        extra = self.assets / "textures/materials/rock_diff.jpg"
        noise_rgb((1024, 1024), 99).save(extra, quality=92)
        _, changed, _ = self.generate_profile("out_meta2", "ps1")
        self.assertNotEqual(manifest["inputs_sha256"], changed["inputs_sha256"])

    def test_sync_runtime_applies_restores_and_never_touches_sources(self):
        from tools.texture_optimize import sync_runtime
        runtime = self.base / "runtime_assets"
        shutil.copytree(self.assets, runtime)
        rel = "textures/materials/rock_diff.jpg"
        original = (self.assets / rel).read_bytes()
        out, manifest, _ = self.generate_profile("out_sync", "conservative")
        res = sync_runtime(self.assets, out, runtime, manifest)
        self.assertGreater(res["applied"], 0)
        self.assertEqual(load_image(runtime / rel).size, (512, 512))
        self.assertEqual(sync_runtime(self.assets, out, runtime, manifest)["applied"], 0)  # idempotente
        out, manifest, _ = self.generate_profile("out_sync", "ps1")
        sync_runtime(self.assets, out, runtime, manifest)
        self.assertEqual(load_image(runtime / rel).size, (256, 256))
        out, manifest, _ = self.generate_profile("out_sync", "off")
        res = sync_runtime(self.assets, out, runtime, manifest)
        self.assertGreater(res["restored"], 0)
        self.assertEqual((runtime / rel).read_bytes(), original)
        self.assertEqual((self.assets / rel).read_bytes(), original)
        with self.assertRaises(ValueError):
            sync_runtime(self.assets, out, self.assets, manifest)

    def test_cli_for_android_packager_and_soft_fallback(self):
        from tools.texture_optimize import main as cli
        out, mf = self.base / "cli_out", self.base / "cli_manifest.json"
        self.assertEqual(cli(["--assets", str(self.assets), "--out", str(out), "--profile", "ps1",
                              "--manifest", str(mf)]), 0)
        data = json.loads(mf.read_text(encoding="utf-8"))
        self.assertEqual(data["profile"], "ps1")
        self.assertEqual(mf.read_bytes(), (out / "manifest.json").read_bytes())
        self.assertTrue((out / "textures/materials/rock_diff.jpg").is_file())
        missing = self.base / "no_such_assets"
        self.assertEqual(cli(["--assets", str(missing), "--out", str(self.base / "x"), "--soft"]), 0)
        with self.assertRaises(Exception):
            cli(["--assets", str(missing), "--out", str(self.base / "y")])

    def test_cmake_step_is_optional_and_never_fails_the_build(self):
        cmake = (ROOT / "cmake" / "TextureOptimization.cmake").read_text(encoding="utf-8")
        self.assertIn("option(ENTORNVGI_OPTIMIZE_TEXTURES", cmake)
        self.assertIn('ENTORNVGI_TEXTURE_PROFILE "conservative"', cmake)
        self.assertIn("--soft", cmake)
        self.assertNotIn("FATAL_ERROR", cmake)
        self.assertEqual(cmake.count("message(WARNING"), 4)
        src = (ROOT / "src" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("entornvgi_setup_texture_optimization", src)
        self.assertIn("--out", cmake)
        self.assertNotIn("--out \"${TX_ASSETS_DIR}", cmake)  # nunca escribe sobre assets/


class CompareMetricsTests(unittest.TestCase):
    def test_identical_images_and_screen_density(self):
        from tools import texture_compare as tc
        img = noise_rgb((64, 64), 11)
        q = tc.compare_pair(img, img)
        self.assertEqual(q["psnr_db"], float("inf"))
        self.assertAlmostEqual(q["ssim"], 1.0, places=6)
        down = tc.compare_pair(img, img.resize((32, 32), Image.LANCZOS))
        self.assertLess(down["ssim"], 1.0)
        self.assertLess(down["hf_ratio"], 1.0)
        self.assertAlmostEqual(tc.screen_px_per_m(360, 1.0), 311.77, places=1)


class RepoAssetsTests(unittest.TestCase):
    def test_mtl_have_no_absolute_paths_and_no_missing_maps(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location("texture_audit", ROOT / "tools" / "texture_audit.py")
        audit = importlib.util.module_from_spec(spec)
        import sys
        sys.modules["texture_audit"] = audit
        spec.loader.exec_module(audit)
        problems = []
        for mtl in sorted((ROOT / "assets").rglob("*.mtl")):
            for _mat, maps in audit.parse_mtl(mtl).items():
                for directive, name in maps:
                    if (len(name) > 1 and name[1] == ":") or name.startswith(("/", "\\")) or "\\" in name:
                        problems.append(f"{mtl.name}: ruta absoluta o con barra invertida: {name}")
                    elif not (mtl.parent / name).is_file():
                        problems.append(f"{mtl.name}: {directive} apunta a un fichero inexistente: {name}")
        self.assertEqual(problems, [])

    def test_safe_box_mtl_points_to_existing_textures(self):
        text = (ROOT / "assets/models/Marc/cajaFuerteAbierta.mtl").read_text(encoding="utf-8")
        self.assertNotIn("C:/", text)
        for name in ("BaseColor", "Roughness", "Metallic", "Alpha", "Normal"):
            self.assertTrue((ROOT / f"assets/models/Marc/textures/Safe_{name}.png").is_file(), name)
            self.assertIn(f"textures/Safe_{name}.png", text)


if __name__ == "__main__":
    unittest.main()
