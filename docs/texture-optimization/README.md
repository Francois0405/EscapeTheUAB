# Optimización automática de texturas

Rama `feat/texture-pipeline-integration`. Los originales de `assets/` no se modifican nunca.

**Cambio respecto a la fase anterior:** la compilación de escritorio ejecuta ahora, por defecto, el paso
`optimize_textures` (CMake), que deja las texturas del perfil `conservative` en la copia de ejecución `bin/assets`.
Se desactiva con `-DENTORNVGI_OPTIMIZE_TEXTURES=OFF` o `-DENTORNVGI_TEXTURE_PROFILE=off`. Sin Python/Pillow/numpy
solo avisa y se usan los originales. Quest sigue siendo opt-in (`--texture-overlay`); ver abajo.

## Perfiles

`conservative` (defecto, aprobado por el propietario: 4096 a 2048), `ps1` (opcional, 1024 donde es seguro; **sin
aprobación visual**, ver [PS1_EVALUATION.md](PS1_EVALUATION.md)) y `off`. Se elige con
`-DENTORNVGI_TEXTURE_PROFILE=<perfil>` (caché de CMake) o `--profile` en la CLI.

## Integración en la compilación (escritorio)

`cmake/TextureOptimization.cmake` (incluido desde `src/CMakeLists.txt`) define la opción `ENTORNVGI_OPTIMIZE_TEXTURES`
(ON), la variable `ENTORNVGI_TEXTURE_PROFILE` y el destino `optimize_textures` (ALL; el ejecutable depende de él).
Tras copiar `assets/` a `bin/assets`, ejecuta `tools/texture_optimize.py ... --runtime-dir bin/assets --soft`:
genera en `<build>/textures-optimized` (incremental por hash, determinista) y deja en `bin/assets` la textura reducida
o el original según el perfil (cambiar de perfil restaura los originales). `--soft` convierte cualquier error en aviso.

## CLI estable para el empaquetado Android (worker Q1)

```
python tools/texture_optimize.py --assets <dir> --out <dir> --profile <conservative|ps1|off> --manifest <fichero>
```

Escribe en `--out` solo las texturas reducidas (superposición, mismas rutas relativas a `assets/`) más
`<out>/manifest.json`, y copia el manifiesto a `--manifest`. Código de salida 0 si va bien; sin `--soft` falla con
traza si falta `--assets`. `--out` alimenta `package_quest_assets.py --texture-overlay <out>`. El manifiesto
registra `tool_version`, `profile`, `inputs_sha256` (resumen de los hashes de entrada), `policy_sha256` y, por
fichero, `original_sha256`/`output_sha256`. Añadir `--copy-unchanged` si hace falta una carpeta completa.

## Regenerar todo desde los originales (un comando)

```
python -I tools/texture_optimize.py --profile conservative --out build/textures-optimized
```

(borre antes `build/textures-optimized` para forzar el recálculo completo; la salida es idéntica byte a byte).

Estado (ver [VALIDATION.md](VALIDATION.md)): implementado y probado automáticamente (7 pruebas Python); **no validado
visualmente**, no compilado en C++ (no se tocó C++), no medido en visor ni en el juego.

## Piezas

| Fichero | Función |
|---|---|
| `tools/texture_audit.py` | Inventario de solo lectura. Genera [inventory.csv](inventory.csv) y [inventory_summary.md](inventory_summary.md). |
| `tools/texture_policy.json` | Política (tamaños objetivo, rutas elegibles y protegidas). Explicada en [POLICY.md](POLICY.md). |
| `tools/texture_optimize.py` | Generador reproducible. Escribe copias en `build/textures-optimized` (ignorada por Git) y un manifiesto. |
| `tools/texture_overlay.py` | Aplica/revierte las copias sobre la copia de ejecución de escritorio (`bin/assets`). |
| `tools/package_quest_assets.py` | Nueva opción `--texture-overlay` (por defecto desactivada, el bundle por defecto es idéntico). |
| `tools/texture_compare.py` | Métricas (PSNR/SSIM, alta frecuencia, densidad de texel) y paneles de comparación en `build/texture-compare/`. |
| `cmake/TextureOptimization.cmake` | Paso de compilación `optimize_textures` (opción y perfil). |
| `tests/test_texture_optimize.py` | Pruebas: manifiesto determinista, perfiles, protegidas intactas, normales unitarias, sincronización, MTL, CLI. |
| [manifest.json](manifest.json) | Manifiesto real generado sobre `assets/` (copia de evidencia). |

