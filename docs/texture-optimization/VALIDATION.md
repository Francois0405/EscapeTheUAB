# Validación: qué está probado y qué no

## Hecho y comprobado (máquina de desarrollo, Python 3.12, Pillow 13.0.0, numpy 2.5.5)

| Comprobación | Resultado |
|---|---|
| `python -m unittest tests/test_texture_optimize.py` (10 pruebas, árbol sintético; incluye cambio de política sin salidas obsoletas y `restore` tras cambio de política) | OK (también con `-W error::ResourceWarning`) |
| `python -m unittest tests/test_package_quest_assets.py` (existente, 12 pruebas) | OK, tras tocar `package_quest_assets.py` |
| Manifiesto y ficheros de salida idénticos byte a byte en dos ejecuciones (sobre `assets/` reales, con la carpeta de salida borrada entre ellas, y en una ejecución incremental) | `cmp` idéntico |
| Ejecución incremental: segunda pasada recalcula 0 de 5 ficheros | sí |
| Originales intactos | la escritura solo ocurre en `build/textures-optimized` (ignorada por Git); `git status` sin cambios en `assets/` |
| Normales: salida de módulo 1 +- 0,03 (cuantización 8 bits) | prueba automática |
| Texturas protegidas: sin salida (o idénticas con `--copy-unchanged`) | prueba automática |

## Añadido en `feat/texture-pipeline-integration`

| Comprobación | Resultado |
|---|---|
| `PYTHONPATH=. python -m unittest tests.test_texture_optimize` (22 pruebas: perfiles, protegidas en todos los perfiles, determinismo, `sync_runtime`, CLI y `--soft`, MTL sin rutas absolutas ni referencias a ficheros inexistentes, comprobación estática de CMake) | OK |
| `cmake/TextureOptimization.cmake` en un proyecto de prueba aparte (CMake y Ninja de `pip`, sin compilador): Python con Pillow genera y aplica; Python sin Pillow avisa y no crea el destino; segunda compilación recalcula 0 | OK |
| Compilación completa de `EntornVGI` con el nuevo paso | **NO realizada** (no hay CMake/vcpkg/MSVC en esta máquina de trabajo). Solo se comprobó el módulo en aislamiento |

## NO verificado

- **Ninguna validación visual.** No se comparó ninguna captura. No se ha mirado ninguna imagen reducida.
- No se compiló ni se ejecutó el juego (no se cambió C++), no se midió VRAM real ni tiempo de carga.
- No se probó el overlay en escritorio dentro del juego, ni el bundle Quest superpuesto en APK/visor, ni `verify_apk`
  con superposición (fallaría por diseño, ver [INTEGRATION.md](INTEGRATION.md)).
- No se verificó que stb/SOIL2 decodifiquen los JPEG/PNG que escribe Pillow (son baseline/PNG estándar; se espera
  que sí, falta probar en el juego).
- Las cifras de VRAM son estimaciones (RGBA8 + mips); la de Quest no concilia con los 183 MB medidos.
- La clasificación de "protegida por nombre/ruta" no sustituye a una revisión humana de las imágenes.
- Soporte real de formatos comprimidos en macOS/Quest/Windows: solo por conocimiento general ([FORMATS.md](FORMATS.md)).

## Revisión humana necesaria (Carlos)

Texturas reducidas, ordenadas por riesgo (el original está en `assets/`, la copia en `build/textures-optimized/`):

| Textura | Cambio | Riesgo | Qué mirar |
|---|---|---|---|
| `models/escape_pack/arquitectura/pared.jpg` | 4096² a 2048² | alto | paredes de acabado en pasillos/ventanas: nitidez de cerca, repetición |
| `models/escape_pack/arquitectura/techo.jpg` | 4096² a 2048² | alto | techo del aula |
| `models/escape_pack/arquitectura/suelo.jpg` | 4096² a 2048² | alto | suelo (laboratorio abandonado) |
| `textures/materials/dark_brick_wall_diff_1k.jpg` + `..._nor_gl_1k.jpg` | 1024² a 512² | bajo | ladrillo oscuro (baldosa de 1 m), relieve del normal map |

Procedimiento (escritorio; ajuste `<carpeta-build>` al preset usado, p. ej. `build/windows-debug`). Se verificó en el
código que el juego fija el directorio de trabajo en `bin/` (`SetWorkingDirectoryToAssetRoot`) y carga
`assets/scenes/aula_informatica_calibrada.json` de la **copia de ejecución**, por eso `apply` surte efecto. Pero
`run-windows.ps1` compila antes de ejecutar y `copy_if_different` repondría los originales: **lance
`<carpeta-build>\bin\EntornVGI.exe` directamente** después de `apply`, sin recompilar.

```powershell
.\run-windows.cmd -Configuration Release -NoRun
# capturas de referencia: ENTORNVGI_RETRO_CAPTURE=<carpeta> con el .exe de <carpeta-build>\bin
python -I tools/texture_optimize.py
python -I tools/texture_overlay.py apply --runtime <carpeta-build>/bin/assets
python -I -c "from PIL import Image; print(Image.open(r'<carpeta-build>/bin/assets/models/escape_pack/arquitectura/pared.jpg').size)"   # debe ser (2048, 2048)
# capturas optimizadas: mismo ENTORNVGI_RETRO_CAPTURE con otra carpeta, ejecutando bin\EntornVGI.exe sin recompilar
python -I tools/texture_overlay.py restore --runtime <carpeta-build>/bin/assets
```

Comparar las dos carpetas a mano. Un arranque normal reescribe `retro_settings.ini` al salir (ver `AGENTS.md`): no
sobrescribir el de otra persona.

Si alguna reducción de riesgo alto se ve peor, poner `"cap_target": 4096` en `tools/texture_policy.json` y regenerar:
las tres de 4096² quedan sin tocar (y la salida obsoleta se borra sola). Las texturas protegidas **no** se han analizado visualmente; si se quiere ampliar
el alcance a `models/Marc/**`, `escoba_textures` o `items`, hay que abrirlas una a una antes.
