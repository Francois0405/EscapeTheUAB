#!/usr/bin/env python3
"""Inventario de texturas de EscapeTheUAB (solo lectura).

Recorre assets/, resuelve quien referencia cada imagen (JSON de escena, MTL, GLB,
rutas fijas en codigo) y estima el tamano aparente maximo cuando se puede derivar.
Lo que no se puede derivar se marca como "desconocido"; no se adivina.

Uso:
  python -I tools/texture_audit.py [--assets assets] [--csv docs/texture-optimization/inventory.csv]
                                   [--summary docs/texture-optimization/inventory_summary.md]

Solo rutas relativas a assets/ en la salida (sin rutas personales, determinista).
"""

from __future__ import annotations

import argparse
import csv
import fnmatch
import hashlib
import json
import math
import shlex
import struct
import sys
from collections import defaultdict
from io import BytesIO
from pathlib import Path, PurePosixPath

import numpy as np
from PIL import Image

IMAGE_EXTS = {".png", ".jpg", ".jpeg", ".webp", ".tga", ".bmp"}
# Solo estos formatos los decodifica SOIL2/stb en tiempo de ejecucion (webp no).
RUNTIME_DECODABLE = {".png", ".jpg", ".jpeg", ".tga", ".bmp"}
MAIN_SCENE = "scenes/aula_informatica_calibrada.json"

# Rutas cargadas por codigo fijo (no por datos). Verificado leyendo src/.
HARDCODED = {
    "ui/hand.png": "src/app/ui/InteractionHudTexture.cpp (HUD de interaccion)",
    **{f"textures/skybox/{n}.png": "src/rendering/LegacyVgiGraphicsBootstrap.cpp (cubemap)"
       for n in ("right", "left", "top", "bottom", "front", "back")},
}
MTL_MAP_DIRECTIVES = {"map_kd", "map_ka", "map_ks", "map_ns", "map_d", "map_bump", "bump", "disp", "decal", "norm"}
MTL_NORMAL = {"map_bump", "bump", "norm"}
MTL_OPT_ARITY = {"-bm": 1, "-boost": 1, "-texres": 1, "-clamp": 1, "-blendu": 1, "-blendv": 1, "-cc": 1,
                 "-imfchan": 1, "-type": 1, "-mm": 2}


def rel(root: Path, p: Path) -> str:
    return PurePosixPath(*p.resolve().relative_to(root).parts).as_posix()


