#!/usr/bin/env python3
"""Aplica (o revierte) las texturas optimizadas sobre la COPIA DE EJECUCION de escritorio.

Opt-in y reversible. Nunca escribe en el arbol fuente assets/: se niega si el destino es el
directorio de assets fuente. El destino habitual es build/<preset>/bin/assets (ENTORNVGI_RUNTIME_ASSETS_DIR).

  python -I tools/texture_overlay.py apply   --runtime build/windows-debug/bin/assets
  python -I tools/texture_overlay.py restore --runtime build/windows-debug/bin/assets

Aviso: el paso de compilacion copy_if_different restaura los originales en la siguiente compilacion;
vuelva a ejecutar `apply` despues de compilar. Sin esta orden el comportamiento no cambia.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path


def _entries(overlay: Path, action: str):
    manifest = json.loads((overlay / "manifest.json").read_text(encoding="utf-8"))
    if action == "apply":
        return [e for e in manifest["entries"] if e["decision"] == "reduce" and e["output_sha256"]]
    # restore: todo fichero real del manifiesto (aunque una politica posterior ya no lo reduzca);
    # solo se reescribe lo que difiere del original.
    return [e for e in manifest["entries"] if "#" not in e["path"] and e["original_sha256"]]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("action", choices=["apply", "restore"])
    ap.add_argument("--runtime", type=Path, required=True, help="copia de ejecucion de assets (bin/assets)")
    ap.add_argument("--overlay", type=Path, default=Path("build/textures-optimized"))
    ap.add_argument("--assets", type=Path, default=Path("assets"), help="assets fuente (solo lectura)")
    args = ap.parse_args(argv)
    runtime, source = args.runtime.resolve(), args.assets.resolve()
    if runtime == source or source in runtime.parents:
        print("texture_overlay: el destino no puede ser el arbol fuente assets/", file=sys.stderr)
        return 2
    if not runtime.is_dir():
        print(f"texture_overlay: no existe {runtime} (compile primero)", file=sys.stderr)
        return 2
    n = 0
    for e in _entries(args.overlay, args.action):
        dest = runtime / e["path"]
        src = (args.overlay if args.action == "apply" else source) / e["path"]
        if args.action == "restore":
            if not dest.is_file() or hashlib.sha256(dest.read_bytes()).hexdigest() == e["original_sha256"]:
                continue
        if not src.is_file():
            print(f"texture_overlay: falta {src}", file=sys.stderr)
            return 1
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
        n += 1
    print(f"{args.action}: {n} texturas en {runtime}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
