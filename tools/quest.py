#!/usr/bin/env python3
"""Build and optionally install/run the Android NativeActivity APK."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import unittest
import zipfile
from unittest.mock import Mock, patch


ROOT = Path(__file__).resolve().parents[1]
ANDROID_DIR = ROOT / "android"
DEFAULT_APK = ANDROID_DIR / "app" / "build" / "outputs" / "apk" / "local" / "debug" / "app-local-debug.apk"


class QuestError(RuntimeError):
    pass


def run(command: list[str], *, capture: bool = False, check: bool = True):
    result = subprocess.run(command, cwd=ROOT, text=True,
                            stdout=subprocess.PIPE if capture else None,
                            stderr=subprocess.STDOUT if capture else None)
    if check and result.returncode:
        output = (result.stdout or "").strip()
        raise QuestError(f"Command failed ({result.returncode}): {' '.join(command)}"
                         + (f"\n{output}" if output else ""))
    return result


def adb_path() -> str:
    value = shutil.which("adb")
    sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    if not sdk and os.environ.get("ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"):
        sdk = str(Path(os.environ["ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT"]) / "android-sdk")
    if not value and sdk:
        candidate = Path(sdk) / "platform-tools" / ("adb.exe" if os.name == "nt" else "adb")
        if candidate.is_file():
            value = str(candidate)
    if not value:
        raise QuestError("adb was not found. Install Android platform-tools yourself and add adb to PATH.")
    return value


def gradle_command(platform_name: str | None = None) -> list[str]:
    platform_name = platform_name or os.name
    wrapper = ANDROID_DIR / ("gradlew.bat" if platform_name == "nt" else "gradlew")
    if not wrapper.is_file():
        raise QuestError(f"Gradle wrapper not found: {wrapper}. Q-010 Android project setup is required.")
    if platform_name == "nt":
        return [str(wrapper), "-p", str(ANDROID_DIR), ":app:assembleLocalDebug"]
    # Invoke through sh so the wrapper works even when its executable bit was
    # lost while checking it out on a POSIX filesystem.
    return ["sh", str(wrapper), "-p", str(ANDROID_DIR), ":app:assembleLocalDebug"]


def check_build_environment() -> None:
    root = os.environ.get("ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT")
    if root and not (os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")):
        os.environ["ANDROID_HOME"] = str(Path(root) / "android-sdk")
    sdk = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    missing = []
    java = Path(os.environ["JAVA_HOME"]) / "bin" / ("java.exe" if os.name == "nt" else "java") if os.environ.get("JAVA_HOME") else None
    if not java and os.name == "nt":
        # Reuse a JDK already provisioned by Gradle; never download a toolchain here.
        jdks = Path.home() / ".gradle" / "jdks"
        for candidate in sorted([*jdks.glob("*/bin/java.exe"), *jdks.glob("*/*/bin/java.exe")]):
            version = subprocess.run([str(candidate), "-version"], capture_output=True, text=True)
            if version.returncode == 0 and re.search(r'version "17[.\"]', version.stderr + version.stdout):
                java = candidate
                os.environ["JAVA_HOME"] = str(candidate.parent.parent)
                break
    if not ((java and java.is_file()) or shutil.which("java")):
        missing.append("JDK 17 (JAVA_HOME or PATH)")
    if not sdk:
        missing.append("Android SDK (ANDROID_HOME or ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT)")
    else:
        for part in ("platforms/android-34", "build-tools/34.0.0", "ndk/27.3.13750724", "cmake/3.30.5", "platform-tools"):
            if not (Path(sdk) / part).is_dir():
                missing.append(f"Android SDK {part}")
        # vcpkg's Android triplet uses ANDROID_NDK_HOME independently of AGP.
        os.environ.setdefault("ANDROID_NDK_HOME", str(Path(sdk) / "ndk" / "27.3.13750724"))
    if root:
        caches = Path(root) / "caches"
        for variable, directory in (("GRADLE_USER_HOME", "gradle"), ("VCPKG_DOWNLOADS", "vcpkg-downloads"),
                                    ("VCPKG_DEFAULT_BINARY_CACHE", "vcpkg-binaries")):
            if (caches / directory).is_dir():
                os.environ.setdefault(variable, str(caches / directory))
    vcpkg = os.environ.get("VCPKG_ROOT")
    if not vcpkg or not (Path(vcpkg) / "scripts/buildsystems/vcpkg.cmake").is_file():
        missing.append("vcpkg (VCPKG_ROOT)")
    if missing:
        raise QuestError("Missing dependencies: " + ", ".join(missing) + ". See docs/quest/ANDROID_TOOLCHAIN.md; nothing was installed.")
    print(f"Android SDK: {sdk}; Gradle: project wrapper; JDK: {java or shutil.which('java')}", flush=True)


def app_id() -> str:
    candidates = [ANDROID_DIR / "app" / "build.gradle", ANDROID_DIR / "app" / "build.gradle.kts"]
    for path in candidates:
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8")
        match = re.search(r"(?:applicationId|namespace)\s*(?:=\s*)?[\"']([^\"']+)[\"']", text)
        if match:
            return match.group(1)
    raise QuestError("Cannot determine Android application id from android/app/build.gradle(.kts).")


def select_device(adb: str, serial: str | None, execute=run) -> str | None:
    result = execute([adb, "devices"], capture=True)
    devices = []
    for line in (result.stdout or "").splitlines()[1:]:
        fields = line.split()
        if len(fields) >= 2:
            devices.append((fields[0], fields[1]))
    if serial:
        states = [state for name, state in devices if name == serial]
        if states != ["device"]:
            raise QuestError(f"Requested serial '{serial}' is not uniquely connected and authorized (state: {states or 'missing'}).")
        return serial
    online = [name for name, state in devices if state == "device"]
    if not online and not devices:
        return None
    if not online and any(state == "unauthorized" for _, state in devices):
        raise QuestError("ADB device unauthorized: accept the USB debugging prompt inside the headset.")
    if len(online) != 1:
        raise QuestError(f"Expected exactly one authorized ADB device, found {len(online)}. Pass --device explicitly.")
    return online[0]


def verify_apk(apk: Path) -> None:
    """Check every packaged asset against the index and its current source."""
    sys.path.insert(0, str(ROOT / "tools"))
    from package_quest_assets import collect_assets
    _, sources = collect_assets(ROOT / "assets", ROOT / "assets/scenes/aula_informatica_calibrada.json")
    expected = {p.relative_to((ROOT / "assets").resolve()).as_posix() for p in sources}
    with zipfile.ZipFile(apk) as archive:
        index = json.loads(archive.read("assets/quest/asset-index.json"))
        present = {entry["path"] for entry in index["assets"] if not entry["path"].startswith("models/hirity-local/")}
        if expected != present:
            raise QuestError(f"APK asset set differs from current sources: missing={sorted(expected - present)}, extra={sorted(present - expected)}")
        indexed = set()
        for entry in index["assets"]:
            name = "assets/quest/assets/" + entry["path"]
            indexed.add(name)
            data = archive.read(name)
            if len(data) != entry["size"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
                raise QuestError(f"APK asset hash mismatch: {entry['path']}")
            source = ROOT / "assets" / entry["path"]
            if not entry["path"].startswith("models/hirity-local/"):
                if not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest() != entry["sha256"]:
                    raise QuestError(f"APK asset differs from source: {entry['path']}")
        actual = {name for name in archive.namelist() if name.startswith("assets/quest/assets/") and not name.endswith("/")}
        if actual != indexed:
            raise QuestError("APK asset index does not match packaged files")
        if "lib/arm64-v8a/libEntornVGI_quest.so" not in archive.namelist():
            raise QuestError("APK is missing the ARM64 game library")
    print(f"Verified APK assets and ARM64 library: {apk}")


def execute(args, execute=run) -> None:
    apk = Path(args.apk) if args.apk else DEFAULT_APK
    if not apk.is_absolute():
        apk = ROOT / apk
    if getattr(args, "local_hirity_faces", None):
        # Read by tools/package_quest_assets.py inside the Gradle task. Local test builds only.
        os.environ["ENTORNVGI_HIRITY_LOCAL_FACES"] = str(Path(args.local_hirity_faces).resolve())
        print("WARNING: local test build with licence-pending Hirity faces; do not distribute this APK.")

    # A build failure exits before inspecting, installing, or launching any APK.
    if not args.install_only:
        if execute is run:
            check_build_environment()
        if args.clean:
            clean = gradle_command()
            clean[-1] = "clean"
            execute(clean)
        execute(gradle_command())
        if not apk.is_file():
            raise QuestError(f"Build completed but APK was not found: {apk}")
        verify_apk(apk)
        if args.no_install:
            print(f"Build complete: {apk}")
            return
    elif not apk.is_file():
        raise QuestError(f"--install-only requires an existing APK: {apk}")

    if args.no_install:
        raise QuestError("--no-install cannot be combined with --install-only")

    try:
        adb = adb_path()
    except QuestError:
        if args.install_only or args.serial:
            raise
        print(f"ADB not found; APK ready for later installation: {apk}")
        return
    chosen = select_device(adb, args.serial, execute)
    if chosen is None:
        if args.install_only or args.serial:
            raise QuestError("No authorized ADB device connected.")
        print(f"No ADB device connected; APK ready for later installation: {apk}")
        return
    execute([adb, "-s", chosen, "install", "-r", str(apk)])
    if args.install_only or args.no_run:
        print(f"Installed {apk} on {chosen}")
        return

    execute([adb, "-s", chosen, "shell", "monkey", "-p", app_id(), "1"])
    if args.logcat:
        execute([adb, "-s", chosen, "logcat", "-s", "EntornVGI_quest:I", "*:S"], check=False)


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(description=__doc__)
    modes = result.add_mutually_exclusive_group()
    modes.add_argument("--no-install", "--build-only", action="store_true", help="Build only; do not contact ADB.")
    modes.add_argument("--install-only", action="store_true", help="Install an existing APK without building or launching.")
    result.add_argument("--no-run", "--no-launch", action="store_true", help="Build and install, but do not launch.")
    result.add_argument("--serial", "--device", help="ADB serial to use; required when device selection is ambiguous.")
    result.add_argument("--clean", action="store_true", help="Clean Gradle outputs before building.")
    result.add_argument("--local-hirity-faces", metavar="DIR",
                        help="Opt-in local test build: package the git-ignored Hirity face set (tools/setup_hirity_faces.py). Never distribute that APK.")
    result.add_argument("--logcat", action="store_true", help="Follow EntornVGI_quest Android log output after launch.")
    result.add_argument("--apk", help="APK path (default: android/app/build/outputs/apk/local/debug/app-local-debug.apk).")
    result.add_argument("--self-test", action="store_true", help=argparse.SUPPRESS)
    return result


class ScriptChecks(unittest.TestCase):
    def setUp(self):
        self.apk = ROOT / "mock-test.apk"
        self.calls = []

    def args(self, *flags):
        return parser().parse_args(["--apk", str(self.apk), *flags])

    def mock_run(self, command, **kwargs):
        self.calls.append(command)
        if command[-1:] == ["devices"]:
            return subprocess.CompletedProcess(command, 0, "List of devices attached\nabc\tdevice\ndef\tdevice\n")
        return subprocess.CompletedProcess(command, 0, "")

    def test_wrong_serial_rejected_without_install(self):
        with self.assertRaisesRegex(QuestError, "not uniquely connected"):
            select_device("adb", "missing", self.mock_run)
        self.assertEqual(len(self.calls), 1)

    def test_gradle_command_uses_platform_wrapper_safely(self):
        with patch.object(Path, "is_file", return_value=True):
            self.assertEqual(gradle_command("posix"), ["sh", str(ANDROID_DIR / "gradlew"), "-p", str(ANDROID_DIR), ":app:assembleLocalDebug"])
            self.assertEqual(gradle_command("nt"), [str(ANDROID_DIR / "gradlew.bat"), "-p", str(ANDROID_DIR), ":app:assembleLocalDebug"])

    def test_build_failure_cannot_launch_stale_apk(self):
        failing = Mock(side_effect=QuestError("build failed"))
        with patch("__main__.gradle_command", return_value=["gradle", ":app:assembleLocalDebug"]):
            with self.assertRaisesRegex(QuestError, "build failed"):
                execute(self.args("--serial", "abc"), failing)
        failing.assert_called_once()

    def test_install_only_skips_build_and_launch(self):
        with patch.object(Path, "is_file", return_value=True), patch("__main__.adb_path", return_value="adb"):
            execute(self.args("--install-only", "--serial", "abc"), self.mock_run)
        self.assertEqual(self.calls[0][-1], "devices")
        self.assertEqual(self.calls[1][-3:], ["install", "-r", str(self.apk)])
        self.assertEqual(len(self.calls), 2)


def main() -> int:
    args = parser().parse_args()
    if args.self_test:
        suite = unittest.defaultTestLoader.loadTestsFromTestCase(ScriptChecks)
        return 0 if unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful() else 1
    try:
        execute(args)
    except (QuestError, OSError, zipfile.BadZipFile, KeyError, ValueError) as error:
        print(f"quest: error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