def mip_bytes(w: int, h: int, mips: bool) -> int:
    total = 0
    while True:
        total += w * h * 4
        if not mips or (w == 1 and h == 1):
            return total
        w, h = max(1, w // 2), max(1, h // 2)


# ---------------------------------------------------------------- MTL / OBJ
def parse_mtl(path: Path):
    """-> {material: [(directive, filename)]}"""
    out: dict[str, list[tuple[str, str]]] = {}
    current = None
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split(None, 1)
        key = parts[0].lower()
        if key == "newmtl" and len(parts) > 1:
            current = parts[1].strip()
            out.setdefault(current, [])
        elif key in MTL_MAP_DIRECTIVES and len(parts) > 1 and current is not None:
            try:
                tokens = shlex.split(parts[1].strip())
            except ValueError:
                tokens = parts[1].split()
            i = 0
            while i < len(tokens) and tokens[i].startswith("-"):
                opt = tokens[i].lower()
                if opt in {"-o", "-s", "-t"}:
                    i += 1
                    n = 0
                    while i < len(tokens) and n < 3:
                        try:
                            float(tokens[i])
                        except ValueError:
                            break
                        i += 1
                        n += 1
                else:
                    i += 1 + MTL_OPT_ARITY.get(opt, 1)
            name = " ".join(tokens[i:])
            if name:
                out[current].append((key, name))
    return out


class ObjData:
    __slots__ = ("mtllibs", "groups", "P", "T")

    def __init__(self):
        self.mtllibs: list[str] = []
        self.groups: dict[str, list] = {}  # material -> list of (pos_idx[3], uv_idx[3])
        self.P = np.zeros((0, 3))
        self.T = np.zeros((0, 2))


def parse_obj(path: Path) -> ObjData:
    d = ObjData()
    P, T = [], []
    cur = ""
    tris: dict[str, list] = defaultdict(list)
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not raw or raw[0] == "#":
            continue
        if raw.startswith("v "):
            s = raw.split()
            P.append((float(s[1]), float(s[2]), float(s[3])))
        elif raw.startswith("vt "):
            s = raw.split()
            T.append((float(s[1]), float(s[2]) if len(s) > 2 else 0.0))
        elif raw[0] == "f" and raw[1] in " \t":
            idx = []
            for tok in raw.split()[1:]:
                f = tok.split("/")
                vi = int(f[0])
                ti = int(f[1]) if len(f) > 1 and f[1] else 0
                idx.append((vi, ti))
            for k in range(1, len(idx) - 1):
                tris[cur].append((idx[0], idx[k], idx[k + 1]))
        elif raw.startswith("usemtl"):
            cur = raw[6:].strip()
        elif raw.startswith("mtllib"):
            d.mtllibs.append(raw[6:].strip())
    d.P = np.asarray(P, dtype=np.float64).reshape(-1, 3)
    d.T = np.asarray(T, dtype=np.float64).reshape(-1, 2)
    nP, nT = len(d.P), len(d.T)
    for mat, lst in tris.items():
        a = np.asarray(lst, dtype=np.int64)  # (k,3,2)
        pi = np.where(a[..., 0] > 0, a[..., 0] - 1, nP + a[..., 0])
        ti = np.where(a[..., 1] > 0, a[..., 1] - 1, np.where(a[..., 1] < 0, nT + a[..., 1], -1))
        d.groups[mat] = (pi, ti)
    return d


def meters_per_uv(obj: ObjData, material: str, scale: np.ndarray):
    """Peor caso de metros de mundo por unidad UV en un grupo. -> (valor|None, fraccion_valida)."""
    g = obj.groups.get(material)
    if g is None:
        return None, 0.0
    pi, ti = g
    ok = (ti >= 0).all(axis=1) & (ti < len(obj.T)).all(axis=1) & (pi < len(obj.P)).all(axis=1) & (pi >= 0).all(axis=1)
    if not ok.any():
        return None, 0.0
    pi, ti = pi[ok], ti[ok]
    p = obj.P[pi] * scale
    t = obj.T[ti]
    e1, e2 = p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]
    d1, d2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
    det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]
    world_area = 0.5 * np.linalg.norm(np.cross(e1, e2), axis=1)
    valid = np.abs(det) > 1e-9
    total_area = world_area.sum()
    if not valid.any() or total_area <= 0:
        return None, 0.0
    share = float(world_area[valid].sum() / total_area)
    det_v = det[valid]
    pu = (e1[valid] * d2[valid, 1:2] - e2[valid] * d1[valid, 1:2]) / det_v[:, None]
    pv = (-e1[valid] * d2[valid, 0:1] + e2[valid] * d1[valid, 0:1]) / det_v[:, None]
    a, b, c = (pu * pu).sum(1), (pu * pv).sum(1), (pv * pv).sum(1)
    lam = 0.5 * (a + c) + np.sqrt(np.maximum(0.0, 0.25 * (a - c) ** 2 + b * b))
    return float(np.sqrt(lam.max())), share


