#!/usr/bin/env bash
# Empaqueta el build macOS Release. Con --build compila antes; sin el, reutiliza el existente.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

if [[ "$(uname -s)" != 'Darwin' ]]; then
  echo 'Este empaquetador es solo para macOS.' >&2
  exit 1
fi

case "${1:-}" in
  '') ;;
  --build) bash run-macos.sh --release --no-run ;;
  -h|--help) echo 'Uso: ./package-macos-release.sh [--build]'; exit 0 ;;
  *) echo "Opcion no reconocida: $1" >&2; exit 2 ;;
esac

build_dir='build/macos-release'
build_bin="$build_dir/bin"
if [[ ! -x "$build_bin/EntornVGI" || ! -d "$build_bin/assets" ]]; then
  echo "No hay un build macOS Release empaquetable en $build_bin. Ejecuta ./package-macos-release.sh --build." >&2
  exit 1
fi
# Solo Release: un build Debug llevaria el editor (F6) y los paneles de depuracion.
if ! grep -qE '^CMAKE_BUILD_TYPE:[A-Z]+=Release$' "$build_dir/CMakeCache.txt"; then
  echo "$build_dir no esta configurado como Release; no se empaqueta." >&2
  exit 1
fi
# El paquete debe arrancar sin Homebrew ni vcpkg: solo se admiten bibliotecas del sistema.
external="$(otool -L "$build_bin/EntornVGI" | tail -n +2 | awk '{print $1}' | grep -vE '^(/System/Library/|/usr/lib/)' || true)"
if [[ -n "$external" ]]; then
  echo 'El ejecutable depende de bibliotecas que no van en el paquete:' >&2
  echo "$external" >&2
  exit 1
fi

version="$(sed -nE 's/.*gameVersionName[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' android/app/build.gradle | head -n 1)"
commit="$(git rev-parse --short HEAD 2>/dev/null || echo unknown)"
if [[ -n "$(git status --porcelain --untracked-files=no 2>/dev/null)" ]]; then
  commit="$commit-dirty"
fi

dist_root='build/dist'
package_name="EscapeTheUAB-macos-$(uname -m)-${version:-unknown}-$commit-$(date +%Y%m%d-%H%M%S)"
package_dir="$dist_root/$package_name"
mkdir -p "$package_dir"
cp -p "$build_bin/EntornVGI" "$package_dir/EntornVGI"
cp -R "$build_bin/assets" "$package_dir/assets"
# Ficheros de trabajo que el juego no carga.
find "$package_dir/assets" -type f \( -name '*.blend' -o -name '*.blend[0-9]*' -o -name '*.bak' \
  -o -name '*.tmp-*' -o -name '.gitkeep' -o -name '.DS_Store' \) -delete

cat > "$package_dir/run.command" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
exec ./EntornVGI "$@"
EOF
chmod +x "$package_dir/run.command"
cat > "$package_dir/LEEME.txt" <<'EOF'
EscapeTheUAB - macOS

Doble clic en run.command (OpenGL 4.1). El paquete no esta firmado ni notarizado: si macOS
lo bloquea, abre Terminal en esta carpeta y ejecuta:  xattr -dr com.apple.quarantine .
Solo funciona en la arquitectura indicada en el nombre del paquete (arm64 o x86_64).

WASD y raton: moverse y mirar.  Shift: correr.  Ctrl: agacharse.
E: interactuar o coger (mantener para lanzar).  F: linterna.
Tab: inventario y misiones.  Esc: pausa.  F4: multijugador.
EOF
cat > "$package_dir/DISTRIBUTION_BLOCKED.txt" <<'EOF'
Local Release package. Do not upload or distribute yet.

The repository's asset license review has unresolved entries. Clear and document
those rights before distributing this package on itch.io, Steam, or elsewhere.
EOF

# ditto conserva los permisos de ejecucion dentro del zip.
archive="$dist_root/$package_name.zip"
ditto -c -k --keepParent "$package_dir" "$archive"
(cd "$dist_root" && shasum -a 256 "$package_name.zip" > "$package_name.zip.sha256")
echo "[EscapeTheUAB] Paquete Release local: $archive"
