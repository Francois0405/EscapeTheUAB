#!/usr/bin/env bash
# Empaqueta el build Linux Release existente; no configura ni compila.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"

if [[ "$(uname -s)" != 'Linux' ]]; then
  echo 'Este empaquetador es solo para Linux.' >&2
  exit 1
fi

build_bin='build/linux-release/bin'
if [[ ! -x "$build_bin/EntornVGI" || ! -d "$build_bin/assets" ]]; then
  echo "No hay un build Linux Release empaquetable en $build_bin. Ejecuta ./run-linux.sh --release primero." >&2
  exit 1
fi

dist_root='build/dist'
package_name="EscapeTheUAB-linux-x86_64-$(date -u +%Y%m%d-%H%M%S)"
package_dir="$dist_root/$package_name"
mkdir -p "$package_dir"
cp -p "$build_bin/EntornVGI" "$package_dir/EntornVGI"
cp -a "$build_bin/assets" "$package_dir/assets"
cat > "$package_dir/run.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")"
exec ./EntornVGI "$@"
EOF
chmod +x "$package_dir/run.sh"
cat > "$package_dir/DISTRIBUTION_BLOCKED.txt" <<'EOF'
Local Release package. Do not upload or distribute yet.

The repository's asset license review has unresolved entries. Clear and document
those rights before distributing this package on itch.io, Steam, or elsewhere.
This package also uses the host Linux system's shared libraries and graphics driver.
EOF
tar -C "$dist_root" -czf "$dist_root/$package_name.tar.gz" "$package_name"
echo "[EscapeTheUAB] Paquete Release local: $dist_root/$package_name.tar.gz"