# ---------------------------------------------------------------- GLB
def parse_glb(path: Path):
    """-> list of dicts: {index, uri|None, bytes|None, roles:set}"""
    data = path.read_bytes()
    magic, version, length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF":
        return []
    off = 12
    js, binchunk = None, b""
    while off + 8 <= len(data):
        clen, ctype = struct.unpack_from("<I4s", data, off)
        body = data[off + 8: off + 8 + clen]
        if ctype == b"JSON":
            js = json.loads(body.decode("utf-8"))
        elif ctype == b"BIN\x00":
            binchunk = body
        off += 8 + clen
    if not js:
        return []
    roles: dict[int, set] = defaultdict(set)
    textures = js.get("textures", [])

    def tex_img(i):
        return textures[i].get("source") if i is not None and i < len(textures) else None

    for m in js.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        for key, role in (("baseColorTexture", "albedo"), ("metallicRoughnessTexture", "other")):
            if key in pbr:
                roles[tex_img(pbr[key].get("index"))].add(role)
        for key, role in (("normalTexture", "normal"), ("occlusionTexture", "other"), ("emissiveTexture", "other")):
            if key in m:
                roles[tex_img(m[key].get("index"))].add(role)
    out = []
    for i, img in enumerate(js.get("images", [])):
        item = {"index": i, "uri": img.get("uri"), "bytes": None, "roles": roles.get(i, set())}
        if "bufferView" in img:
            bv = js["bufferViews"][img["bufferView"]]
            o = bv.get("byteOffset", 0)
            item["bytes"] = binchunk[o:o + bv["byteLength"]]
        out.append(item)
    return out


# ---------------------------------------------------------------- imagen
def analyse_image(blob: bytes):
    try:
        im = Image.open(BytesIO(blob))
        fmt = im.format
        im.load()
    except Exception as exc:  # noqa: BLE001
        return {"ok": False, "error": str(exc)}
    w, h = im.size
    mode = im.mode
    has_alpha_channel = mode in ("RGBA", "LA", "PA") or "transparency" in im.info
    alpha_used = False
    if has_alpha_channel:
        a = np.asarray(im.convert("RGBA"))[..., 3]
        alpha_used = bool(a.min() < 255)
    g = np.asarray(im.convert("L").resize((9, 8), Image.BILINEAR), dtype=np.int16)
    bits = (g[:, 1:] > g[:, :-1]).flatten()
    dhash = int("".join("1" if b else "0" for b in bits), 2)
    return {"ok": True, "format": fmt, "w": w, "h": h, "mode": mode, "alpha_used": alpha_used, "dhash": dhash}


def hamming(a: int, b: int) -> int:
    return bin(a ^ b).count("1")



_POLICY_FILE = Path(__file__).resolve().with_name("texture_policy.json")


def _name_regex():
    import re
    try:
        pats = json.loads(_POLICY_FILE.read_text(encoding="utf-8"))["protected_name_patterns"]
        return re.compile(r"(?<![a-z])(?:" + "|".join(p["pattern"] for p in pats) + r")s?(?![a-z])", re.I)
    except (OSError, ValueError, KeyError):
        return None


_NAME_RE = _name_regex()


def semantic_class(path: str, e: dict) -> str:
    """Clase semantica orientativa para el inventario (la politica manda; esto solo describe)."""
    if e["virtual"]:
        return "imagen-embebida-GLB"
    if path.startswith("models/hirity/"):
        return "rostro-hirity"
    if path.startswith("models/imatges/"):
        return "foto-pista-puzzle"
    if path.startswith("ui/") or path == "textures/fonde-menu.png" or path == "fonde-menu.png":
        return "ui-menu"
    if path.startswith("textures/skybox/"):
        return "skybox"
    stem = PurePosixPath(path)
    probe = f"{stem.parent.name}/{stem.stem}"
    if _NAME_RE is not None and _NAME_RE.search(probe):
        return "posible-texto-rotulo-foto"
    if path.startswith("textures/materials/"):
        return "material-pbr-normal" if "normal" in e["roles"] else "material-pbr-albedo"
    if path.startswith("models/escape_pack/"):
        return "escape_pack-normal" if "normal" in e["roles"] else "escape_pack-albedo"
    return "otra-sin-clasificar"


