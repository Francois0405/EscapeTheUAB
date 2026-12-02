#!/usr/bin/env python3
"""Build a deterministic, scene-scoped Android asset bundle without editing source assets."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import shlex
import sys
from pathlib import Path, PurePosixPath


def _safe_asset(root: Path, base: Path, reference: str) -> Path:
    candidate = (base / reference).resolve(strict=True)
    try:
        relative = candidate.relative_to(root.resolve(strict=True))
    except ValueError as exc:
        raise ValueError(f"asset path escapes the source root: {reference}") from exc
    if not candidate.is_file():
        raise ValueError(f"asset is not a regular file: {reference}")
    return candidate


def collect_assets(root: Path, scene: Path) -> tuple[str, list[Path]]:
    root = root.resolve(strict=True)
    scene = scene.resolve(strict=True)
    try:
        scene_rel = scene.relative_to(root)
    except ValueError as exc:
        raise ValueError("scene must be inside the source asset root") from exc
    data = json.loads(scene.read_text(encoding="utf-8"))
    pending: list[Path] = [scene]
    for group in ("architecture", "objects", "animated"):
        for instance in data.get(group, []):
            if instance.get("model"):
                pending.append(_safe_asset(root, scene.parent, instance["model"]))
            material = instance.get("material", {})
            if isinstance(material, dict) and material.get("texture"):
                pending.append(_safe_asset(root, scene.parent, material["texture"]))

    seen: set[Path] = set()
    asset_cursor = 0
    while asset_cursor < len(pending):
        asset = pending[asset_cursor]
        asset_cursor += 1
        if asset in seen:
            continue
        seen.add(asset)
        if asset.suffix.lower() == ".obj":
            for raw in asset.read_text(encoding="utf-8", errors="replace").splitlines():
                line = raw.strip()
                if line.lower().startswith("mtllib "):
                    pending.append(_safe_asset(root, asset.parent, line.split(None, 1)[1]))
        elif asset.suffix.lower() == ".mtl":
            map_directives = {"map_kd", "map_ka", "map_ks", "map_ns", "map_d", "map_bump", "bump", "disp", "decal", "norm"}
            for raw in asset.read_text(encoding="utf-8", errors="replace").splitlines():
                parts = raw.strip().split(None, 1)
                if len(parts) < 2 or parts[0].lower() not in map_directives:
                    continue
                remainder = parts[1].strip()
                tokens = shlex.split(remainder)
                option_cursor = 0
                option_arity = {"-bm": 1, "-boost": 1, "-texres": 1, "-clamp": 1, "-blendu": 1,
                                "-blendv": 1, "-cc": 1, "-imfchan": 1, "-type": 1, "-mm": 2}
                while option_cursor < len(tokens) and tokens[option_cursor].startswith("-"):
                    option = tokens[option_cursor].lower()
                    if option in {"-o", "-s", "-t"}:
                        option_cursor += 1
                        consumed = 0
                        while option_cursor < len(tokens) and consumed < 3:
                            try:
                                float(tokens[option_cursor])
                            except ValueError:
                                break
                            option_cursor += 1
                            consumed += 1
                    elif option in option_arity:
                        option_cursor += 1 + option_arity[option]
                    else:
                        raise ValueError(f"unsupported MTL map option {tokens[option_cursor]} in {asset}")
                filename = " ".join(tokens[option_cursor:])
                if not filename:
                    raise ValueError(f"MTL map has no filename: {asset}")
                pending.append(_safe_asset(root, asset.parent, filename))

    # Hiriti audio and subtitles are loaded by path at runtime (not referenced from the scene JSON).
    for runtime_dir in ("audio/hirity", "subtitles"):
        base = root / runtime_dir
        if base.is_dir():
            for extra in sorted(base.rglob("*")):
                # Android's asset packager drops dot-files (e.g. .gitkeep placeholders), so never index them.
                if extra.is_file() and not extra.name.startswith("."):
                    seen.add(extra.resolve(strict=True))

    # Desktop GLSL shared with the Quest GLES renderer (compiled there through a GLES preamble).
    for shader_name in ("phong_shdrML.vert", "phong_shdrML.frag"):
        shader = root / "shaders" / shader_name
        if shader.is_file():
            seen.add(shader.resolve(strict=True))

    return PurePosixPath(*scene_rel.parts).as_posix(), sorted(seen, key=lambda path: path.relative_to(root).as_posix().casefold())


LOCAL_FACES_DIR = "models/hirity-local"


def collect_local_hirity_faces(faces_dir: Path) -> list[Path]:
    """Files of the opt-in, licence-pending Hirity face set (face_NN.obj/.mtl and the PNGs they reference)."""
    faces_dir = faces_dir.resolve(strict=True)
    files: list[Path] = []
    for index in range(13):
        obj = faces_dir / f"face_{index:02d}.obj"
        if not obj.is_file():
            raise ValueError(f"local Hirity face set is incomplete: {obj.name} is missing")
        files.append(obj)
        mtl = faces_dir / f"face_{index:02d}.mtl"
        if not mtl.is_file():
            raise ValueError(f"local Hirity face set is incomplete: {mtl.name} is missing")
        files.append(mtl)
        for raw in mtl.read_text(encoding="utf-8", errors="replace").splitlines():
            parts = raw.strip().split(None, 1)
            if len(parts) == 2 and parts[0].lower() == "map_kd":
                texture = faces_dir / parts[1].strip()
                if not texture.is_file():
                    raise ValueError(f"local Hirity face texture is missing: {parts[1].strip()}")
                files.append(texture)
    return sorted(set(files))


def package(root: Path, scene: Path, output: Path, local_hirity_faces: Path | None = None) -> dict:
    root = root.resolve(strict=True)
    scene_path, assets = collect_assets(root, scene)
    extra = collect_local_hirity_faces(local_hirity_faces) if local_hirity_faces else []
    entries = []
    bundle_hash = hashlib.sha256()
    quest_root = output / "quest"
    files_root = quest_root / "assets"
    if files_root.exists():
        shutil.rmtree(files_root)
    files_root.mkdir(parents=True, exist_ok=True)
    for source, relative_override in [(a, None) for a in assets] + [(f, f"{LOCAL_FACES_DIR}/{f.name}") for f in extra]:
        relative = relative_override or source.relative_to(root).as_posix()
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        size = source.stat().st_size
        entries.append({"path": relative, "size": size, "sha256": digest})
        bundle_hash.update(relative.encode("utf-8"))
        bundle_hash.update(b"\0")
        bundle_hash.update(digest.encode("ascii"))
        destination = files_root.joinpath(*PurePosixPath(relative).parts)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
    index = {
        "schema": 1,
        "scene": scene_path,
        "bundleSha256": bundle_hash.hexdigest(),
        "assets": entries,
    }
    if extra:
        # Marks a local test bundle: it must never be distributed (third-party licence pending).
        index["localOnlyHirityFaces"] = True
    index_path = output / "quest" / "asset-index.json"
    index_path.parent.mkdir(parents=True, exist_ok=True)
    index_path.write_text(json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return {"count": len(entries), "bytes": sum(entry["size"] for entry in entries), "bundleSha256": index["bundleSha256"], "scene": scene_path}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asset-root", type=Path, default=Path("assets"))
    parser.add_argument("--scene", type=Path, default=Path("assets/scenes/aula_informatica_calibrada.json"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--local-hirity-faces", type=Path,
                        default=Path(os.environ["ENTORNVGI_HIRITY_LOCAL_FACES"]) if os.environ.get("ENTORNVGI_HIRITY_LOCAL_FACES") else None,
                        help="Opt-in: include the local Hirity face set (see tools/setup_hirity_faces.py). Local test bundles only.")
    args = parser.parse_args()
    try:
        result = package(args.asset_root, args.scene, args.output, args.local_hirity_faces)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"Quest asset packaging failed: {exc}", file=sys.stderr)
        return 1
    if args.local_hirity_faces:
        print("WARNING: LOCAL TEST BUNDLE with licence-pending Hirity faces: do not distribute this APK.")
    print(f"Packaged {result['count']} files ({result['bytes']} bytes), scene={result['scene']}, bundle SHA-256={result['bundleSha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
