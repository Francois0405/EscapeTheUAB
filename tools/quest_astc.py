#!/usr/bin/env python3
"""Genera sidecars KTX2 ASTC (<imagen>.ktx2) para el cliente Quest.

Uso tipico (no se ejecuta automaticamente en la compilacion de escritorio):

  python tools/quest_astc.py [--assets assets] [--textures build/textures-optimized] [--out build/textures-astc]

- Albedo -> ASTC 6x6 sRGB; normales -> ASTC 4x4 lineal (docs/texture-optimization/FORMATS.md).
- Solo se procesan las texturas de la escena Quest que la politica de tools/texture_policy.json declara elegibles
  (misma denegacion por defecto que el optimizador): fotos, pistas, UI, rostros y skybox no se comprimen.
- Codificador: Khronos `toktx` (>= 4.3, con soporte `--encode astc`). Se busca con --toktx, ESCAPETHEUAB_TOKTX o el PATH.
  Si no existe se informa y se termina sin error (el runtime cae a las imagenes originales); --require-tool lo
  convierte en error.
- Incremental por hash: se salta lo que ya esta generado con la misma fuente, ajustes y version del codificador.
- Escribe <out>/astc-manifest.json (determinista, ordenado, sin marcas de tiempo).
"""

from __future__ import annotations

import argparse
import fnmatch
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path, PurePosixPath

try:
    from .quest_ktx2 import Ktx2Error, parse_ktx2
except ImportError:  # ejecutado como script
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from quest_ktx2 import Ktx2Error, parse_ktx2

ROOT = Path(__file__).resolve().parents[1]
GENERATOR_VERSION = 1
IMAGE_EXTS = {".png", ".jpg", ".jpeg"}
NORMAL_NAME = re.compile(r"(^|[^a-z])(normal|normals|nrm|nor|norm)([^a-z]|$)", re.IGNORECASE)
DEFAULT_ELIGIBLE = ["textures/materials/**", "models/escape_pack/**"]
MANIFEST_NAME = "astc-manifest.json"


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def glob_match(path: str, pattern: str) -> bool:
    """`**` cruza directorios; `*` no. Sin dependencias del optimizador de otra rama."""
    regex = re.escape(pattern).replace(r"\*\*/", "(?:.*/)?").replace(r"\*\*", ".*").replace(r"\*", "[^/]*")
    return re.fullmatch(regex, path) is not None


def load_policy_globs(policy_path: Path) -> tuple[list[str], list[str]]:
    if not policy_path.is_file():
        return list(DEFAULT_ELIGIBLE), []
    data = json.loads(policy_path.read_text(encoding="utf-8"))
    protected = [item["glob"] if isinstance(item, dict) else item for item in data.get("protected_globs", [])]
    return list(data.get("eligible_globs", DEFAULT_ELIGIBLE)), protected


def scene_normal_paths(root: Path, scene: Path) -> set[str]:
    """Rutas (relativas a assets/) referenciadas como normalTexture en la escena."""
    data = json.loads(scene.read_text(encoding="utf-8"))
    found: set[str] = set()
    for group in ("architecture", "objects", "animated"):
        for instance in data.get(group, []):
            material = instance.get("material", {})
            if isinstance(material, dict) and material.get("normalTexture"):
                candidate = (scene.parent / material["normalTexture"]).resolve()
                try:
                    found.add(candidate.relative_to(root.resolve()).as_posix())
                except ValueError:
                    pass
    return found


def classify(relative: str, normals: set[str]) -> dict:
    is_normal = relative in normals or bool(NORMAL_NAME.search(PurePosixPath(relative).stem))
    if is_normal:
        return {"role": "normal", "block": "4x4", "colorspace": "linear"}
    return {"role": "albedo", "block": "6x6", "colorspace": "srgb"}


def select_textures(root: Path, scene: Path, policy_path: Path) -> list[str]:
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from package_quest_assets import collect_assets
    _, assets = collect_assets(root, scene)
    eligible, protected = load_policy_globs(policy_path)
    chosen = []
    for asset in assets:
        relative = asset.relative_to(root.resolve()).as_posix()
        if asset.suffix.lower() not in IMAGE_EXTS:
            continue
        if any(glob_match(relative, pattern) for pattern in protected):
            continue
        if any(glob_match(relative, pattern) for pattern in eligible):
            chosen.append(relative)
    return sorted(chosen, key=str.casefold)


def find_toktx(explicit: str | None) -> str | None:
    candidate = explicit or os.environ.get("ESCAPETHEUAB_TOKTX")
    if candidate:
        return candidate if Path(candidate).is_file() or shutil.which(candidate) else None
    return shutil.which("toktx")


def tool_version(toktx: str) -> str:
    try:
        result = subprocess.run([toktx, "--version"], capture_output=True, text=True, timeout=30)
        return (result.stdout or result.stderr).strip().splitlines()[0] if (result.stdout or result.stderr).strip() else "unknown"
    except (OSError, subprocess.SubprocessError):
        return "unknown"


def toktx_command(toktx: str, source: Path, output: Path, spec: dict, quality: str) -> list[str]:
    # toktx incluye su propio astcenc. Sin --lower_left_maps_to_s0t0: la primera fila del PNG/JPEG es la primera
    # que se sube, igual que stbi_load + glTexImage2D en la ruta actual.
    return [toktx, "--t2", "--encode", "astc", "--astc_blk_d", spec["block"], "--astc_mode", "ldr",
            "--astc_quality", quality, "--genmipmap", "--assign_oetf", spec["colorspace"],
            "--assign_primaries", "bt709" if spec["colorspace"] == "srgb" else "none", str(output), str(source)]