# ---------------------------------------------------------------- inventario
def build_inventory(root: Path):
    root = root.resolve()
    entries: dict[str, dict] = {}

    def entry(key: str, blob: bytes | None, ext: str, virtual: bool = False):
        e = entries.get(key)
        if e is None:
            info = analyse_image(blob) if blob is not None else {"ok": False, "error": "missing"}
            e = {"path": key, "virtual": virtual, "ext": ext, "bytes": len(blob) if blob is not None else 0,
                 "sha256": hashlib.sha256(blob).hexdigest() if blob is not None else "", **info,
                 "users": [], "roles": set(), "loaded": set(), "m_per_uv": [], "unknown_extent": False,
                 "scenes": set(), "notes": []}
            entries[key] = e
        return e

    # 1) todas las imagenes en disco
    for p in sorted(root.rglob("*")):
        if p.is_file() and p.suffix.lower() in IMAGE_EXTS and not p.name.startswith("."):
            entry(rel(root, p), p.read_bytes(), p.suffix.lower())

    def resolve_ref(base_dir: Path, ref: str):
        ref = ref.replace("\\", "/")
        cand = (base_dir / ref).resolve()
        try:
            return rel(root, cand), cand.is_file()
        except ValueError:
            return ref, False

    missing_refs: list[str] = []

    # 2) MTL
    mtl_cache = {p: parse_mtl(p) for p in sorted(root.rglob("*.mtl"))}
    # 3) OBJ -> mtl, y modelos -> instancias en escenas
    obj_paths = sorted(root.rglob("*.obj"))
    obj_mtl_maps: dict[str, dict] = {}  # obj rel -> {material: [(directive, texture rel)]}
    for op in obj_paths:
        maps: dict[str, list] = {}
        for raw in op.read_text(encoding="utf-8", errors="replace").splitlines():
            if raw.startswith("mtllib"):
                mp = (op.parent / raw[6:].strip().replace("\\", "/")).resolve()
                if mp.is_file():
                    for mat, lst in parse_mtl(mp).items():
                        for directive, fn in lst:
                            r, ok = resolve_ref(mp.parent, fn)
                            if not ok:
                                missing_refs.append(f"{rel(root, mp)}: {fn}")
                            maps.setdefault(mat, []).append((directive, r))
        obj_mtl_maps[rel(root, op)] = maps

    # 4) escenas
    scene_instances = []  # (scene_rel, group, id, model_rel|None, scale, material dict)
    for sp in sorted((root / "scenes").glob("*.json")):
        data = json.loads(sp.read_text(encoding="utf-8"))
        srel = rel(root, sp)
        for group in ("architecture", "objects", "animated"):
            for inst in data.get(group, []):
                sc = inst.get("scale", [1, 1, 1])
                if isinstance(sc, (int, float)):
                    sc = [sc] * 3
                sc = np.abs(np.asarray(sc, dtype=np.float64).reshape(3))
                model = None
                if inst.get("model"):
                    model, ok = resolve_ref(sp.parent, inst["model"])
                    if not ok:
                        missing_refs.append(f"{srel}: {inst['model']}")
                scene_instances.append((srel, group, inst.get("id", "?"), model, sc, inst.get("material") or {}, sp))
        if any(i.get("id") == "hiriti" for i in data.get("objects", [])):
            for k in range(13):
                scene_instances.append((srel, "objects", "hiriti(face)", f"models/hirity/face_{k:02d}.obj",
                                        np.ones(3), {}, sp))

    obj_cache: dict[str, ObjData] = {}

    def get_obj(model_rel: str) -> ObjData | None:
        if model_rel not in obj_cache:
            path = root / model_rel
            obj_cache[model_rel] = parse_obj(path) if path.is_file() and path.suffix.lower() == ".obj" else None
        return obj_cache[model_rel]

    model_in_scene: dict[str, set] = defaultdict(set)
    for srel, group, iid, model, sc, mat, sp in scene_instances:
        if model:
            model_in_scene[model].add(srel)
        # material con textura de escena: tamano de tile exacto en metros
        tile = mat.get("tileSize")
        for key, role in (("texture", "albedo"), ("normalTexture", "normal")):
            if mat.get(key):
                r, ok = resolve_ref(sp.parent, mat[key])
                if not ok:
                    missing_refs.append(f"{srel}: {mat[key]}")
                    continue
                e = entries[r]
                e["roles"].add(role)
                e["loaded"].add("desktop+quest: escena." + key)
                e["users"].append(f"{srel}#{iid}")
                e["scenes"].add(srel)
                if tile and len(tile) == 2:
                    e["m_per_uv"].append(float(max(tile)))
                else:
                    e["unknown_extent"] = True
                    e["notes"].append("escena sin tileSize")
        # texturas MTL del modelo
        if model and model.endswith(".obj"):
            obj = get_obj(model)
            for matname, lst in obj_mtl_maps.get(model, {}).items():
                for directive, tr in lst:
                    if tr not in entries:
                        continue
                    e = entries[tr]
                    role = "normal" if directive in MTL_NORMAL else ("albedo" if directive == "map_kd" else "other")
                    e["roles"].add(role)
                    e["users"].append(f"{srel}#{iid}>{model}:{matname}")
                    e["scenes"].add(srel)
                    if directive == "map_kd":
                        e["loaded"].add("desktop+quest: mtl.map_Kd")
                        # Escritorio: con material de escena (presente) las UV son planares en mundo con
                        # tileSize metros por tile (phong_shdrML.vert, uWorldTiling), tambien para map_Kd.
                        # Quest solo aplica tiling con textura de escena; sin ella usa las UV del OBJ.
                        # Se toma el peor caso de ambos; si la UV no se deriva y Quest la usaria, desconocido.
                        has_mat = bool(mat)
                        has_override = has_mat and bool(mat.get("texture"))
                        tile_v = None
                        if has_mat:
                            ts = mat.get("tileSize") or [1.0, 1.0]
                            tile_v = float(max(ts))
                        uv_v = None
                        if obj is not None:
                            uv_v, share = meters_per_uv(obj, matname, sc)
                            if share < 0.5:
                                uv_v = None
                        if has_override:
                            e["m_per_uv"].append(tile_v)  # textura del MTL solo como reserva
                        elif uv_v is None:
                            e["unknown_extent"] = True
                            e["notes"].append(f"UV no derivables en {matname}")
                        else:
                            e["m_per_uv"].append(max(uv_v, tile_v or 0.0))
                    else:
                        e["loaded"].add(f"no: {directive} no lo lee ningun cargador")
        elif model and model.endswith(".glb"):
            pass  # GLB se trata abajo

    # modelos OBJ que ninguna escena instancia (cargados por codigo o sin uso)
    for model, maps in obj_mtl_maps.items():
        if model in model_in_scene:
            continue
        for matname, lst in maps.items():
            for directive, tr in lst:
                if tr not in entries:
                    continue
                e = entries[tr]
                e["roles"].add("normal" if directive in MTL_NORMAL else ("albedo" if directive == "map_kd" else "other"))
                e["users"].append(f"(sin escena){model}:{matname}")
                if directive == "map_kd":
                    e["loaded"].add("posible: OBJ no instanciado en escenas (codigo/editor)")
                    e["unknown_extent"] = True
                else:
                    e["loaded"].add(f"no: {directive} no lo lee ningun cargador")

    # 5) GLB: imagenes externas y embebidas (virtuales)
    glb_scenes: dict[str, set] = defaultdict(set)
    for srel, group, iid, model, sc, mat, sp in scene_instances:
        if model and model.endswith(".glb"):
            glb_scenes[model].add(srel)
    for gp in sorted(root.rglob("*.glb")):
        grel = rel(root, gp)
        for img in parse_glb(gp):
            roles = img["roles"] or {"other"}
            if img["uri"] and not img["uri"].startswith("data:"):
                r, ok = resolve_ref(gp.parent, img["uri"])
                e = entries.get(r) if ok else None
                if e is None:
                    missing_refs.append(f"{grel}: {img['uri']}")
                    continue
            elif img["bytes"] is not None:
                ext = ".png" if img["bytes"][:4] == b"\x89PNG" else ".jpg"
                e = entry(f"{grel}#image{img['index']}", img["bytes"], ext, virtual=True)
            else:
                continue
            e["roles"].update(roles)
            e["users"].append(grel)
            e["scenes"].update(glb_scenes.get(grel, set()))
            e["unknown_extent"] = True
            e["loaded"].add("desktop+quest: glb.baseColor" if "albedo" in roles else "no: GLB no usa esta imagen")
            e["notes"].append("imagen GLB: contenedor no se reescribe")

    # 6) rutas fijas del codigo
    for k, why in HARDCODED.items():
        if k in entries:
            entries[k]["users"].append(why)
            entries[k]["loaded"].add("desktop: ruta fija")
            entries[k]["roles"].add("skybox" if "skybox" in k else "ui")
            entries[k]["unknown_extent"] = True

    # 7) duplicados exactos y casi duplicados
    by_hash: dict[str, list] = defaultdict(list)
    for k, e in entries.items():
        if e["sha256"]:
            by_hash[e["sha256"]].append(k)
    dup_id = {}
    n = 0
    for h, ks in sorted(by_hash.items()):
        if len(ks) > 1:
            n += 1
            for k in ks:
                dup_id[k] = f"D{n:03d}"
    near: dict[str, str] = {}
    keys = sorted(k for k, e in entries.items() if e.get("dhash") is not None and e["sha256"] not in
                  {h for h, ks in by_hash.items() if len(ks) > 1} | set())
    m = 0
    for i, a in enumerate(keys):
        for b in keys[i + 1:]:
            ea, eb = entries[a], entries[b]
            if ea["sha256"] == eb["sha256"]:
                continue
            if abs(ea["w"] / ea["h"] - eb["w"] / eb["h"]) < 0.02 and hamming(ea["dhash"], eb["dhash"]) <= 3:
                if a not in near and b not in near:
                    m += 1
                    near[a] = near[b] = f"N{m:03d}"
                elif a in near and b not in near:
                    near[b] = near[a]
                elif b in near and a not in near:
                    near[a] = near[b]
    for k, e in entries.items():
        e["dup"] = dup_id.get(k, "")
        e["near"] = near.get(k, "")

    # 8) rol final + estado de carga
    for k, e in entries.items():
        e["referenced"] = bool(e["users"])
        e["in_main_scene"] = MAIN_SCENE in e["scenes"] or any(
            u.startswith(MAIN_SCENE) for u in e["users"]) or k in HARDCODED
        decod = e["ext"] in RUNTIME_DECODABLE or e["virtual"]
        real = [s for s in e["loaded"] if not s.startswith(("no:", "posible"))]
        maybe = [s for s in e["loaded"] if s.startswith("posible")]
        if real and decod:
            e["runtime_loaded"] = "si"
        elif (real or maybe) and not decod:
            e["runtime_loaded"] = "no (webp: ni SOIL2 ni stb lo decodifican)"
        elif maybe:
            e["runtime_loaded"] = "posible"  # solo OBJ sin instancia en escenas (codigo/editor), sin confirmar
        else:
            e["runtime_loaded"] = "no" if e["referenced"] else "no (sin referencias)"
        e["class"] = semantic_class(k, e)
        e["role"] = "+".join(sorted(e["roles"])) if e["roles"] else "desconocido"
        e["max_m_per_uv"] = None if (e["unknown_extent"] or not e["m_per_uv"]) else round(max(e["m_per_uv"]), 4)
        if e["ok"]:
            e["gpu_nomip"] = e["w"] * e["h"] * 4
            e["gpu_mip"] = mip_bytes(e["w"], e["h"], True)
        else:
            e["gpu_nomip"] = e["gpu_mip"] = 0
    return entries, sorted(set(missing_refs))


