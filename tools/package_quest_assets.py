#!/usr/bin/env python3
"""Build a deterministic, scene-scoped Android asset bundle without editing source assets."""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import shlex
import subprocess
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

    # QuestSceneRenderer loads these world decals by path at runtime. They are
    # deliberately not scene materials, so scene-reference collection alone
    # would silently omit them from the APK.
    navigation_textures = root / "textures" / "navigation"
    if navigation_textures.is_dir():
        for index in range(1, 5):
            pending.append(_safe_asset(root, root,
                f"textures/navigation/blood_arrow_{index:02d}.png"))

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

    # Rejilla de visibilidad horneada (generada por LightVisBake; opcional: sin ella Quest hornea en segundo plano).
    for grid in sorted((root / "lightvis").glob("lightvis_*.bin")):
        if grid.is_file():
            seen.add(grid.resolve(strict=True))

    # Runtime audio, subtitles and the HIRITY_CORRUPTION_V9 roots/mask are loaded by path, not referenced from the scene JSON.
    for footstep in sorted((root / "audio").glob("paso_*.wav")):
        if footstep.is_file():
            seen.add(footstep.resolve(strict=True))
    for runtime_dir in ("audio/hirity", "audio/sfx", "audio/sanity", "subtitles", "models/hirity_core/infection"):
        base = root / runtime_dir
        if base.is_dir():
            for extra in sorted(base.rglob("*")):
                # Android's asset packager drops dot-files (e.g. .gitkeep placeholders), so never index them.
                # Hiro's WAV folder is archival source material. Runtime dialogue uses
                # the converted Ogg files, so never ship both copies in the APK.
                if "AudiosNuevosHirity" in extra.parts:
                    continue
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
        # Optional channels: an empty string means "not assigned".
        refs.extend(settings[key] for key in ("music", "music_start", "music_middle", "music_end",
                                              "chemical_bottle_pickup", "glassware_pickup")
                    if settings.get(key, "") != "")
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
MANIFEST_NAME = "packaging-manifest.json"


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _load_astc_manifest(astc_dir: Path | None) -> dict[str, dict]:
    if astc_dir is None:
        return {}
    manifest = astc_dir / "astc-manifest.json"
    if not manifest.is_file():
        return {}
    return {e["path"]: e for e in json.loads(manifest.read_text(encoding="utf-8")).get("entries", [])}


