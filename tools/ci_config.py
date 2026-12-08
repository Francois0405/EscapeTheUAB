#!/usr/bin/env python3
"""Emit CI configuration from the actual project manifests, not duplicated pins."""
from __future__ import annotations

import json
import os
from pathlib import Path
import re
import sys

if __package__:
    from . import build, quest_environment
else:
    import build
    import quest_environment

ROOT = Path(__file__).resolve().parents[1]


def config(repo: Path) -> dict[str, str]:
    baseline = json.loads((repo / "vcpkg.json").read_text(encoding="utf-8"))["builtin-baseline"]
    if not isinstance(baseline, str) or not re.fullmatch(r"[0-9a-f]{40}", baseline):
        raise ValueError("vcpkg.json must pin builtin-baseline to a full commit SHA")
    gradle = (repo / "android/app/build.gradle").read_text(encoding="utf-8")

    def read_pin(pattern: str, label: str) -> str:
        matches = re.findall(pattern, gradle, re.MULTILINE)
        if len(matches) != 1:
            raise ValueError(f"Expected exactly one pinned {label} in android/app/build.gradle")
        return matches[0]

    sdk = read_pin(r"^\s*compileSdk\s+(\d+)\s*$", "compileSdk")
    build_tools = read_pin(r'^\s*buildToolsVersion\s+"([\d.]+)"\s*$', "buildToolsVersion")
    ndk = read_pin(r'^\s*ndkVersion\s+"([\d.]+)"\s*$', "ndkVersion")
    cmake = read_pin(r'^\s*version\s+"([\d.]+)"\s*$', "CMake version")
    parts = (
        f"platforms/android-{sdk}", f"build-tools/{build_tools}",
        f"ndk/{ndk}", f"cmake/{cmake}", "platform-tools",
    )
    if set(parts) != set(quest_environment.SDK_PARTS) or ndk != quest_environment.NDK_VERSION:
        raise ValueError("SDK/NDK/CMake pins disagree: update tools/quest_environment.py with android/app/build.gradle")
    return {
        "vcpkg_baseline": baseline,
        "sdk_packages": " ".join(part.replace("/", ";") for part in parts),
        "ndk_version": ndk,
        "cmake_version": cmake,
    }


def main() -> int:
    try:
        values = config(ROOT)
        name, commit = build.version()
        if name == "unknown" or not re.fullmatch(r"[A-Za-z0-9._-]+", name):
            raise ValueError("Invalid game version in android/app/build.gradle")
        if not re.fullmatch(r"[0-9a-f]{7,40}", commit):
            raise ValueError("Could not resolve current git commit")
        values.update(name=name, commit=commit)
        print(json.dumps(values, indent=2))
        if os.environ.get("GITHUB_OUTPUT"):
            with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
                for key, value in values.items():
                    output.write(f"{key}={value}\n")
        return 0
    except (OSError, ValueError, KeyError) as error:
        print(f"CI configuration error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
