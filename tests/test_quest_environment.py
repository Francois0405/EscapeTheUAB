import os
import shutil
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from uuid import uuid4

from tools import quest_environment as qe


class QuestEnvironmentTests(unittest.TestCase):
    def setUp(self):
        configured_temp = os.environ.get("ESCAPETHEUAB_TEST_TMPDIR")
        if configured_temp:
            # Some managed Windows workspaces deny nested writes under the
            # default tempfile ACL. Use a pre-created, isolated parent supplied
            # by the test runner; each test still owns and removes its folder.
            self.root = (Path(configured_temp) / ("quest-env-" + uuid4().hex)).resolve()
            self.root.mkdir(parents=True)
            self.addCleanup(shutil.rmtree, self.root)
        else:
            self.temp = tempfile.TemporaryDirectory()
            self.addCleanup(self.temp.cleanup)
            self.root = Path(self.temp.name).resolve()
        self.repo = self.root / "Repo with spaces"
        self.home = self.root / "Home with spaces"
        self.repo.mkdir()
        self.home.mkdir()
        (self.repo / "android").mkdir()
        self.env = {}

    def sdk(self, path, *, windows=False):
        for part in qe.SDK_PARTS:
            (path / part).mkdir(parents=True, exist_ok=True)
        (path / "platform-tools" / ("adb.exe" if windows else "adb")).touch()
        return path.resolve()

    def vcpkg(self, path):
        target = path / "scripts/buildsystems/vcpkg.cmake"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.touch()
        return path

    def jdk(self, path, windows=False):
        (path / "bin").mkdir(parents=True, exist_ok=True)
        for command in ("java", "javac"):
            (path / "bin" / (command + ".exe" if windows else command)).touch()
        return path

    def discover(self, system="darwin"):
        return qe.discover_sdk(self.repo, self.home, self.env, system)

    def test_macos_default_sdk_no_exports(self):
        sdk = self.sdk(self.home / "Library/Android/sdk")
        self.assertEqual(self.discover(), sdk)
        self.assertEqual(qe.find_adb(self.repo, self.home, self.env, "darwin"), str(sdk / "platform-tools/adb"))

    def test_windows_default_sdk_and_adb_no_exports(self):
        self.env["LOCALAPPDATA"] = str(self.root / "Local")
        sdk = self.sdk(Path(self.env["LOCALAPPDATA"]) / "Android/Sdk", windows=True)
        self.assertEqual(self.discover("win32"), sdk)
        self.assertEqual(qe.find_adb(self.repo, self.home, self.env, "win32"), str(sdk / "platform-tools/adb.exe"))

    def test_local_properties_and_spaces(self):
        sdk = self.sdk(self.root / "SDK with spaces")
        (self.repo / "android/local.properties").write_text("sdk.dir=" + str(sdk).replace(" ", r"\ ") + "\n")
        self.assertEqual(self.discover(), sdk)

    def test_explicit_sdk_takes_precedence(self):
        self.sdk(self.home / "Library/Android/sdk")
        sdk = self.sdk(self.root / "Custom Android SDK")
        self.env["ANDROID_HOME"] = str(sdk)
        self.assertEqual(self.discover(), sdk)

    def test_conflicting_env_rejected(self):
        self.env["ANDROID_HOME"] = str(self.root / "one")
        self.env["ANDROID_SDK_ROOT"] = str(self.root / "two")
        with self.assertRaisesRegex(qe.QuestEnvironmentError, "different SDKs"):
            self.discover()

    def test_conflicting_local_properties_rejected(self):
        sdk = self.sdk(self.root / "Custom SDK")
        self.env["ANDROID_HOME"] = str(sdk)
        (self.repo / "android/local.properties").write_text("sdk.dir=" + str(self.root / "other") + "\n")
        with self.assertRaisesRegex(qe.QuestEnvironmentError, "local.properties"):
            self.discover()

    def test_custom_external_toolchain(self):
        self.env["ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"] = str(self.root / "External toolchain")
        sdk = self.sdk(Path(self.env["ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"]) / "android-sdk")
        self.assertEqual(self.discover("win32"), sdk)

    def test_ignored_project_config_discovers_custom_sdk_and_vcpkg(self):
        sdk = self.sdk(self.root / "U Android SDK", windows=True)
        vcpkg = self.vcpkg(self.root / "D Visual Studio/VC/vcpkg")
        gradle_home = self.home / ".gradle"
        (self.repo / "android/quest.local.properties").write_text(
            "sdk.dir=" + str(sdk).replace(" ", r"\ ") + "\n" +
            "vcpkg.root=" + str(vcpkg).replace(" ", r"\ ") + "\n" +
            "gradle.user.home=" + str(gradle_home).replace(" ", r"\ ") + "\n")
        self.assertEqual(qe.discover_sdk(self.repo, self.home, self.env, "win32"), sdk)
        self.assertEqual(qe.discover_vcpkg(self.repo, self.home, self.env, "win32"), vcpkg)
        env = {"ANDROID_HOME": str(sdk), "VCPKG_ROOT": str(vcpkg), "JAVA_HOME": str(self.jdk(self.root / "JDK", windows=True))}
        (gradle_home / "wrapper/dists/gradle-8.7-bin").mkdir(parents=True)
        with patch.object(qe, "java_version", return_value=17):
            qe.configure(self.repo, self.home, env, "win32")
        self.assertEqual(Path(env["GRADLE_USER_HOME"]), gradle_home)

    def test_explicit_gradle_cache_overrides_local_default_without_editing_it(self):
        sdk = self.sdk(self.root / "SDK", windows=True)
        vcpkg = self.vcpkg(self.root / "vcpkg")
        java = self.jdk(self.root / "JDK", windows=True)
        local_home = self.home / ".gradle-local"
        explicit_home = self.root / "existing-cache" / "gradle"
        (self.repo / "android/quest.local.properties").write_text(
            "gradle.user.home=" + str(local_home).replace(" ", r"\ ") + "\n")
        properties_before = (self.repo / "android/quest.local.properties").read_bytes()
        self.env.update({"ANDROID_HOME": str(sdk), "VCPKG_ROOT": str(vcpkg),
                         "JAVA_HOME": str(java), "GRADLE_USER_HOME": str(explicit_home)})
        with patch.object(qe, "java_version", return_value=17):
            qe.configure(self.repo, self.home, self.env, "win32")
        self.assertEqual(Path(self.env["GRADLE_USER_HOME"]), explicit_home)
        self.assertEqual((self.repo / "android/quest.local.properties").read_bytes(), properties_before)

    def test_windows_project_default_toolchain(self):
        self.env["LOCALAPPDATA"] = str(self.root / "Local")
        sdk = self.sdk(Path(self.env["LOCALAPPDATA"]) / "EscapeTheUAB/QuestNative/android-sdk")
        self.assertEqual(self.discover("win32"), sdk)

    def test_skip_incomplete_automatic_sdk(self):
        (self.home / "Library/Android/sdk").mkdir(parents=True)
        sdk = self.sdk(self.repo / "build/android-toolchain/android-sdk")
        self.assertEqual(self.discover(), sdk)

    def test_incomplete_explicit_sdk_stays_explicit(self):
        self.sdk(self.home / "Library/Android/sdk")
        sdk = self.root / "broken"
        sdk.mkdir()
        self.env["ANDROID_HOME"] = str(sdk)
        self.assertEqual(self.discover(), sdk)
        self.assertIn("ndk/27.3.13750724", qe.missing_sdk_parts(sdk))

    def test_home_vcpkg_and_installed_java_discovered(self):
        vcpkg = self.vcpkg(self.home / "vcpkg")
        jdk = self.jdk(self.home / ".gradle/jdks/example")
        with patch.object(qe, "java_version", return_value=17):
            self.assertEqual(qe.discover_java(self.repo, self.home, self.env, "linux"), jdk / "bin/java")
        self.assertEqual(qe.discover_vcpkg(self.repo, self.home, self.env, "darwin"), vcpkg)

    def test_windows_visual_studio_vcpkg(self):
        self.env["VSINSTALLDIR"] = str(self.root / "Visual Studio")
        vcpkg = self.vcpkg(Path(self.env["VSINSTALLDIR"]) / "VC/vcpkg")
        with patch.object(qe.shutil, "which", return_value=None):
            self.assertEqual(qe.discover_vcpkg(self.repo, self.home, self.env, "win32"), vcpkg)

    def test_configure_sets_process_env_without_modifying_properties(self):
        sdk = self.sdk(self.home / "Library/Android/sdk")
        vcpkg = self.vcpkg(self.home / "vcpkg")
        java = self.jdk(self.root / "JDK")
        self.env["JAVA_HOME"] = str(java)
        with patch.object(qe, "java_version", return_value=17):
            qe.configure(self.repo, self.home, self.env, "darwin")
        self.assertEqual(self.env["ANDROID_HOME"], str(sdk))
        self.assertEqual(self.env["ANDROID_SDK_ROOT"], str(sdk))
        self.assertEqual(self.env["ANDROID_NDK_HOME"], str(sdk / "ndk/27.3.13750724"))
        self.assertEqual(self.env["VCPKG_ROOT"], str(vcpkg))
        self.assertFalse((self.repo / "android/local.properties").exists())

    def test_incompatible_global_java_falls_back_to_cached_jdk17_for_child_process(self):
        sdk = self.sdk(self.root / "SDK", windows=True)
        vcpkg = self.vcpkg(self.root / "vcpkg")
        global_jdk = self.jdk(self.root / "JDK25", windows=True)
        cached_jdk = self.jdk(self.home / ".gradle/jdks/adoptium-17", windows=True)
        self.env.update({"ANDROID_HOME": str(sdk), "VCPKG_ROOT": str(vcpkg), "JAVA_HOME": str(global_jdk)})
        with patch.object(qe, "java_version", side_effect=lambda path: 25 if str(path).startswith(str(global_jdk)) else 17):
            _, java, _ = qe.configure(self.repo, self.home, self.env, "win32")
        self.assertEqual(java, cached_jdk / "bin/java.exe")
        self.assertEqual(Path(self.env["JAVA_HOME"]), cached_jdk)

    def test_explicit_project_jdk_is_honored_and_checked(self):
        sdk = self.sdk(self.root / "SDK", windows=True)
        vcpkg = self.vcpkg(self.root / "vcpkg")
        project_jdk = self.jdk(self.root / "Project JDK25", windows=True)
        (self.repo / "android/quest.local.properties").write_text("jdk.home=" + str(project_jdk) + "\n")
        self.env.update({"ANDROID_HOME": str(sdk), "VCPKG_ROOT": str(vcpkg), "JAVA_HOME": str(self.jdk(self.root / "Global JDK", windows=True))})
        with patch.object(qe, "java_version", return_value=25):
            with self.assertRaisesRegex(qe.QuestEnvironmentError, "compatible JDK 17-21"):
                qe.configure(self.repo, self.home, self.env, "win32")

    def test_missing_dependencies_fail_without_env_writes(self):
        with patch.object(qe, "discover_java", return_value=None), patch.object(qe, "discover_vcpkg", return_value=None):
            with self.assertRaisesRegex(qe.QuestEnvironmentError, "Missing dependencies:.*Android SDK"):
                qe.configure(self.repo, self.home, self.env, "darwin")
        self.assertEqual(self.env, {})

    def test_install_only_uses_standalone_adb_without_sdk(self):
        with patch.object(qe.shutil, "which", return_value="standalone-adb"):
            self.assertEqual(qe.find_adb(self.repo, self.home, self.env, "darwin"), "standalone-adb")


if __name__ == "__main__":
    unittest.main()
