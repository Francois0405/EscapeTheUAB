# Validación: qué está probado y qué no

## Hecho y comprobado (máquina de desarrollo, Python 3.12, Pillow 13.0.0, numpy 2.5.5)

| Comprobación | Resultado |
|---|---|
| `python -m unittest tests/test_texture_optimize.py` (7 pruebas, árbol sintético) | OK (también con `-W error::ResourceWarning`) |
| `python -m unittest tests/test_package_quest_assets.py` (existente, 12 pruebas) | OK, tras tocar `package_quest_assets.py` |
| Manifiesto y ficheros de salida idénticos byte a byte en dos ejecuciones (sobre `assets/` reales, con la carpeta de salida borrada entre ellas, y en una ejecución incremental) | `cmp` idéntico |
| Ejecución incremental: segunda pasada recalcula 0 de 6 ficheros | sí |
| Originales intactos | la escritura solo ocurre en `build/textures-optimized` (ignorada por Git); `git status` sin cambios en `assets/` |
| Normales: salida de módulo 1 +- 0,03 (cuantización 8 bits) | prueba automática |
| Texturas protegidas: sin salida (o idénticas con `--copy-unchanged`) | prueba automática |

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
| `models/escape_pack/arquitectura/suelo_laboratorio.jpg` | 4096² a 2048² | desconocido | suelo del laboratorio |
| `textures/materials/dark_brick_wall_diff_1k.jpg` + `..._nor_gl_1k.jpg` | 1024² a 512² | bajo | ladrillo oscuro (baldosa de 1 m), relieve del normal map |

Procedimiento (escritorio; ajuste `<carpeta-build>` al preset usado, p. ej. `build/windows-debug`):

```powershell
.\run-windows.cmd -Configuration Release -NoRun
$env:ENTORNVGI_RETRO_CAPTURE = "$PWD\capturas-originales"; <ejecutable de bin\>          # capturas de referencia
python -I tools/texture_optimize.py
python -I tools/texture_overlay.py apply --runtime <carpeta-build>/bin/assets
$env:ENTORNVGI_RETRO_CAPTURE = "$PWD\capturas-optimizadas"; <ejecutable de bin\>
python -I tools/texture_overlay.py restore --runtime <carpeta-build>/bin/assets
```

Comparar las dos carpetas a mano. Un arranque normal reescribe `retro_settings.ini` al salir (ver `AGENTS.md`): no
sobrescribir el de otra persona.

Si alguna reducción de riesgo alto se ve peor, poner `"cap_target": 4096` en `tools/texture_policy.json` y regenerar:
las tres de 4096² quedan sin tocar. Las texturas protegidas **no** se han analizado visualmente; si se quiere ampliar
el alcance a `models/Marc/**`, `escoba_textures` o `items`, hay que abrirlas una a una antes.
