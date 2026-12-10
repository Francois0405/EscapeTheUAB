#!/usr/bin/env python3
"""Generador reproducible de texturas optimizadas (nunca toca los originales).

Escribe copias reducidas en una carpeta aparte (por defecto build/textures-optimized) con las
mismas rutas relativas a assets/ y un manifiesto JSON determinista. Solo se escriben los ficheros
que la politica decide reducir; el resto se queda en el original (la carpeta es una superposicion).

  python -I tools/texture_optimize.py --dry-run
  python -I tools/texture_optimize.py [--assets assets] [--out build/textures-optimized] [--profile conservative|ps1|off]
                                      [--policy tools/texture_policy.json] [--copy-unchanged]
                                      [--manifest <fichero>] [--runtime-dir <bin/assets>] [--soft]

CLI estable para el empaquetado Android:
  python tools/texture_optimize.py --assets <dir> --out <dir> --profile <nombre> --manifest <fichero>

Ver docs/texture-optimization/POLICY.md. No hay validacion visual: la compara una persona.
"""

from __future__ import annotations

import argparse
import fnmatch
import hashlib
import importlib.util
import json
import re
import shutil
import sys
from pathlib import Path, PurePosixPath

import numpy as np
import PIL
from PIL import Image

GENERATOR_VERSION = "2"
TOOL_VERSION = "2.0.0"
DEFAULT_PROFILE = "conservative"
QUEST_CAP = 2048  # kMaxTextureSize en QuestSceneRenderer.cpp (decodifica y reduce con filtro de caja)


def _load_audit():
    spec = importlib.util.spec_from_file_location("texture_audit", Path(__file__).resolve().with_name("texture_audit.py"))
    mod = importlib.util.module_from_spec(spec)
    sys.modules["texture_audit"] = mod
    spec.loader.exec_module(mod)
    return mod


def glob_match(pattern: str, path: str) -> bool:
    # fnmatch: '*' cruza '/', suficiente para "carpeta/**".
    pattern = pattern.replace("/**", "/*")
    return fnmatch.fnmatchcase(path.lower(), pattern.lower())


def name_probe(path: str) -> str:
    p = PurePosixPath(path.split("#")[0])
    parent = p.parent.name
    parent = "" if parent.lower() in {"textures", "materials", "models", "assets"} else parent
    return f"{parent}/{p.stem}"


def decide(path: str, e: dict, policy: dict) -> dict:
    """Devuelve {decision, reason, target, required_px}. decision: reduce | keep | protected | skipped."""
    out = {"decision": "protected", "reason": "", "target": None, "required_px": None, "risk": None}
    if e["virtual"]:
        out["reason"] = "imagen embebida en GLB: el contenedor no se reescribe en esta fase"
        return out
    if not e.get("ok"):
        out["reason"] = "imagen no decodificable por Pillow"
        return out
    for rule in policy["protected_globs"]:
        if glob_match(rule["glob"], path):
            out["reason"] = rule["reason"]
            return out
    probe = name_probe(path)
    for rule in policy["protected_name_patterns"]:
        # Limites de palabra por letras (los '_' y digitos separan): 'text' no casa con 'textures' ni 'map' con 'maple'.
        m = re.search(r"(?<![a-z])(?:" + rule["pattern"] + r")s?(?![a-z])", probe, re.IGNORECASE)
        if m:
            out["reason"] = f"nombre '{m.group(0)}': {rule['reason']}"
            return out
    if e["runtime_loaded"] not in policy.get("accept_runtime_loaded", ["si"]):
        out.update(decision="skipped", reason=f"carga no confirmada en runtime ({e['runtime_loaded']})")
        return out
    if e["mode"] not in policy["allowed_modes"]:
        out["reason"] = f"modo de imagen {e['mode']} no soportado de forma segura"
        return out
    roles = set(e["roles"])
    if len(roles) != 1 or next(iter(roles)) not in policy["eligible_roles"]:
        out["reason"] = f"rol no clasificable de forma segura ({e['role']})"
        return out
    if not any(glob_match(g, path) for g in policy["eligible_globs"]):
        out["reason"] = "fuera de las rutas elegibles: clasificacion no segura (denegar por defecto)"
        return out
    side = max(e["w"], e["h"])
    if side < policy["min_side_to_consider"]:
        out.update(decision="keep", reason=f"lado mayor {side} < {policy['min_side_to_consider']}: no se considera")
        return out
    targets = sorted(policy["targets"])
    cap = policy["cap_target"]
    density = policy["reference_texel_density_px_per_m"]
    m = e["max_m_per_uv"]
    if m is None:
        # Tamano visible desconocido: solo el tope de paridad con Quest (que ya lo aplica en el visor).
        if side > cap:
            out["risk"] = "desconocido: tamano visible no derivable"
            out.update(decision="reduce", target=cap, reason=f"tamano visible desconocido; tope de paridad con Quest ({cap} px)")
        else:
            out.update(decision="keep", reason="tamano visible desconocido: se conserva")
        return out
    required = int(np.ceil(m * density))
    out["required_px"] = required
    target = next((t for t in targets if t >= required), None)
    note = ""
    if target is None:
        target = cap
        note = f"; densidad pedida {required} px supera {targets[-1]}: se admite hasta el tope {cap}"
    if target >= side:
        out.update(decision="keep", reason=f"necesita ~{required} px (peor caso {m:g} m por unidad UV a {density} px/m); ya <= objetivo{note}")
        return out
    out["risk"] = "alto: objetivo inferior a la densidad pedida" if target < required else "bajo"
    out.update(decision="reduce", target=target,
               reason=f"peor caso {m:g} m por unidad UV a {density} px/m pide ~{required} px; objetivo {target}{note}")
    return out


