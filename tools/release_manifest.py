#!/usr/bin/env python3
"""Create or update the update manifest (schema 1) read by src/app/update/UpdateCheck.h.

Hashes and sizes are computed from the real files, so a manifest can never describe a package that was
not built. Existing channels in --merge are preserved, so stable and experimental can be published
independently. Nothing is uploaded: this only writes a JSON file.

  python tools/release_manifest.py --channel experimental --version 0.1.0-dev --commit $(git rev-parse --short HEAD) \
      --artifact quest-arm64=build/dist/EscapeTheUAB-quest.apk --base-url https://<pages-host>/downloads/ \
      --merge manifest.json --out manifest.json
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from datetime import datetime, timezone
from pathlib import Path

VERSION = re.compile(r"^\d+(\.\d+){0,2}(-[0-9A-Za-z.]+)?$")


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def build_channel(version: str, commit: str, artifacts: list[tuple[str, Path]], base_url: str,
                  minimum_compatible: str, notes: str, built_at: str | None = None) -> dict:
    if not VERSION.match(version):
        raise ValueError(f"invalid version: {version}")
    if minimum_compatible and not VERSION.match(minimum_compatible):
        raise ValueError(f"invalid minimumCompatible: {minimum_compatible}")
    entries = []
    for platform, path in artifacts:
        if not path.is_file():
            raise FileNotFoundError(f"artifact not found: {path}")
        entry = {"platform": platform, "file": path.name, "sha256": sha256_of(path), "size": path.stat().st_size}
        if base_url:
            entry["url"] = base_url.rstrip("/") + "/" + path.name
        entries.append(entry)
    if not entries:
        raise ValueError("at least one --artifact is required")
    channel = {
        "version": version,
        "commit": commit,
        "builtAt": built_at or datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "artifacts": entries,
    }
    if minimum_compatible:
        channel["minimumCompatible"] = minimum_compatible
    if notes:
        channel["notes"] = notes
    return channel


def update_manifest(existing: dict | None, channel_name: str, channel: dict) -> dict:
    manifest = existing if existing and existing.get("schema") == 1 else {"schema": 1, "channels": {}}
    manifest.setdefault("channels", {})[channel_name] = channel
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--channel", required=True, choices=["stable", "experimental"])
    parser.add_argument("--version", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--artifact", action="append", default=[], metavar="PLATFORM=PATH")
    parser.add_argument("--base-url", default="")
    parser.add_argument("--minimum-compatible", default="")
    parser.add_argument("--notes", default="")
    parser.add_argument("--merge", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        artifacts = []
        for item in args.artifact:
            platform, _, location = item.partition("=")
            if not platform or not location:
                raise ValueError(f"--artifact must be PLATFORM=PATH, got: {item}")
            artifacts.append((platform, Path(location)))
        channel = build_channel(args.version, args.commit, artifacts, args.base_url, args.minimum_compatible, args.notes)
        existing = json.loads(args.merge.read_text(encoding="utf-8")) if args.merge and args.merge.is_file() else None
        manifest = update_manifest(existing, args.channel, channel)
    except (ValueError, FileNotFoundError, json.JSONDecodeError) as error:
        print(f"release_manifest: {error}", file=sys.stderr)
        return 1
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {args.out} (channel {args.channel}, version {args.version}, {len(artifacts)} artifact(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main())