CSV_FIELDS = ["path", "bytes_disk", "width", "height", "mode", "alpha_used", "format", "role", "runtime_loaded",
              "in_main_scene", "class", "num_users", "users_sample", "gpu_rgba8_nomip", "gpu_rgba8_mip", "sha256",
              "dup_group", "near_dup_group", "max_m_per_uv", "extent_status", "notes"]


def write_csv(entries, path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(CSV_FIELDS)
        for k in sorted(entries, key=str.casefold):
            e = entries[k]
            users = sorted(set(e["users"]))
            status = ("conocido (peor caso, metros por unidad UV)" if e["max_m_per_uv"] is not None
                      else "desconocido")
            w.writerow([k, e["bytes"], e.get("w", ""), e.get("h", ""), e.get("mode", ""),
                        "si" if e.get("alpha_used") else "no", e.get("format", ""), e["role"],
                        e["runtime_loaded"], "si" if e["in_main_scene"] else "no", e["class"], len(users),
                        " | ".join(users[:3]), e["gpu_nomip"], e["gpu_mip"], e["sha256"], e["dup"], e["near"],
                        "" if e["max_m_per_uv"] is None else e["max_m_per_uv"], status,
                        "; ".join(sorted(set(e["notes"])))[:200]])


def mb(n):
    return f"{n / 1048576:.1f}"


def summary(entries, missing) -> str:
    L = []
    allk = list(entries.values())
    disk = [e for e in allk if not e["virtual"]]
    L.append("| Conjunto | Texturas | Disco (MB) | GPU RGBA8 sin mips (MB) | GPU RGBA8 con mips (MB) |")
    L.append("|---|---:|---:|---:|---:|")

    def row(name, items):
        L.append(f"| {name} | {len(items)} | {mb(sum(e['bytes'] for e in items))} | "
                 f"{mb(sum(e['gpu_nomip'] for e in items))} | {mb(sum(e['gpu_mip'] for e in items))} |")

    row("Todos los ficheros de imagen en assets/ (sin imagenes embebidas en GLB)", disk)
    row("Imagenes embebidas en GLB", [e for e in allk if e["virtual"]])
    loaded = [e for e in allk if e["runtime_loaded"] == "si"]
    row("Cargadas en runtime (confirmado: escena, GLB o ruta fija)", loaded)
    row("Posiblemente cargadas (OBJ sin instancia en escenas; sin confirmar)", [e for e in allk if e["runtime_loaded"] == "posible"])
    row("Confirmadas y en la escena principal (aula_informatica_calibrada)", [e for e in loaded if e["in_main_scene"]])
    row("Sin referencias o que ningun cargador lee", [e for e in allk if e["runtime_loaded"].startswith("no")])
    L.append("")
    L.append("Nota: la subida GPU en escritorio es RGBA8 con mipmaps (loadIMA_SOIL, objLoader); los tamanos 'con mips' son la")
    L.append("estimacion de VRAM de escritorio. Quest limita a 2048 px el lado mayor al decodificar (no los GLB).")
    L.append("")
    L.append("Por rol (solo cargadas en runtime):")
    L.append("")
    L.append("| Rol | Texturas | Disco (MB) | GPU con mips (MB) |")
    L.append("|---|---:|---:|---:|")
    roles = defaultdict(list)
    for e in loaded:
        roles[e["role"]].append(e)
    for r in sorted(roles):
        L.append(f"| {r} | {len(roles[r])} | {mb(sum(e['bytes'] for e in roles[r]))} | {mb(sum(e['gpu_mip'] for e in roles[r]))} |")
    L.append("")
    dups = defaultdict(list)
    for k, e in entries.items():
        if e["dup"]:
            dups[e["dup"]].append(k)
    wasted = sum(entries[ks[0]]["gpu_mip"] * (len(ks) - 1) for ks in dups.values() if all(entries[k]["runtime_loaded"] == "si" for k in ks))
    L.append(f"Duplicados exactos: {len(dups)} grupos, {sum(len(v) for v in dups.values())} ficheros; "
             f"VRAM duplicada subida dos veces por cache por ruta (solo grupos donde todos se cargan): {mb(wasted)} MB.")
    nears = defaultdict(list)
    for k, e in entries.items():
        if e["near"]:
            nears[e["near"]].append(k)
    L.append(f"Casi duplicados (dHash 8x8 <= 3 bits, mismo aspecto; candidatos, no confirmados): {len(nears)} grupos.")
    L.append(f"Referencias a ficheros inexistentes: {len(missing)}.")
    return "\n".join(L)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--assets", default="assets")
    ap.add_argument("--csv", default="docs/texture-optimization/inventory.csv")
    ap.add_argument("--summary", default="docs/texture-optimization/inventory_summary.md")
    args = ap.parse_args(argv)
    root = Path(args.assets)
    entries, missing = build_inventory(root)
    write_csv(entries, Path(args.csv))
    text = summary(entries, missing)
    if missing:
        text += "\n\nReferencias rotas:\n" + "\n".join(f"- {m}" for m in missing[:50])
    Path(args.summary).write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
