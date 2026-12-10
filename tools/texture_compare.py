#!/usr/bin/env python3
"""Compara objetivamente los perfiles de texturas y genera paneles para inspeccion humana (solo lectura de assets/).

  python -I tools/texture_compare.py [--assets assets] [--out build/texture-compare]

Para cada textura que el perfil `ps1` reduce, escribe <out>/<nombre>_compare.png (original | conservative | ps1,
vista completa y recortes con filtro nearest, que es lo que usa el preset PSX Classic) y un informe
<out>/metrics.md / metrics.json con PSNR/SSIM frente al resultado conservative (la referencia de 2048 remuestreada),
energia de alta frecuencia y densidad de texel estimada frente a la densidad de pantalla a la altura interna del juego.

Es una MEDICION, no una aprobacion visual: la decision es de una persona. Ver docs/texture-optimization/PS1_EVALUATION.md.
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
import texture_optimize as topt  # noqa: E402

# RetroSettings.h: PSX Classic = 360 p internos (oficial); 480 p es un valor intermedio del deslizador (min 180, max 1080).
INTERNAL_HEIGHTS = (360, 480)
VFOV_DEG = 60.0  # src/app/ui/UiFrame.cpp usa 60; el FOV de la camara de juego no se ha verificado.
DISTANCES_M = (1.0, 2.0, 4.0)


def screen_px_per_m(height: int, distance: float, vfov_deg: float = VFOV_DEG) -> float:
    return height / (2.0 * distance * math.tan(math.radians(vfov_deg) / 2.0))


def luma(img: Image.Image) -> np.ndarray:
    return np.asarray(img.convert("L"), dtype=np.float64)


def psnr(a: np.ndarray, b: np.ndarray) -> float:
    mse = float(np.mean((a - b) ** 2))
    return math.inf if mse == 0 else 10.0 * math.log10(255.0 ** 2 / mse)


def _box_mean(x: np.ndarray, k: int) -> np.ndarray:
    c = np.cumsum(np.cumsum(np.pad(x, ((1, 0), (1, 0))), 0), 1)
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


def ssim(a: np.ndarray, b: np.ndarray, k: int = 8) -> float:
    """SSIM medio sobre ventanas uniformes k x k (luminancia 0..255)."""
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    ma, mb = _box_mean(a, k), _box_mean(b, k)
    va, vb = _box_mean(a * a, k) - ma * ma, _box_mean(b * b, k) - mb * mb
    cov = _box_mean(a * b, k) - ma * mb
    s = ((2 * ma * mb + c1) * (2 * cov + c2)) / ((ma * ma + mb * mb + c1) * (va + vb + c2))
    return float(s.mean())


def hf_energy(a: np.ndarray) -> float:
    """Media del valor absoluto del laplaciano (energia de alta frecuencia)."""
    lap = -4 * a[1:-1, 1:-1] + a[:-2, 1:-1] + a[2:, 1:-1] + a[1:-1, :-2] + a[1:-1, 2:]
    return float(np.mean(np.abs(lap)))


def compare_pair(ref: Image.Image, cand: Image.Image) -> dict:
    """Compara cand (mas pequeno) con ref llevandolo al tamano de ref con bicubica."""
    up = cand.resize(ref.size, Image.BICUBIC) if cand.size != ref.size else cand
    a, b = luma(ref), luma(up)
    hf_ref, hf_up = hf_energy(a), hf_energy(b)
    return {"psnr_db": psnr(a, b), "ssim": ssim(a, b), "hf_ratio": (hf_up / hf_ref) if hf_ref > 0 else 1.0}


def texel_density(side_px: int, m_per_uv: float | None):
    return None if not m_per_uv else side_px / m_per_uv


def _label(draw: ImageDraw.ImageDraw, xy, text):
    x, y = xy
    draw.rectangle([x, y, x + 8 * len(text) + 6, y + 14], fill=(0, 0, 0))
    draw.text((x + 3, y + 1), text, fill=(255, 255, 255))


def _crop_nearest(img: Image.Image, full_size, box_frac, region: int, tile: int) -> Image.Image:
    """Recorte de `region` px del ORIGINAL en la posicion fraccional, mostrado a `tile` px con nearest."""
    fw, fh = full_size
    x0 = int((fw - region) * box_frac[0])
    y0 = int((fh - region) * box_frac[1])
    sx, sy = img.size[0] / fw, img.size[1] / fh
    box = (round(x0 * sx), round(y0 * sy), round((x0 + region) * sx), round((y0 + region) * sy))
    return img.crop(box).resize((tile, tile), Image.NEAREST)


def panel(path: str, original: Image.Image, variants: list[tuple[str, Image.Image]]) -> Image.Image:
    cols = [("original", original)] + variants
    thumb, tile, pad = 360, 256, 8
    w = len(cols) * (tile + pad) + pad
    # filas: vista completa (thumb), dos recortes
    rows_h = [thumb, tile, tile]
    h = sum(rows_h) + pad * (len(rows_h) + 1) + 20
    out = Image.new("RGB", (max(w, 3 * (thumb // 2)), h), (40, 40, 40))
    d = ImageDraw.Draw(out)
    d.text((pad, 4), path, fill=(255, 255, 255))
    for ci, (name, img) in enumerate(cols):
        x = pad + ci * (tile + pad)
        full = img.convert("RGB").resize((tile, int(tile * img.size[1] / img.size[0])) if img.size[0] >= img.size[1]
                                         else (int(tile * img.size[0] / img.size[1]), tile), Image.LANCZOS)
        out.paste(full, (x, 20))
        _label(d, (x, 20), f"{name} {img.size[0]}x{img.size[1]}")
        y = 20 + thumb + pad
        for frac in ((0.5, 0.5), (0.2, 0.7)):
            out.paste(_crop_nearest(img.convert("RGB"), original.size, frac, 256, tile), (x, y))
            _label(d, (x, y), f"crop 256px orig, {name}")
            y += tile + pad
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--assets", default="assets")
    ap.add_argument("--out", default="build/texture-compare")
    ap.add_argument("--policy", default=str(Path(__file__).resolve().with_name("texture_policy.json")))
    args = ap.parse_args(argv)
    assets, out = Path(args.assets).resolve(), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    work = out / "_work"
    manifests = {}
    for prof in ("conservative", "ps1"):
        manifests[prof], _, _ = topt.run(assets, work / prof, Path(args.policy), False, False, prof)
    by = {p: {e["path"]: e for e in m["entries"]} for p, m in manifests.items()}

    rows = []
    for path, ps in sorted(by["ps1"].items()):
        if ps["decision"] != "reduce":
            continue
        original = Image.open(assets / path)
        original.load()
        cons = by["conservative"][path]
        cons_img = Image.open(work / "conservative" / path) if cons["decision"] == "reduce" else original
        ps_img = Image.open(work / "ps1" / path)
        cons_img.load()
        ps_img.load()
        policy = topt.effective_policy(json.loads(Path(args.policy).read_text(encoding="utf-8")), "ps1")
        m = ps["required_px"] / policy["reference_texel_density_px_per_m"] if ps["required_px"] else None
        row = {
            "path": path, "original": list(original.size), "conservative": list(cons_img.size), "ps1": list(ps_img.size),
            "runtime_loaded": ps["runtime_loaded"], "in_main_scene": ps["in_main_scene"],
            "worst_case_m_per_uv": None if m is None else round(m, 3),
            "ps1_vs_conservative": compare_pair(cons_img, ps_img),
            "conservative_vs_original": compare_pair(original, cons_img) if cons_img.size != original.size else None,
            "texel_px_per_m": {k: texel_density(max(img.size), m) for k, img in
                               (("original", original), ("conservative", cons_img), ("ps1", ps_img))},
            "screen_px_per_m": {f"{h}p@{d:g}m": round(screen_px_per_m(h, d), 1) for h in INTERNAL_HEIGHTS for d in DISTANCES_M},
        }
        rows.append(row)
        panel(path, original, [("conservative", cons_img), ("ps1", ps_img)]).save(
            out / (path.replace("/", "__") + "_compare.png"), optimize=True)

    (out / "metrics.json").write_text(json.dumps(rows, indent=1, ensure_ascii=False, default=str) + "\n", encoding="utf-8")
    lines = ["# Comparacion de perfiles (medicion objetiva; sin aprobacion visual)", "",
             f"Altura interna: {INTERNAL_HEIGHTS} p; FOV vertical supuesto {VFOV_DEG:g} grados. "
             "Densidad de pantalla = alto / (2 d tan(fov/2)) px por metro.", "",
             "| Textura | Original | conservative | ps1 | PSNR ps1 vs cons (dB) | SSIM | HF ratio | texel px/m (cons / ps1) | m por UV (peor caso) |",
             "|---|---|---|---|---:|---:|---:|---|---:|"]
    for r in rows:
        q = r["ps1_vs_conservative"]
        t = r["texel_px_per_m"]
        td = "n/d" if t["ps1"] is None else f"{t['conservative']:.0f} / {t['ps1']:.0f}"
        lines.append(f"| {r['path']} | {r['original'][0]}x{r['original'][1]} | {r['conservative'][0]}x{r['conservative'][1]} | "
                     f"{r['ps1'][0]}x{r['ps1'][1]} | {q['psnr_db']:.1f} | {q['ssim']:.3f} | {q['hf_ratio']:.2f} | {td} | "
                     f"{r['worst_case_m_per_uv'] if r['worst_case_m_per_uv'] is not None else 'n/d'} |")
    sp = rows[0]["screen_px_per_m"] if rows else {}
    lines += ["", "Densidad de pantalla (px/m): " + ", ".join(f"{k} = {v}" for k, v in sp.items()),
              "", "Paneles: `*_compare.png` (columnas original | conservative | ps1; arriba vista completa, abajo dos recortes "
              "de 256 px del original ampliados con nearest). Solo lo valida una persona."]
    (out / "metrics.md").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(f"{len(rows)} paneles en {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