## Comandos

```powershell
# Inventario (solo lectura)
python -I tools/texture_audit.py

# Qué haría el generador, sin escribir nada
python -I tools/texture_optimize.py --dry-run

# Generar (incremental: lo que no cambia por hash no se recalcula)
python -I tools/texture_optimize.py

# Pruebas (desde la raíz del repositorio; sin -I porque importan el paquete tools)
python -m unittest tests/test_texture_optimize.py
```

Escritorio, sin tocar el árbol fuente (el paso de compilación `copy_if_different` restaura los originales en la
siguiente compilación; repetir `apply` después de compilar):

```powershell
.\run-windows.cmd -Configuration Release -NoRun
python -I tools/texture_overlay.py apply   --runtime <carpeta-build>/bin/assets   # texturas reducidas
python -I tools/texture_overlay.py restore --runtime <carpeta-build>/bin/assets   # vuelve a los originales
```

Quest (solo empaquetado; ver [INTEGRATION.md](INTEGRATION.md) para lo que falta en Gradle y `verify_apk`):

```powershell
python -I tools/package_quest_assets.py --output build/quest-tex-test --texture-overlay build/textures-optimized
```

## Resultados medidos sobre los assets reales

Inventario (254 ficheros de imagen en `assets/`, 122,5 MB en disco; +12 imágenes embebidas en 4 GLB, 1,2 MB):

| Conjunto | Texturas | Disco (MB) | GPU RGBA8 sin mips (MB) | GPU RGBA8 con mips (MB) |
|---|---:|---:|---:|---:|
| Todos los ficheros de imagen | 254 | 122,5 | 955,1 | 1273,4 |
| **Confirmadas en runtime** (escena, GLB o ruta fija) | 106 | 49,4 | 439,4 | 585,9 |
| **Confirmadas y en la escena principal** (`aula_informatica_calibrada`) | 95 | 40,3 | 363,4 | 484,5 |
| Posiblemente cargadas (OBJ sin instancia en ninguna escena; sin confirmar) | 90 | 40,2 | 163,0 | 217,3 |
| Sin referencias o que ningún cargador lee | 70 | 34,2 | 366,0 | 487,9 |

La VRAM es una **estimación** (RGBA8 con cadena de mips completa, que es lo que suben `loadIMA_SOIL` y el cargador de
OBJ); no se midió con una herramienta de GPU. Las cifras que importan son las de la **escena principal**.

Ahorro de la política actual (`texture_optimize.py`: 5 texturas reducidas, 38 conservadas, 87 protegidas, 136 no
confirmadas/no cargadas; solo se cuentan las confirmadas):

| Conjunto | Reducidas | VRAM antes (MB) | VRAM después (MB) | Ahorro VRAM (MB) | Disco antes (MB) | Disco después (MB) |
|---|---:|---:|---:|---:|---:|---:|
| **Escritorio, escena principal** | 4 | 484,5 | 348,5 | **136,0** | 40,3 | 27,0 |
| Escritorio, todo lo confirmado | 5 | 585,9 | 385,9 | 200,0 | 49,4 | 30,7 |
| Quest, escena principal (con el tope 2048 ya existente) | 4 | 356,5 | 348,5 | 8,0 | 40,3 | 27,0 |
| Quest, todo lo confirmado (con tope 2048) | 5 | 393,9 | 385,9 | 8,0 | 49,4 | 30,7 |

