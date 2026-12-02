#!/usr/bin/env python3
"""Prepare the local-only Hirity face models (third-party, licence pending) for test builds.

Usage:
  python tools/setup_hirity_faces.py [--zip PATH] [--out DIR]

The ZIP is the original "Verity More Faces" archive. It is searched, in order, at --zip,
$ENTORNVGI_HIRITY_ZIP and local/hirity/*.zip. The converted OBJ/MTL/PNG set (13 variants) is written to
--out (default local/hirity/faces). `local/` is git-ignored: nothing here is committed or packaged unless a
build is asked for it explicitly:
  desktop : .\run-windows.ps1 -HirityFaces            (sets ENTORNVGI_HIRITY_LOCAL_FACES for that run)
  Quest   : python tools/quest.py --local-hirity-faces local/hirity/faces
No absolute path of any worktree is stored or required.
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def find_zip(explicit):
    candidates = [explicit, os.environ.get("ENTORNVGI_HIRITY_ZIP")]
    candidates += sorted((ROOT / "local" / "hirity").glob("*.zip"))
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return Path(candidate)
    return None


def verify(out):
    missing = [f"face_{i:02d}.obj" for i in range(13) if not (out / f"face_{i:02d}.obj").is_file()]
    textures = 0
    for mtl in out.glob("face_*.mtl"):
        for line in mtl.read_text(encoding="utf-8", errors="replace").splitlines():
            parts = line.strip().split(None, 1)
            if len(parts) == 2 and parts[0].lower() == "map_kd":
                if not (out / parts[1].strip()).is_file():
                    missing.append(parts[1].strip())
                textures += 1
    return missing, textures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zip")
    parser.add_argument("--out", default=str(ROOT / "local" / "hirity" / "faces"))
    parser.add_argument("--force", action="store_true", help="convert again even if the output is complete")
    args = parser.parse_args()
    out = Path(args.out).resolve()
    missing, _ = verify(out) if out.is_dir() else (["(no output)"], 0)
    if missing or args.force:
        archive = find_zip(args.zip)
        if archive is None:
            print("Hirity ZIP not found. Pass --zip, set ENTORNVGI_HIRITY_ZIP or place it in local/hirity/.", file=sys.stderr)
            return 2
        out.mkdir(parents=True, exist_ok=True)
        subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "import_verity_faces.py"), str(archive), str(out)], check=True)
        missing, _ = verify(out)
    textures = verify(out)[1]
    if missing:
        print("Incomplete face set, missing: " + ", ".join(sorted(set(missing))), file=sys.stderr)
        return 1
    print(f"OK: 13 face variants and {textures} texture references in {out}")
    print(f"Desktop: set ENTORNVGI_HIRITY_LOCAL_FACES={out}  (or run-windows.ps1 -HirityFaces)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
