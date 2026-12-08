#!/usr/bin/env python3
"""One command per platform, reusing the existing launchers and tools.

  python tools/build.py windows [--release] [--test]
  python tools/build.py macos   [--release] [--test]
  python tools/build.py quest   [--test]            # APK arm64 (debug-signed local flavour)
  python tools/build.py version                     # prints "<versionName> <commit>"

Nothing here installs toolchains, publishes artifacts or touches git history. Quest needs the Android
environment described in docs/quest/ANDROID_TOOLCHAIN.md (JDK 17, SDK/NDK, VCPKG_ROOT); on Windows the
persistent toolchain script is used so SDK/NDK are never downloaded twice.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path

if __package__:
    from . import quest as quest_launcher
else:
    import quest as quest_launcher


ROOT = Path(__file__).resolve().parents[1]


def run(command: list[str], **kwargs) -> int:
    print("+", " ".join(str(part) for part in command), flush=True)
    return subprocess.call(command, cwd=ROOT, **kwargs)


def version() -> tuple[str, str]:
    gradle = (ROOT / "android/app/build.gradle").read_text(encoding="utf-8")
    match = re.search(r'gameVersionName\s*=\s*"([^"]+)"', gradle)
    name = match.group(1) if match else "unknown"
    commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True).stdout.strip() or "unknown"
    return name, commit


def ctest(build_dir: Path) -> int:
    return run(["ctest", "--test-dir", str(build_dir), "--output-on-failure", "--no-tests=error"])


def windows(release: bool, test: bool) -> int:
    configuration = "Release" if release else "Debug"
    code = run(["pwsh", "-NoProfile", "-File", str(ROOT / "run-windows.ps1"), "-Configuration", configuration, "-NoRun"])
    return code or (ctest(ROOT / "build" / f"windows-{configuration.lower()}") if test else 0)


def macos(release: bool, test: bool) -> int:
    code = run(["bash", str(ROOT / "run-macos.sh"), "--release" if release else "--debug", "--no-run"])
    return code or (ctest(ROOT / "build" / f"macos-{'release' if release else 'debug'}") if test else 0)


def quest(test: bool) -> int:
    if os.name == "nt":
        code = run(["pwsh", "-NoProfile", "-File", str(ROOT / "tools/quest-android-environment.ps1"), "-BuildApk"])
    else:
        # Use the same portable launcher and process-local environment as run-quest.sh.
        quest_launcher.check_build_environment()
        code = run(quest_launcher.gradle_command())
    if code:
        return code
    apk = ROOT / "android/app/build/outputs/apk/local/debug/app-local-debug.apk"
    if not apk.is_file():
        print("build.py: Gradle reported success but the APK is missing", file=sys.stderr)
        return 1
    quest_launcher.verify_apk(apk)
    name, commit = version()
    dist = ROOT / "build" / "dist"
    dist.mkdir(parents=True, exist_ok=True)
    target = dist / f"EscapeTheUAB-quest-{name}-{commit}.apk"
    target.write_bytes(apk.read_bytes())
    print(f"APK: {target}")
    return run([sys.executable, "-m", "unittest", "tests/test_package_quest_assets.py"]) if test else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("target", choices=["windows", "macos", "quest", "version"])
    parser.add_argument("--release", action="store_true")
    parser.add_argument("--test", action="store_true")
    args = parser.parse_args()
    if args.target == "version":
        print(*version())
        return 0
    if args.target == "windows":
        return windows(args.release, args.test)
    if args.target == "macos":
        return macos(args.release, args.test)
    try:
        return quest(args.test)
    except (quest_launcher.QuestError, quest_launcher.QuestEnvironmentError,
            OSError, zipfile.BadZipFile, KeyError, ValueError) as error:
        print(f"build.py: Quest build/verification failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