def effective_policy(policy: dict, profile: str) -> dict:
    """Politica base (= perfil conservative) con las claves del perfil encima. Perfil desconocido: ValueError."""
    profiles = policy.get("profiles", {})
    if profile not in profiles:
        raise ValueError(f"perfil desconocido '{profile}' (disponibles: {', '.join(sorted(profiles))})")
    eff = {k: v for k, v in policy.items() if k != "profiles"}
    for k, v in profiles[profile].items():
        if not k.startswith("_"):
            eff[k] = v
    eff["profile"] = profile
    return eff


def inputs_digest(items) -> str:
    h = hashlib.sha256()
    for it in items:
        h.update(f"{it['path']}\0{it['original_sha256']}\n".encode())
    return h.hexdigest()


# ------------------------------------------------------------------ remuestreo
def _resize_channel(ch: np.ndarray, size) -> np.ndarray:
    im = Image.fromarray(ch.astype(np.float32), mode="F")
    return np.asarray(im.resize(size, Image.LANCZOS), dtype=np.float32)


def srgb_to_linear(x):
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(x):
    x = np.clip(x, 0.0, 1.0)
    return np.where(x <= 0.0031308, x * 12.92, 1.055 * np.power(x, 1 / 2.4) - 0.055)


def resample(img: Image.Image, size, role: str) -> Image.Image:
    mode = img.mode
    a = np.asarray(img, dtype=np.float32) / 255.0
    if a.ndim == 2:
        a = a[..., None]
    alpha = a[..., -1:] if mode in ("RGBA", "LA") else None
    color = a[..., :-1] if alpha is not None else a
    if role == "normal":
        vec = color * 2.0 - 1.0
        rs = np.stack([_resize_channel(vec[..., c], size) for c in range(vec.shape[-1])], -1)
        if rs.shape[-1] == 3:
            n = np.linalg.norm(rs, axis=-1, keepdims=True)
            rs = np.where(n > 1e-6, rs / np.maximum(n, 1e-6), np.array([0.0, 0.0, 1.0], dtype=np.float32))
        res = (rs + 1.0) * 0.5
    else:
        lin = srgb_to_linear(color)
        if alpha is not None:
            lin = lin * alpha  # alfa premultiplicado para no sangrar color de pixeles transparentes
        rs = np.stack([_resize_channel(lin[..., c], size) for c in range(lin.shape[-1])], -1)
        if alpha is not None:
            ra = _resize_channel(alpha[..., 0], size)[..., None]
            rs = np.where(ra > 1e-6, rs / np.maximum(ra, 1e-6), 0.0)
        res = linear_to_srgb(rs)
    if alpha is not None:
        ra = np.clip(_resize_channel(alpha[..., 0], size), 0, 1)[..., None]
        res = np.concatenate([np.clip(res, 0, 1), ra], -1)
    res = np.clip(np.rint(np.clip(res, 0, 1) * 255.0), 0, 255).astype(np.uint8)
    if res.shape[-1] == 1:
        res = res[..., 0]
    return Image.fromarray(res, mode=mode)


