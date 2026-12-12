#!/usr/bin/env python3
"""Build and optionally install/run the Android NativeActivity APK."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import unittest
import zipfile
from unittest.mock import Mock, patch

if __package__:
    from .quest_environment import QuestEnvironmentError, configure, find_adb
else:
    from quest_environment import QuestEnvironmentError, configure, find_adb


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
    value = find_adb(ROOT, Path.home(), os.environ, sys.platform)
    if not value:
        raise QuestError("adb was not found. Install Android platform-tools yourself or configure the SDK.")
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
    requested_java_home = os.environ.get("JAVA_HOME")
    project_config = ANDROID_DIR / "quest.local.properties"
    project_java_home = None
    if project_config.is_file():
        for line in project_config.read_text(encoding="utf-8-sig").splitlines():
            match = re.match(r"^\s*jdk\.home\s*[=:]\s*(.*?)\s*$", line)
            if match and match.group(1):
                project_java_home = match.group(1).replace(r"\ ", " ")
                break
    sdk, java, vcpkg = configure(ROOT, Path.home(), os.environ, sys.platform)
    if requested_java_home and not project_java_home and Path(requested_java_home).resolve() != java.resolve().parent.parent:
        print(f"JAVA_HOME {requested_java_home} is incompatible; using installed project-process JDK {java.parent.parent}.", flush=True)
    print(f"Android SDK: {sdk}; Gradle: project wrapper; JDK: {java}; vcpkg: {vcpkg}", flush=True)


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


DEFAULT_PACKAGING_MANIFEST = ANDROID_DIR / "app" / "build" / "generated" / "questPackaging" / "packaging-manifest.json"


def verify_apk(apk: Path, manifest_path: Path | None = None, root: Path | None = None) -> None:
    """Check every packaged asset against the index, the packaging manifest and the current sources.

    Original files must equal their source in assets/. Derived files (optimised textures, ASTC sidecars) are
    verified by the hashes recorded in the packaging manifest written by tools/package_quest_assets.py: an
    optimised texture must still derive from the current source, and a sidecar from the texture packaged next
    to it. Without a manifest only unmodified originals are accepted."""
    root = root or ROOT
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from package_quest_assets import collect_assets
    from quest_ktx2 import Ktx2Error, parse_ktx2
    manifest_path = manifest_path or DEFAULT_PACKAGING_MANIFEST
    manifest = None
    if manifest_path.is_file():
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    _, sources = collect_assets(root / "assets", root / "assets/scenes/aula_informatica_calibrada.json")
    expected = {p.relative_to((root / "assets").resolve()).as_posix() for p in sources}
    manifest_entries = {e["path"]: e for e in manifest["assets"]} if manifest else {}
    derived_extra = {path for path, e in manifest_entries.items() if e.get("kind") == "astc-sidecar"}
    with zipfile.ZipFile(apk) as archive:
        index = json.loads(archive.read("assets/quest/asset-index.json"))
        present = {entry["path"] for entry in index["assets"]}
        if expected | derived_extra != present:
            raise QuestError(f"APK asset set differs from current sources: missing={sorted((expected | derived_extra) - present)}, extra={sorted(present - (expected | derived_extra))}")
        if manifest is not None:
            if set(manifest_entries) != present or manifest.get("bundleSha256") != index.get("bundleSha256"):
                raise QuestError("APK asset index does not match the packaging manifest (stale manifest or APK)")
        index_by_path = {entry["path"]: entry for entry in index["assets"]}
        names = set(archive.namelist())
        indexed = set()
        for entry in index["assets"]:
            name = "assets/quest/assets/" + entry["path"]
            indexed.add(name)
            if name not in names:
                raise QuestError(f"APK is missing packaged asset: {entry['path']}")
            data = archive.read(name)
            digest = hashlib.sha256(data).hexdigest()
            if len(data) != entry["size"] or digest != entry["sha256"]:
                raise QuestError(f"APK asset hash mismatch: {entry['path']}")
            record = manifest_entries.get(entry["path"])
            kind = record.get("kind", "original") if record else "original"
            if record and (record["sha256"] != digest or record["size"] != len(data)):
                raise QuestError(f"APK asset differs from the packaging manifest: {entry['path']}")
            source = root / "assets" / entry["path"]
            if kind == "original":
                if not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest() != entry["sha256"]:
                    raise QuestError(f"APK asset differs from source: {entry['path']}")
            elif kind == "optimized":
                if not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest() != record.get("sourceSha256"):
                    raise QuestError(f"optimised texture is stale (source changed since packaging): {entry['path']}")
            elif kind == "astc-sidecar":
                companion = index_by_path.get(entry["path"][:-len(".ktx2")]) if entry["path"].endswith(".ktx2") else None
                if companion is None or companion["sha256"] != record.get("sourceSha256"):
                    raise QuestError(f"ASTC sidecar does not match the packaged texture: {entry['path']}")
                try:
                    parse_ktx2(data)
                except Ktx2Error as error:
                    raise QuestError(f"ASTC sidecar is not a valid KTX2 file ({error}): {entry['path']}") from error
            else:
                raise QuestError(f"unknown asset kind {kind!r}: {entry['path']}")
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
    install = [adb, "-s", chosen, "install", "-r", str(apk)]
    try:
        # Capture adb's failure text so signature mismatches can be explained
        # without attempting an uninstall as a fallback.
        execute(install, capture=True)
    except QuestError as error:
        if "INSTALL_FAILED_UPDATE_INCOMPATIBLE" not in str(error):
            raise
        if not args.reinstall:
            raise QuestError("Installed APK has a different signature. App data and preferences are preserved. "
                             "If you accept losing them, rerun with --reinstall.") from error
        print(f"WARNING: --reinstall will uninstall {app_id()} and erase its local app data/preferences.", flush=True)
        execute([adb, "-s", chosen, "uninstall", app_id()])
        execute(install)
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
    modes.add_argument("--doctor", "-Doctor", dest="doctor", action="store_true", help="Check installed build tools only; do not build or contact ADB.")
    modes.add_argument("--install-only", action="store_true", help="Install an existing APK without building or launching.")
    result.add_argument("--no-run", "--no-launch", action="store_true", help="Build and install, but do not launch.")
    result.add_argument("--serial", "--device", help="ADB serial to use; required when device selection is ambiguous.")
    result.add_argument("--clean", action="store_true", help="Clean Gradle outputs before building.")
    result.add_argument("--reinstall", action="store_true", help="On signature conflict only, uninstall first (erases this app's data/preferences).")
    result.add_argument("--logcat", action="store_true", help="Follow EntornVGI_quest Android log output after launch.")
    result.add_argument("--apk", help="APK path (default: android/app/build/outputs/apk/local/debug/app-local-debug.apk).")
    result.add_argument("--packaging-manifest", help="packaging manifest written by tools/package_quest_assets.py "
                        "(default: android/app/build/generated/questPackaging/packaging-manifest.json).")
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

    def test_windows_legacy_doctor_spelling_is_accepted(self):
        self.assertTrue(parser().parse_args(["-Doctor"]).doctor)

    def test_signature_conflict_never_uninstalls_without_explicit_reinstall(self):
        calls = []

        def fake(command, **kwargs):
            calls.append(command)
            if command[-1:] == ["devices"]:
                return subprocess.CompletedProcess(command, 0, "List of devices attached\nabc\tdevice\n")
            raise QuestError("Command failed: INSTALL_FAILED_UPDATE_INCOMPATIBLE")

        with patch.object(Path, "is_file", return_value=True), patch("__main__.adb_path", return_value="adb"):
            with self.assertRaisesRegex(QuestError, "--reinstall"):
                execute(self.args("--install-only", "--serial", "abc"), fake)
        self.assertEqual(len(calls), 2)
        self.assertFalse(any(command[-2:] == ["uninstall", app_id()] for command in calls))

    def test_signature_conflict_uninstalls_only_with_explicit_flag(self):
        calls = []
        failed_once = False

        def fake(command, **kwargs):
            nonlocal failed_once
            calls.append(command)
            if command[-1:] == ["devices"]:
                return subprocess.CompletedProcess(command, 0, "List of devices attached\nabc\tdevice\n")
            if command[-3:-1] == ["install", "-r"] and not failed_once:
                failed_once = True
                raise QuestError("Command failed: INSTALL_FAILED_UPDATE_INCOMPATIBLE")
            return subprocess.CompletedProcess(command, 0, "Success")

        with patch.object(Path, "is_file", return_value=True), patch("__main__.adb_path", return_value="adb"):
            execute(self.args("--install-only", "--reinstall", "--serial", "abc"), fake)
        self.assertEqual(calls[2], ["adb", "-s", "abc", "uninstall", app_id()])
        self.assertEqual(len(calls), 4)


def main() -> int:
    args = parser().parse_args()
    if args.self_test:
        suite = unittest.defaultTestLoader.loadTestsFromTestCase(ScriptChecks)
        return 0 if unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful() else 1
    try:
        if args.doctor:
            check_build_environment()
            print("Quest toolchain ready. No build or device access performed.")
            return 0
        execute(args)
    except (QuestError, QuestEnvironmentError, OSError, zipfile.BadZipFile, KeyError, ValueError) as error:
        print(f"quest: error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
