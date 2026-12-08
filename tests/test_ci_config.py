import json
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch

from tools import build, ci_config


class CiConfigTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.repo = Path(self.temp.name)
        self.gradle = self.repo / "android/app/build.gradle"
        self.gradle.parent.mkdir(parents=True)
        for file in ("vcpkg.json", "android/app/build.gradle"):
            (self.repo / file).write_bytes((ci_config.ROOT / file).read_bytes())

    def test_pins_match_project(self):
        config = ci_config.config(self.repo)
        self.assertEqual(config["vcpkg_baseline"], json.loads(
            (self.repo / "vcpkg.json").read_text())["builtin-baseline"])
        packages = config["sdk_packages"].split()
        self.assertEqual(set(packages), {
            part.replace("/", ";") for part in ci_config.quest_environment.SDK_PARTS
        })
        self.assertNotIn("tools", packages)
        self.assertIn("ndk;" + config["ndk_version"], packages)

    def test_changed_gradle_pin_is_detected(self):
        self.gradle.write_text(self.gradle.read_text().replace(
            'ndkVersion "' + ci_config.quest_environment.NDK_VERSION + '"',
            'ndkVersion "99.0.0"'))
        with self.assertRaisesRegex(ValueError, "pins disagree"):
            ci_config.config(self.repo)

    def test_invalid_baseline_is_rejected(self):
        (self.repo / "vcpkg.json").write_text('{"builtin-baseline":"master"}')
        with self.assertRaisesRegex(ValueError, "full commit SHA"):
            ci_config.config(self.repo)

    def test_ctest_cannot_succeed_without_tests(self):
        with patch.object(build, "run", return_value=0) as run:
            build.ctest(self.repo)
        self.assertIn("--no-tests=error", run.call_args.args[0])

    def test_quest_build_reuses_launcher_and_validates_apk_before_copy(self):
        apk = self.repo / "android/app/build/outputs/apk/local/debug/app-local-debug.apk"
        apk.parent.mkdir(parents=True)
        apk.write_bytes(b"fixture")
        with patch.object(build, "ROOT", self.repo), patch.object(build, "os", SimpleNamespace(name="posix")):
            with patch.object(build, "run", return_value=0) as run, \
                    patch.object(build.quest_launcher, "check_build_environment") as doctor, \
                    patch.object(build.quest_launcher, "gradle_command", return_value=["sh", "gradlew"]) as gradle, \
                    patch.object(build.quest_launcher, "verify_apk", side_effect=build.quest_launcher.QuestError("bad APK")) as verify:
                with self.assertRaisesRegex(build.quest_launcher.QuestError, "bad APK"):
                    build.quest(False)
                doctor.assert_called_once()
                gradle.assert_called_once()
                run.assert_called_once_with(["sh", "gradlew"])
                verify.assert_called_once_with(apk)
        self.assertFalse((self.repo / "build/dist").exists())


if __name__ == "__main__":
    unittest.main()