def encode(img: Image.Image, ext: str, role: str) -> bytes:
    import io
    buf = io.BytesIO()
    if ext in (".jpg", ".jpeg"):
        img.save(buf, "JPEG", quality=95, subsampling=0, optimize=True, progressive=False)
    elif ext == ".png":
        img.save(buf, "PNG", optimize=False, compress_level=9)
    else:
        raise ValueError(f"formato no soportado: {ext}")
    return buf.getvalue()


def new_size(w: int, h: int, target: int):
    s = target / max(w, h)
    return max(1, int(round(w * s))), max(1, int(round(h * s)))


def estimate_mips(w, h):
    tot = 0
    while True:
        tot += w * h * 4
        if w == 1 and h == 1:
            return tot
        w, h = max(1, w // 2), max(1, h // 2)


def quest_dims(w, h):
    while max(w, h) > QUEST_CAP:  # HalveTexture: (n+1)/2 aprox; la estimacion usa division entera
        w, h = max(1, w // 2), max(1, h // 2)
    return w, h


def run(assets: Path, out: Path, policy_path: Path, dry: bool, copy_unchanged: bool, profile: str = DEFAULT_PROFILE):
    if not assets.is_dir():
        raise FileNotFoundError(f"no existe la carpeta de assets: {assets}")
    audit = _load_audit()
    policy_bytes = policy_path.read_bytes()
    policy = effective_policy(json.loads(policy_bytes), profile)
    policy_hash = hashlib.sha256(json.dumps(policy, sort_keys=True).encode()).hexdigest()
    entries, _missing = audit.build_inventory(assets)

    prev = {}
    manifest_path = out / "manifest.json"
    if manifest_path.is_file() and not dry:
        try:
            prev = {m["path"]: m for m in json.loads(manifest_path.read_text(encoding="utf-8"))["entries"]}
        except (ValueError, KeyError):
            prev = {}

    items = []
    stats = {"processed": 0, "skipped_unchanged": 0}
    for path in sorted(entries, key=str.casefold):
        e = entries[path]
        if policy.get("enabled", True):
            d = decide(path, e, policy)
        else:
            d = {"decision": "keep", "reason": "perfil off: no se reduce nada", "target": None, "required_px": None, "risk": None}
        item = {
            "path": path, "decision": d["decision"], "reason": d["reason"],
            "original_sha256": e["sha256"], "original_bytes": e["bytes"],
            "original_size": [e.get("w"), e.get("h")], "role": e["role"],
            "runtime_loaded": e["runtime_loaded"], "class": e["class"], "in_main_scene": e["in_main_scene"],
            "required_px": d["required_px"], "visual_risk": d["risk"], "target_max_side": d["target"],
            "new_size": None, "output_sha256": None, "output_bytes": None,
            "decision_hash": hashlib.sha256(
                json.dumps([GENERATOR_VERSION, policy_hash, e["sha256"], d["decision"], d["target"], e.get("mode")]).encode()
            ).hexdigest(),
        }
        if d["decision"] == "reduce":
            w, h = e["w"], e["h"]
            nw, nh = new_size(w, h, d["target"])
            item["new_size"] = [nw, nh]
            ext = e["ext"]
            dest = out / path
            p = prev.get(path)
            if (p and p.get("decision_hash") == item["decision_hash"] and dest.is_file()
                    and hashlib.sha256(dest.read_bytes()).hexdigest() == p.get("output_sha256")):
                item["output_sha256"], item["output_bytes"] = p["output_sha256"], p["output_bytes"]
                stats["skipped_unchanged"] += 1
            else:
                # el calculo es necesario tambien en dry-run para estimar disco; se descarta si dry.
                img = Image.open(assets / path)
                img.load()
                role = "normal" if "normal" in e["roles"] else "albedo"
                blob = encode(resample(img, (nw, nh), role), ext, role)
                item["output_sha256"] = hashlib.sha256(blob).hexdigest()
                item["output_bytes"] = len(blob)
                stats["processed"] += 1
                if not dry:
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    dest.write_bytes(blob)
        elif copy_unchanged and not dry and not e["virtual"] and d["decision"] != "skipped":
            dest = out / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes((assets / path).read_bytes())
        items.append(item)

    # Salidas obsoletas: lo que ya no es "reduce" no debe quedar en la superposicion (el empaquetado Quest
    # sustituye por ruta). Con --copy-unchanged la carpeta es completa y se conserva.
    if not dry and not copy_unchanged and out.is_dir():
        keep = {out / it["path"] for it in items if it["decision"] == "reduce"} | {manifest_path}
        for f in sorted(out.rglob("*")):
            if f.is_file() and f not in keep:
                f.unlink()
        for d in sorted((x for x in out.rglob("*") if x.is_dir()), reverse=True):
            if not any(d.iterdir()):
                d.rmdir()

    # ---------------- totales
    def totals(filter_fn, quest=False):
        before_v = after_v = before_d = after_d = 0
        n = 0
        for it in items:
            if it["runtime_loaded"] != "si" or not filter_fn(it):
                continue
            w, h = it["original_size"]
            nw, nh = it["new_size"] or (w, h)
            if quest:
                w, h = quest_dims(w, h)
                nw, nh = quest_dims(nw, nh)
            before_v += estimate_mips(w, h)
            after_v += estimate_mips(nw, nh)
            before_d += it["original_bytes"]
            after_d += it["output_bytes"] if it["output_bytes"] else it["original_bytes"]
            n += 1 if it["new_size"] else 0
        return {"vram_before_bytes": before_v, "vram_after_bytes": after_v, "disk_before_bytes": before_d,
                "disk_after_bytes": after_d, "textures_reduced": n}

    summary = {
        "desktop_main_scene": totals(lambda it: it["in_main_scene"]),
        "desktop_all_loaded": totals(lambda it: True),
        "quest_main_scene_cap2048": totals(lambda it: it["in_main_scene"], quest=True),
        "quest_all_loaded_cap2048": totals(lambda it: True, quest=True),
    }
    counts = {}
    for it in items:
        counts[it["decision"]] = counts.get(it["decision"], 0) + 1
    manifest = {
        "generator_version": GENERATOR_VERSION,
        "tool_version": TOOL_VERSION,
        "profile": profile,
        "inputs_sha256": inputs_digest(items),
        "input_count": len(items),
        "policy_file": policy_path.as_posix() if not policy_path.is_absolute() else policy_path.name,
        "policy_sha256": policy_hash,
        "pillow": PIL.__version__, "numpy": np.__version__,
        "encoder": {"jpeg": "quality=95,subsampling=4:4:4,optimize", "png": "compress_level=9,optimize=false",
                    "resample": "LANCZOS en coma flotante; albedo en luz lineal con alfa premultiplicado; normales renormalizadas"},
        "counts": counts, "summary": summary, "entries": items,
    }
    text = json.dumps(manifest, indent=1, sort_keys=True, ensure_ascii=False) + "\n"
    if not dry:
        out.mkdir(parents=True, exist_ok=True)
        manifest_path.write_text(text, encoding="utf-8", newline="\n")
    return manifest, text, stats


def mb(n):
    return f"{n / 1048576:.1f}"


def report(manifest, stats, dry):
    lines = [f"Politica {manifest['policy_sha256'][:12]}  decisiones: {manifest['counts']}  "
             f"({'dry-run' if dry else 'escrito'}; recomputadas {stats['processed']}, sin cambios {stats['skipped_unchanged']})", ""]
    lines.append("| Conjunto | Reducidas | VRAM antes (MB) | VRAM despues (MB) | Ahorro VRAM (MB) | Disco antes (MB) | Disco despues (MB) |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|")
    for k, s in manifest["summary"].items():
        lines.append(f"| {k} | {s['textures_reduced']} | {mb(s['vram_before_bytes'])} | {mb(s['vram_after_bytes'])} | "
                     f"{mb(s['vram_before_bytes'] - s['vram_after_bytes'])} | {mb(s['disk_before_bytes'])} | {mb(s['disk_after_bytes'])} |")
    return "\n".join(lines)


def _sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def sync_runtime(assets: Path, out: Path, runtime: Path, manifest: dict) -> dict:
    """Deja la copia de ejecucion (bin/assets) con las texturas del manifiesto: la reducida donde corresponde y el
    original donde la copia difiera (p. ej. tras cambiar de perfil). Nunca escribe en assets/. Idempotente."""
    assets, runtime = assets.resolve(), runtime.resolve()
    if runtime == assets or assets in runtime.parents:
        raise ValueError("el destino no puede ser el arbol fuente assets/")
    n = {"applied": 0, "restored": 0, "unchanged": 0, "missing": 0}
    for it in manifest["entries"]:
        if "#" in it["path"]:
            continue
        dest = runtime / it["path"]
        if not dest.is_file():
            n["missing"] += 1   # lo crea el paso de copia normal; la proxima ejecucion lo ajusta
            continue
        if it["decision"] == "reduce" and it["output_sha256"]:
            want_src, want_sha, want_bytes, kind = out / it["path"], it["output_sha256"], it["output_bytes"], "applied"
        else:
            want_src, want_sha, want_bytes, kind = assets / it["path"], it["original_sha256"], it["original_bytes"], "restored"
        if dest.stat().st_size == want_bytes and _sha(dest) == want_sha:
            n["unchanged"] += 1
            continue
        shutil.copyfile(want_src, dest)
        n[kind] += 1
    return n


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--assets", default="assets")
    ap.add_argument("--out", default="build/textures-optimized")
    ap.add_argument("--policy", default=str(Path(__file__).resolve().with_name("texture_policy.json")))
    ap.add_argument("--profile", default=DEFAULT_PROFILE, help="conservative (por defecto), ps1 u off")
    ap.add_argument("--dry-run", action="store_true", help="calcula decisiones y estimaciones sin escribir nada")
    ap.add_argument("--copy-unchanged", action="store_true",
                    help="copia tambien las texturas sin cambios (carpeta autosuficiente en lugar de superposicion)")
    ap.add_argument("--manifest", "--manifest-copy", dest="manifest",
                    help="escribe ademas una copia del manifiesto en esta ruta")
    ap.add_argument("--runtime-dir", help="ademas, sincroniza esta copia de ejecucion (bin/assets) con el resultado")
    ap.add_argument("--soft", action="store_true",
                    help="paso de compilacion: ante cualquier error avisa y sale con 0 dejando los originales")
    args = ap.parse_args(argv)
    try:
        manifest, text, stats = run(Path(args.assets).resolve(), Path(args.out), Path(args.policy), args.dry_run,
                                    args.copy_unchanged, args.profile)
        if args.manifest:
            Path(args.manifest).parent.mkdir(parents=True, exist_ok=True)
            Path(args.manifest).write_text(text, encoding="utf-8", newline="\n")
        print(f"texture_optimize: perfil {args.profile}")
        print(report(manifest, stats, args.dry_run))
        if args.runtime_dir and not args.dry_run:
            res = sync_runtime(Path(args.assets), Path(args.out), Path(args.runtime_dir), manifest)
            print(f"texture_optimize: runtime {args.runtime_dir}: {res}")
    except Exception as exc:  # noqa: BLE001 - el paso de compilacion nunca debe romper la compilacion
        if not args.soft:
            raise
        print(f"texture_optimize: AVISO: {type(exc).__name__}: {exc}; se usan las texturas originales", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