def settings_hash(version: str, quality: str, specs: dict) -> str:
    blob = json.dumps({"gen": GENERATOR_VERSION, "tool": version, "quality": quality, "specs": specs}, sort_keys=True)
    return hashlib.sha256(blob.encode()).hexdigest()


def encode_all(root: Path, textures: Path | None, out: Path, relatives: list[str], normals: set[str],
               toktx: str, version: str, quality: str, runner=subprocess.run, dry_run: bool = False) -> dict:
    """Genera los sidecars. `runner` es inyectable en pruebas. Devuelve el manifiesto."""
    manifest_path = out / MANIFEST_NAME
    previous = {}
    if manifest_path.is_file():
        try:
            previous = {e["path"]: e for e in json.loads(manifest_path.read_text(encoding="utf-8"))["entries"]}
        except (ValueError, KeyError):
            previous = {}
    entries, counts = [], {"encoded": 0, "cached": 0}
    for relative in relatives:
        original = root / relative
        source = original
        if textures is not None and (textures / relative).is_file():
            source = textures / relative  # textura optimizada por tools/texture_optimize.py
        spec = classify(relative, normals)
        source_hash = sha256_file(source)
        settings = settings_hash(version, quality, spec)
        sidecar = out / (relative + ".ktx2")
        cached = previous.get(relative)
        if (cached and cached.get("sourceSha256") == source_hash and cached.get("settingsSha256") == settings
                and sidecar.is_file() and sha256_file(sidecar) == cached.get("sha256")):
            entries.append(cached)
            counts["cached"] += 1
            continue
        if dry_run:
            continue
        sidecar.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory() as temp:
            temp_out = Path(temp) / "out.ktx2"
            result = runner(toktx_command(toktx, source, temp_out, spec, quality), capture_output=True, text=True)
            if result.returncode != 0 or not temp_out.is_file():
                raise RuntimeError(f"toktx fallo para {relative}: {(result.stderr or result.stdout or '').strip()}")
            data = temp_out.read_bytes()
        info = parse_ktx2(data)  # rechaza un fichero que el runtime no aceptaria
        if info["srgb"] != (spec["colorspace"] == "srgb") or info["block"] != tuple(int(v) for v in spec["block"].split("x")):
            raise Ktx2Error(f"{relative}: el sidecar no tiene el formato pedido ({spec})")
        sidecar.write_bytes(data)
        entries.append({"path": relative, "sidecar": relative + ".ktx2", "role": spec["role"], "block": spec["block"],
                        "colorspace": spec["colorspace"], "width": info["width"], "height": info["height"],
                        "levels": len(info["levels"]), "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
                        "sourceSha256": source_hash, "settingsSha256": settings,
                        "source": "optimized" if source is not original else "original"})
        counts["encoded"] += 1
    entries.sort(key=lambda e: e["path"].casefold())
    manifest = {"schema": 1, "generator": GENERATOR_VERSION, "encoder": version, "quality": quality,
                "counts": counts, "entries": entries}
    if not dry_run:
        wanted = {out / e["sidecar"] for e in entries}
        for stale in out.rglob("*.ktx2"):
            if stale not in wanted:
                stale.unlink()
        out.mkdir(parents=True, exist_ok=True)
        manifest_path.write_text(json.dumps(manifest, indent=1, sort_keys=True) + "\n", encoding="utf-8", newline="\n")
    return manifest


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--assets", type=Path, default=ROOT / "assets")
    ap.add_argument("--scene", type=Path, default=None, help="escena Quest (por defecto aula_informatica_calibrada.json)")
    ap.add_argument("--textures", type=Path, default=None, help="superposicion de texturas optimizadas (tools/texture_optimize.py)")
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "textures-astc")
    ap.add_argument("--policy", type=Path, default=ROOT / "tools" / "texture_policy.json")
    ap.add_argument("--toktx", help="ruta de toktx (o ESCAPETHEUAB_TOKTX / PATH)")
    ap.add_argument("--quality", default="medium", choices=["fastest", "fast", "medium", "thorough", "exhaustive"])
    ap.add_argument("--require-tool", action="store_true", help="error si no hay toktx")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args(argv)
    root = args.assets.resolve(strict=True)
    scene = (args.scene or root / "scenes" / "aula_informatica_calibrada.json").resolve(strict=True)
    relatives = select_textures(root, scene, args.policy)
    toktx = find_toktx(args.toktx)
    if toktx is None:
        print("quest_astc: no se encontro `toktx` (Khronos KTX-Software >= 4.3). No se generan sidecars ASTC; "
              "el cliente Quest usara las imagenes originales/optimizadas. Instalalo tu mismo y usa --toktx o "
              "ESCAPETHEUAB_TOKTX.", file=sys.stderr)
        return 2 if args.require_tool else 0
    try:
        manifest = encode_all(root, args.textures, args.out, relatives, scene_normal_paths(root, scene), toktx,
                              tool_version(toktx), args.quality, dry_run=args.dry_run)
    except (RuntimeError, Ktx2Error, OSError) as error:
        print(f"quest_astc: error: {error}", file=sys.stderr)
        return 1
    print(f"quest_astc: {len(manifest['entries'])} sidecars ({manifest['counts']}) en {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
