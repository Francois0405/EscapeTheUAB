# Decisiones (opción conservadora elegida en cada caso)

| # | Decisión | Motivo |
|---|---|---|
| D1 | Denegar por defecto: solo `textures/materials/**` y `models/escape_pack/**` son elegibles. | Fuera de ahí no se puede clasificar con seguridad (fotos, texto, rostros, assets de terceros sin revisar). |
| D2 | Imágenes embebidas en GLB protegidas. | Reescribir el contenedor GLB queda fuera del alcance y arriesga animaciones/colisiones. |
| D3 | Superposición en vez de copia completa: solo se escriben los ficheros reducidos (`--copy-unchanged` para carpeta autosuficiente). | Menos disco, diff claro de qué cambia, aplicación reversible. |
| D4 | Misma ruta, nombre y extensión que el original. | JSON de escena y MTL son contrato; no se probó que los cargadores admitan otro formato con el mismo nombre. |
| D5 | Densidad de referencia 512 px/m, objetivos {256, 512, 1024} y tope 2048. | 512 px/m evita ampliación visible a ~1,5 m a 1080p; 2048 es el tope que Quest ya aplica. Todo en JSON, modificable. |
| D6 | Con material de escena se toma el peor caso entre tiling de mundo (escritorio) y UV del OBJ (Quest sin textura de escena). | Cubrir ambos renderizadores sin subestimar. |
| D7 | Textura del MTL de un objeto con `material.texture` de escena: se usa `tileSize` como tamaño visible (es solo reserva). | Si la textura de escena falla al cargar, se ve la del MTL con ese tiling. |
| D8 | Tamaño visible desconocido: nunca se reduce salvo el tope 2048 (paridad con Quest). | "No adivinar". |
| D9 | `visual_risk: alto` se permite (pared/suelo/techo a 2048) pero queda marcado, y todo es opt-in. | Quest ya muestra esas texturas a 2048; la comparación visual de escritorio la decide una persona. Poner `cap_target: 4096` en la política los deja intactos. |
| D10 | Albedo en luz lineal con alfa premultiplicado; normales con renormalización; JPEG q95 4:4:4. | Evita oscurecer detalles y halos de alfa; mantiene vectores unitarios. |
| D11 | Sin deduplicación de ficheros ni conversión de formato en esta fase. | Rutas son contrato; los formatos comprimidos necesitan cargador nuevo (ver [FORMATS.md](FORMATS.md)). |
| D12 | Cálculo de tamaño visible por triángulo (valor singular máximo del jacobiano UV -> mundo) y máximo sobre instancias. | Independiente de la rotación; conservador. |
| D13 | Prueba en Python (`tests/test_texture_optimize.py`, junto a `test_package_quest_assets.py`), sin CMake ni CTest. | No se tocó C++, así que no se compila ni se ejecuta CTest; los scripts no están en CTest, se invocan con `python -m unittest`. |
| D14 | `--texture-overlay` en `package_quest_assets.py` solo sustituye `.png/.jpg/.jpeg` y no se activa desde Gradle. | Aditivo; el bundle por defecto no cambia. `verify_apk` no se modifica (fichero compartido). |
| D15 | Clasificación por nombre con palabra completa (`text` no casa con `textures`, `map` no casa con `maple`). | Evita falsos positivos que ocultarían candidatos, manteniendo protección por defecto. |
| D16 | VRAM estimada como RGBA8 con cadena de mips (4/3), tanto en escritorio como Quest, sin sRGB ni compresión. | Es lo que suben los cargadores. No se midió con herramienta de GPU. |
| D17 | La carga de un OBJ que ninguna escena instancia es solo "posible": no se reduce (`skipped`) y no cuenta en los ahorros. | Podría no cargarse nunca (afecta a `suelo_laboratorio.jpg`); no se adivina. |
| D18 | Cada ejecución borra de la carpeta de salida lo que ya no es `reduce` (salvo con `--copy-unchanged`); `restore` repone todo fichero del manifiesto cuyo hash difiera del original. | Un cambio de política (p. ej. `cap_target: 4096`) no debe dejar texturas antiguas que `--texture-overlay` o `apply` seguirían usando. Hay pruebas. |
| D19 | El inventario añade la columna `class` (rostro-hirity, foto-pista-puzzle, ui-menu, skybox, imagen-embebida-GLB, posible-texto-rotulo-foto, material-pbr-*, escape_pack-*, otra-sin-clasificar). | Orientativa; manda la política. |
| D20 | `conservative` es el perfil por defecto (4096 a 2048 aprobado por el propietario); `ps1` es opcional y sin aprobación visual; `off` no reduce. | El propietario elige `ps1` tras mirar `build/texture-compare/`. |
| D21 | `ps1`: 192 px/m (360 p, 60 grados), tope 1024, acepta carga `posible`. Fuera de `ps1`, solo la carga confirmada. | Tamaño desconocido solo recibe el tope; una textura `posible` mal reducida solo afecta si se carga. |
| D22 | Nuevas rutas elegibles: `models/Marc/textures/pinetree_albedo.tga.png` y `safe_*.png`. No se abren `models/items/**` (objetos sostenidos y vistos de cerca, p. ej. `key.png`) ni `evelina_*` (personaje, posible rostro). | Denegar por defecto. |
| D23 | El paso de compilación usa `--soft` y no añade `FATAL_ERROR`; sin Python/Pillow/numpy avisa y deja los originales. | La compilación nunca debe fallar por esto. |
| D24 | `bin/assets` se sincroniza comparando tamaño y hash con lo esperado por el manifiesto; cambiar de perfil restaura los originales. | `copy_if_different` solo repone el original si cambia la fuente. |
| D25 | MTL de `cajaFuerteAbierta`: rutas relativas a los `Safe_*.png` existentes (como `cajaFuerteCerrada.mtl`). | Sin inventar ficheros; todas existían. |