def package(root: Path, scene: Path, output: Path, texture_overlay: Path | None = None,
            astc_dir: Path | None = None, manifest_out: Path | None = None, warn=None) -> dict:
    """Empaqueta el bundle. `texture_overlay` (opcional, solo imagenes) sustituye los bytes de las texturas
    que existan con la misma ruta relativa (salida de tools/texture_optimize.py). `astc_dir` (opcional) aporta
    sidecars `<imagen>.ktx2` generados por tools/quest_astc.py; solo se incluyen si el hash de su fuente coincide
    con la textura empaquetada (un sidecar obsoleto se descarta con aviso). Sin ambos, el resultado es el historico.
    `manifest_out` recibe el manifiesto de empaquetado (kind por fichero) que usa tools/quest.py verify_apk."""
    warn = warn or (lambda message: print(f"warning: {message}", file=sys.stderr))
    root = root.resolve(strict=True)
    overlay_root = texture_overlay.resolve(strict=True) if texture_overlay is not None else None
    astc_root = astc_dir.resolve() if astc_dir is not None and astc_dir.is_dir() else None
    astc_entries = _load_astc_manifest(astc_root)
    scene_path, assets = collect_assets(root, scene)
    entries = []
    quest_root = output / "quest"
    files_root = quest_root / "assets"
    if files_root.exists():
        shutil.rmtree(files_root)
    files_root.mkdir(parents=True, exist_ok=True)

    def add(relative: str, source: Path, kind: str, source_sha: str | None = None) -> str:
        digest = _sha256(source)
        entry = {"path": relative, "size": source.stat().st_size, "sha256": digest, "kind": kind}
        if source_sha is not None:
            entry["sourceSha256"] = source_sha
        entries.append(entry)
        destination = files_root.joinpath(*PurePosixPath(relative).parts)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
        return digest

    sidecars: list[tuple[str, Path, str]] = []
    for source in assets:
        relative = source.relative_to(root).as_posix()
        kind, source_sha = "original", None
        if overlay_root is not None and source.suffix.lower() in _OVERLAY_EXTS:
            replacement = overlay_root.joinpath(*PurePosixPath(relative).parts)
            if replacement.is_file():
                source_sha = _sha256(source)  # hash del original, para detectar un optimizado obsoleto
                source, kind = replacement, "optimized"  # el indice y el hash del bundle usan los bytes sustituidos
        digest = add(relative, source, kind, source_sha)
        if astc_root is not None and source.suffix.lower() in _OVERLAY_EXTS:
            sidecar = astc_root.joinpath(*PurePosixPath(relative + ".ktx2").parts)
            record = astc_entries.get(relative)
            if sidecar.is_file():
                if record and record.get("sourceSha256") == digest and record.get("sha256") == _sha256(sidecar):
                    sidecars.append((relative + ".ktx2", sidecar, digest))
                else:
                    warn(f"ASTC sidecar ignored (stale or not in astc-manifest.json): {relative}.ktx2")
    for relative, sidecar, companion_sha in sidecars:
        add(relative, sidecar, "astc-sidecar", companion_sha)
    entries.sort(key=lambda entry: entry["path"].casefold())
    bundle_hash = hashlib.sha256()
    for entry in entries:
        bundle_hash.update(entry["path"].encode("utf-8"))
        bundle_hash.update(b"\0")
        bundle_hash.update(entry["sha256"].encode("ascii"))
    index = {
        "schema": 1,
        "scene": scene_path,
        "bundleSha256": bundle_hash.hexdigest(),
        "assets": entries,
    }
    index_path = output / "quest" / "asset-index.json"
    index_path.parent.mkdir(parents=True, exist_ok=True)
    index_path.write_text(json.dumps(index, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if manifest_out is not None:
        manifest_out.parent.mkdir(parents=True, exist_ok=True)
        mode = "originals" if all(e["kind"] == "original" for e in entries) else "derived"
        manifest_out.write_text(json.dumps({"schema": 1, "mode": mode, "scene": scene_path,
                                            "bundleSha256": index["bundleSha256"], "assets": entries},
                                           ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return {"count": len(entries), "bytes": sum(entry["size"] for entry in entries), "bundleSha256": index["bundleSha256"], "scene": scene_path}


def build_optimized_overlay(root: Path, work_dir: Path, optimizer: Path | None = None, runner=None, warn=None,
                            profile: str = "conservative") -> Path | None:
    """Ejecuta tools/texture_optimize.py (otra rama/worker) si existe y devuelve la carpeta superpuesta,
    o None (con aviso) para empaquetar los originales."""
    warn = warn or (lambda message: print(f"warning: {message}", file=sys.stderr))
    runner = runner or subprocess.run
    optimizer = optimizer or Path(__file__).resolve().parent / "texture_optimize.py"
    if not optimizer.is_file():
        warn(f"{optimizer.name} not found: packaging ORIGINAL textures (no optimized overlay)")
        return None
    out = work_dir / "textures-optimized"
    result = runner([sys.executable, "-I", str(optimizer), "--assets", str(root), "--out", str(out),
                     "--profile", profile],
                    capture_output=True, text=True)
    if result.returncode != 0 or not out.is_dir():
        detail = ((result.stderr or result.stdout or "").strip().splitlines() or ["no output"])[-1]
        warn(f"texture optimizer failed ({detail}): packaging ORIGINAL textures")
        return None
    return out


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--asset-root", type=Path, default=Path("assets"))
    parser.add_argument("--scene", type=Path, default=Path("assets/scenes/aula_informatica_calibrada.json"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--texture-profile", choices=("conservative", "ps1", "off"), default="conservative",
                        help="perfil de texturas para el paquete (por defecto conservative)")
    parser.add_argument("--originals-only", action="store_true",
                        help="empaqueta solo los originales (sin texturas optimizadas ni sidecars ASTC)")
    parser.add_argument("--texture-overlay", type=Path, default=None,
                        help="carpeta con texturas optimizadas; por defecto se genera con tools/texture_optimize.py")
    parser.add_argument("--astc-sidecars", type=Path, default=None,
                        help="carpeta de tools/quest_astc.py (por defecto <repo>/build/textures-astc si existe)")
    parser.add_argument("--no-astc-sidecars", action="store_true", help="no incluir sidecars .ktx2")
    parser.add_argument("--work-dir", type=Path, default=None,
                        help="carpeta de trabajo fuera de los assets del APK (por defecto <output>/../questPackaging)")
    parser.add_argument("--manifest-out", type=Path, default=None,
                        help="manifiesto de empaquetado para verify_apk (por defecto <work-dir>/packaging-manifest.json)")
    args = parser.parse_args()
    try:
        work_dir = args.work_dir or args.output.parent / "questPackaging"
        manifest_out = args.manifest_out or work_dir / MANIFEST_NAME
        overlay = None
        astc_dir = None
        if args.originals_only:
            print("Packaging ORIGINAL textures only (--originals-only)")
        else:
            overlay = args.texture_overlay or build_optimized_overlay(args.asset_root, work_dir, profile=args.texture_profile)
            if not args.no_astc_sidecars:
                astc_dir = args.astc_sidecars or Path(__file__).resolve().parents[1] / "build" / "textures-astc"
        result = package(args.asset_root, args.scene, args.output, overlay, astc_dir, manifest_out)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"Quest asset packaging failed: {exc}", file=sys.stderr)
        return 1
    print(f"Packaged {result['count']} files ({result['bytes']} bytes), scene={result['scene']}, bundle SHA-256={result['bundleSha256']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
