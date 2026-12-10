# Interruptores de optimización (para comparar rendimiento)

Todo se puede activar o desactivar sin tocar código. Salvo que se indique, el valor por defecto es el
aspecto aprobado. Estado de validación: **compilado y probado en headless; ninguna comparación visual ni de
rendimiento está hecha**: la hace una persona con esta guía.

## Iluminación (escritorio)

Variable de entorno `ENTORNVGI_LIGHT_MASK` (entero o `0x..`), leída al arrancar. Cada bit **quita** ese trabajo.

| Valor | Efecto |
|---|---|
| `0` (por defecto) | Todo activo. Si hay rejilla válida se usa; si no, camino exacto por fragmento. |
| `256` (`0x100`) | Ignora la rejilla horneada: rayos en vivo, como en master. **Es el A/B principal de V2.** |
| `1` | Sin luminarias de escena | 
| `2` | Sin sonda de rebote |
| `4` | Sin oclusores directos |
| `8` | Una sola muestra de área |
| `16` | Sin sombra de linterna |
| `32` / `64` | Sin normal map / sin especular |
| `128` | Sin oclusores de portales (puertas) |

Los bits se suman (por ejemplo `0x180`). `0` en un build sin la variable = comportamiento original.

- Caché de la rejilla: `ENTORNVGI_LIGHT_CACHE_DIR=<carpeta>` la cambia; `ENTORNVGI_LIGHT_CACHE_DIR=off` desactiva el disco
  (hornea cada arranque en segundo plano). Por defecto `cache/lightvis/` relativo al directorio de trabajo. Se invalida sola si cambia
  la geometría o las luces; borrar la carpeta fuerza un nuevo horneado.
- Política de ranuras: `ENTORNVGI_LAMP_SLOTS=nearest` elige las 13 luminarias más cercanas (por defecto: orden de la escena).

Ejemplo (PowerShell): `$env:ENTORNVGI_LIGHT_MASK="0x100"; .\build\windows-release\bin\EntornVGI.exe`

## Texturas (escritorio)

El perfil se aplica a la copia de ejecución `bin/assets`; `assets/` nunca se modifica. Hay que reiniciar el juego.

- En configuración: `-DENTORNVGI_OPTIMIZE_TEXTURES=ON|OFF` y `-DENTORNVGI_TEXTURE_PROFILE=conservative|ps1|off`.
- Sin recompilar, cambiar de perfil sobre un build ya hecho:
  `python tools/texture_optimize.py --profile <conservative|ps1|off> --runtime-dir build/windows-release/bin/assets`
  (`off` restaura los originales). Es incremental y determinista.
- Un nuevo `run-windows.ps1` / build vuelve a ejecutar el paso con el perfil de la caché de CMake.
- No hay selector en el menú gráfico: exigiría cambiar assets y reiniciar; se decidió no hacerlo.
- Caché GPU compartida (duplicados): siempre activa; no tiene interruptor. Para descartarla en una comparación hay que
  volver al commit anterior a `feat/gpu-texture-cache` (ver `docs/texture-optimization/GPU_CACHE.md`).

## Quest

- Texturas del paquete: `gradlew -p android :app:assembleLocalDebug -PquestTextureProfile=conservative|ps1|off`;
  `-PquestOriginalTextures=true` empaqueta los originales sin optimizar.
- ASTC/KTX2: se usa un sidecar `<imagen>.ktx2` solo si existe, es válido y el visor soporta ASTC; si no, imagen original.
  Generarlos requiere `toktx` (ver `docs/texture-optimization/QUEST_ASTC.md`); sin él no hay sidecars.
- Rejilla de visibilidad: en el visor `adb shell setprop debug.escapetheuab.bakedlighting 0` (apagar) / `1` (encender).
  Para enviar la rejilla en el APK: `LightVisBake --scene assets/scenes/aula_informatica_calibrada.json --out assets/lightvis`
  antes de empaquetar (ver `QUEST.md`). Sin ella hornea en segundo plano.
- Todo esto sigue sin validar en hardware.

## Comparación sugerida (a mano)

1. Iluminación: misma pose y `0` frente a `0x100`.
2. Texturas: mismo build con `conservative`, `ps1` y `off` (comando de arriba), mirando memoria de vídeo y carga.
3. Quest: `-PquestOriginalTextures=true` frente a por defecto; `bakedlighting 0` frente a `1`.