Lectura honesta de la tabla:

- Casi todo el ahorro son **tres JPEG de 4096² a 2048²** (`pared.jpg`, `suelo.jpg`, `techo.jpg`)
  más el par `dark_brick_wall` 1024 a 512. En VRAM de Quest no ahorra casi nada porque el visor ya reduce a 2048 al
  decodificar (`kMaxTextureSize` en `QuestSceneRenderer.cpp`). Sí ahorra **disco/APK** (-13,3 MB en el bundle de la
  escena principal) y **tiempo de decodificación stb** (menos píxeles), pero no se ha medido.
- Tres de esas reducciones (`pared`, `suelo`, `techo`) tienen **riesgo visual alto** según la propia política: el peor
  caso medido pide más de 1024 px, y el tope las deja en 2048 (ver [POLICY.md](POLICY.md)). Hay que mirarlas.
- La mayoría de las texturas no se puede reducir sin adivinar: su tamaño visible es desconocido (modelos sin instancia
  en escena, imágenes de GLB), son fotos/pistas/rostros/UI, o ya son pequeñas.
- `suelo_laboratorio.jpg` (4096², 13,9 MB) no se reduce: ninguna escena instancia su OBJ, así que su carga no está
  confirmada (podría cargarse desde el editor o el código). Reducirlo ahorraría otros ~67 MB de VRAM estimada si se confirma.
- La cifra de Quest de esta tabla (356 MB en escena principal) no cuadra con los 183 MB medidos en
  `docs/quest/VALIDATION.md`: el inventario cuenta también cosas que Quest no sube (skybox, UI, caras de Hirity).
  No está conciliada; no la use como medida de Quest.

## Hallazgos del inventario (a revisar por el equipo, no corregidos aquí)

- **Duplicados exactos:** 25 grupos / 120 ficheros. Las cachés de texturas van por ruta, así que cada copia se sube a
  la GPU otra vez (~19,4 MB de VRAM duplicada en los grupos totalmente cargados; la mayoría son `tex_00.png` de
  256² repetidos 11-12 veces en `escape_pack/extended`). Deduplicar por hash en el cargador sería un cambio de C++.
- **70 ficheros (34,2 MB) no se cargan nunca:** 64 sin referencias y 6 solo referenciados por directivas MTL que ningún
  cargador lee (`map_Bump`, etc.). En el bundle Quest de la escena principal solo hay 1 así
  (`models/imatges/Material.005_normal.png`, 3,2 MB).
- **WebP:** 6 ficheros `.webp` en `models/Marc/textures`, ninguno referenciado (cada uno tiene su `.png` hermano, que es el que usa el MTL); SOIL2/stb no los decodifican.
  No se han borrado: `Low_Poly_Plant_PottedPlants_BaseColor.webp`, `..._Normal.webp`, `..._Normal_png_001.webp`,
  `..._Roughness.webp`, `peashooter_D.webp`, `tomato_albedo2.webp`.
- **Referencias rotas (corregido):** `models/Marc/cajaFuerteAbierta.mtl` apuntaba a `C:/Safe_*.png`. Los cinco mapas
  (BaseColor, Roughness, Metallic, Alpha, Normal) existen en `models/Marc/textures/Safe_*.png` y `cajaFuerteCerrada.mtl`
  ya usa esas rutas relativas; ahora `cajaFuerteAbierta.mtl` también. Ninguna escena instancia ese modelo.
  `Safe_Emission.png` no tiene directiva MTL y sigue sin referencia.
- **Casi duplicados:** 8 grupos por hash perceptual 8×8; poco fiable en imágenes lisas (normales), tratarlos como
  pistas, no como hechos. Pares claros: `Metal050C_1K`/`_512`, `wood_table_worn_diff_1k`/`_512`,
  `skybox/*.png` frente a `skybox/skybox_dark/*.png`.
