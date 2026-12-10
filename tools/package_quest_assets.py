#!/usr/bin/env python3
"""Build a deterministic, scene-scoped Android asset bundle without editing source assets."""

from __future__ import annotations

import argparse
import hashlib
import json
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
            if isinstance(material, dict):
                # SceneLoader requires both diffuse and normal map paths on Android.
                for key in ("texture", "normalTexture"):
                    if material.get(key):
                        pending.append(_safe_asset(root, scene.parent, material[key]))

    if any(instance.get("id") == "hiriti" for instance in data.get("objects", [])):
        for index in range(13):
            pending.append(_safe_asset(root, root, f"models/hirity/face_{index:02d}.obj"))
        attribution = root / "models/hirity/ATTRIBUTION.txt"
        if attribution.is_file():
            pending.append(attribution.resolve())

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

    # Runtime audio and subtitles are loaded by path, not referenced from the scene JSON.
    for footstep in sorted((root / "audio").glob("paso_*.wav")):
        if footstep.is_file():
            seen.add(footstep.resolve(strict=True))
    for runtime_dir in ("audio/hirity", "audio/sfx", "audio/sanity", "subtitles"):
        base = root / runtime_dir
        if base.is_dir():
            for extra in sorted(base.rglob("*")):
                # Android's asset packager drops dot-files (e.g. .gitkeep placeholders), so never index them.
                if extra.is_file() and not extra.name.startswith("."):
                    seen.add(extra.resolve(strict=True))

    # Carry the actual desktop mixer selection, not just filenames matching a fixed glob.
    # User-selected recordings can live in any subdirectory of assets/audio.
    audio_root = root / "audio"
    mix = audio_root / "editor_mix.json"
    if mix.is_file():
        seen.add(_safe_asset(root, audio_root, "editor_mix.json"))
        settings = json.loads(mix.read_text(encoding="utf-8"))
        if not isinstance(settings, dict):
            raise ValueError("audio/editor_mix.json must be an object")
        footsteps = settings.get("footsteps", [])
        if "footsteps" in settings and (not isinstance(footsteps, list) or len(footsteps) != 3):
            raise ValueError("audio/editor_mix.json: footsteps must contain three paths")
        refs = list(footsteps)
        refs.extend(settings[key] for key in ("wind", "door_open", "door_close") if key in settings)
        if settings.get("music", "") != "":
            refs.append(settings["music"])
        for ref in refs:
            if (not isinstance(ref, str) or not ref or "\\" in ref or
                    PurePosixPath(ref).is_absolute() or ":" in ref or
                    any(part in ("", ".", "..") or part.startswith(".") for part in ref.split("/"))):
                raise ValueError(f"unsafe audio reference in editor_mix.json: {ref!r}")
            chosen = _safe_asset(root, audio_root, ref)
            if chosen.relative_to(audio_root.resolve()).as_posix() != ref:
                raise ValueError(f"audio reference changes path during resolution: {ref}")
            seen.add(chosen)

    # Desktop GLSL shared with the Quest GLES renderer (compiled there through a GLES preamble).
    for shader_name in ("phong_shdrML.vert", "phong_shdrML.frag"):
        shader = root / "shaders" / shader_name
        if shader.is_file():
            seen.add(shader.resolve(strict=True))

    return PurePosixPath(*scene_rel.parts).as_posix(), sorted(seen, key=lambda path: path.relative_to(root).as_posix().casefold())


_OVERLAY_EXTS = {".png", ".jpg", ".jpeg"}


def package(root: Path, scene: Path, output: Path, texture_overlay: Path | None = None) -> dict:
    """Empaqueta el bundle. `texture_overlay` (opcional, solo imagenes) sustituye los bytes de las texturas
    que existan con la misma ruta relativa (salida de tools/texture_optimize.py). Sin overlay el
    resultado es identico al historico."""
    root = root.resolve(strict=True)
    overlay_root = texture_overlay.resolve(strict=True) if texture_overlay is not None else None
    scene_path, assets = collect_assets(root, scene)
    entries = []
    bundle_hash = hashlib.sha256()
    quest_root = output / "quest"
    files_root = quest_root / "assets"
    if files_root.exists():
        shutil.rmtree(files_root)
    files_root.mkdir(parents=True, exist_ok=True)
    for source in assets:
        relative = source.relative_to(root).as_posix()
        if overlay_root is not None and source.suffix.lower() in _OVERLAY_EXTS:
            replacement = overlay_root.joinpath(*PurePosixPath(relative).parts)
            if replacement.is_file():
                source = replacement  # el indice y el hash del bundle usan los bytes sustituidos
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
    index_path = output / "quest" / "asset-index.json"
    index_path.parent.mkdir(parents=True, exist_ok=True)
    index_path.write_text(json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return {"count": len(entries), "bytes": sum(entry["size"] for entry in entries), "bundleSha256": index["bundleSha256"], "scene": scene_path}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asset-root", type=Path, default=Path("assets"))
    parser.add_argument("--scene", type=Path, default=Path("assets/scenes/aula_informatica_calibrada.json"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--texture-overlay", type=Path, default=None,
                        help="carpeta opcional con texturas optimizadas (tools/texture_optimize.py); por defecto no se usa")
    args = parser.parse_args()
    try:
        result = package(args.asset_root, args.scene, args.output, args.texture_overlay)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"Quest asset packaging failed: {exc}", file=sys.stderr)
        return 1
    print(f"Packaged {result['count']} files ({result['bytes']} bytes), scene={result['scene']}, bundle SHA-256={result['bundleSha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
