# Integración con perfiles y rutas de recursos

## Cómo se elige hoy la calidad (leído en el código)

- **Aspecto/retro:** `src/rendering/RetroSettings.h`, preset oficial `PSX Classic`; `Original` y `Retro Cinematic`
  son alternativas de depuración. Afecta a efectos de postproceso, **no a la resolución de las texturas**.
- **Texturas:** no existe hoy un perfil de calidad de texturas en escritorio. En Quest hay un tope fijo de 2048 px
  (`kMaxTextureSize`).
- **Rutas de recursos:**
  - `ENTORNVGI_SOURCE_ASSETS_DIR` = `<repo>/assets` (definida con `set()` en `src/CMakeLists.txt`; se inyecta como
    definición de compilador; **`-D` en la línea de comandos no la sobrescribe**). La usan el editor, el audio y la UI.
  - `ENTORNVGI_RUNTIME_ASSETS_DIR` = `<build>/bin/assets`. El paso de compilación copia todo `assets/` allí con
    `copy_if_different`. Las texturas se cargan relativas al JSON de escena que, en juego, se supone en la copia de ejecución (no verificado);
    `ui/hand.png` y el skybox se cargan por `./assets/...` relativo al directorio de trabajo.
  - Quest: `tools/package_quest_assets.py` (invocado desde `android/app/build.gradle`) construye el bundle y su índice
    con hashes; `tools/quest.py:verify_apk` comprueba que cada fichero del APK coincide con el **fuente** en `assets/`.

## Lo implementado (pequeño, seguro, sin tocar C++)

- **Escritorio:** `tools/texture_overlay.py apply|restore` copia las texturas optimizadas sobre `bin/assets` (copia de
  ejecución, nunca `assets/`) y las restaura desde `assets/`. Se niega a escribir dentro del árbol fuente. Comportamiento
  por defecto sin cambios. Limitación: la siguiente compilación vuelve a copiar los originales (por `copy_if_different`),
  hay que repetir `apply`.
- **Quest:** `package_quest_assets.py --texture-overlay <carpeta>` sustituye los bytes de las imágenes que existan en
  la superposición antes de calcular hashes e índice. Sin la opción, el resultado es el mismo que antes (hay prueba).

## Hecho en esta rama (escritorio)

El punto 1 de la lista siguiente se resolvió de otra forma: `cmake/TextureOptimization.cmake` añade el destino
`optimize_textures`, que sincroniza `bin/assets` (copia de ejecución) con la salida del generador tras el paso de
copia. `texture_overlay.py` sigue funcionando como anulación manual. Gradle/Quest sigue como se describe abajo; la CLI
estable para Q1 está en [README.md](README.md).

## Lo que falta y solo se propone (ficheros que no son claramente míos)

1. **CMake (`src/CMakeLists.txt`):** añadir una opción `ENTORNVGI_TEXTURE_OVERLAY_DIR` (vacía por defecto). En el bucle
   que genera los `add_custom_command` de copia, si la opción no está vacía y existe
   `${ENTORNVGI_TEXTURE_OVERLAY_DIR}/<ruta relativa>`, usar ese fichero como origen. Así `-DENTORNVGI_TEXTURE_OVERLAY_DIR=build/textures-optimized`
   sobrevive a las compilaciones y no hace falta `texture_overlay.py`. Sin la opción, nada cambia.
2. **Gradle (`android/app/build.gradle`) y `tools/quest.py:verify_apk`:** pasar `--texture-overlay` solo con una
   propiedad explícita (por ejemplo `-PtextureOverlay=...`), y hacer que `verify_apk` compare contra el fichero de la
   superposición cuando esa propiedad esté activa. Hoy `verify_apk` fallaría ("APK asset differs from source") con un
   bundle superpuesto, por diseño.
3. **Perfil de calidad de texturas** (más adelante): un ajuste `Texture quality = Full | Optimized` junto a los ajustes
   gráficos existentes que elija el directorio de texturas en tiempo de ejecución. Requiere C++ en `src/app` y en el
   cargador y debe ir después del trabajo de iluminación en curso.
4. **Cargadores:** `loadIMA_SOIL` y el cargador OBJ no reutilizan texturas duplicadas por contenido (25 grupos exactos
   en el inventario). Una caché por hash de contenido sería una mejora de C++ independiente de esta rama.
