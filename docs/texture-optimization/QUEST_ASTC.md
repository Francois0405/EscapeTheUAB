# Quest: texturas ASTC en KTX2 (sidecars)

Estado: **implementado, compilado y probado con pruebas unitarias; no validado en el visor.** Ninguna medida de
rendimiento, memoria ni calidad visual se ha hecho en hardware. Las decisiones de formato vienen de
[FORMATS.md](FORMATS.md).

## Diseno

- Cada textura elegible puede tener un fichero hermano `<imagen>.ktx2` (por ejemplo `wall.png.ktx2`, junto a
  `wall.png`). Las rutas de JSON, OBJ y MTL no cambian.
- Contenedor KTX2 **sin supercompresion**, ASTC LDR UNORM/SRGB 4x4 a 8x8 (el codificador solo genera 6x6 y 4x4).
  Albedo: ASTC 6x6 **sRGB**. Normales: ASTC 4x4 **lineal** (los normal maps nunca se suben como sRGB).
- Cadena de mips completa generada offline. Se sube con `glCompressedTexImage2D` por nivel; no hay decodificacion
  stb ni `glGenerateMipmap` para esas texturas.
- El tope de 2048 px se mantiene: si el sidecar es mayor, se saltan los niveles superiores (no se recodifica).
- Piezas:
  - `src/platform/android/Ktx2Parser.h`: parser puro (sin GL), con comprobacion de limites; rechaza cabeceras
    hostiles, supercompresion, cubos/arrays/3D, formatos que no sean ASTC LDR, niveles fuera del fichero y tamanos
    que no cuadran con el numero de bloques.
  - `src/platform/android/QuestAstcTexture.{h,cpp}`: deteccion de `GL_KHR_texture_compression_astc_ldr` (o GLES 3.2),
    lectura del sidecar (hilos de decodificacion) y subida (hilo de render).
  - `QuestSceneRenderer.cpp`: solo el punto de decodificacion/subida de texturas.
  - `tools/quest_astc.py` (codificador), `tools/quest_ktx2.py` (validador y generador de fixtures),
    `tools/package_quest_assets.py` y `tools/quest.py verify_apk`.

## Requisitos y matriz de caida

| Situacion | Resultado |
|---|---|
| Visor con ASTC LDR (Quest 3, GLES 3.2) y sidecar valido | ASTC; log `Quest GLES texture ready: ... ASTC 6x6` |
| Sin extension ni GLES 3.2 | Imagen original/optimizada (stb), un log al inicio |
| Falta el `.ktx2` | Imagen original, sin log |
| `.ktx2` corrupto, truncado, con formato o supercompresion no soportados | Imagen original; aviso unico por fichero |
| Sidecar sRGB para una textura lineal (o al reves) | Imagen original; aviso unico |
| `glCompressedTexImage2D` da error GL | Se borra la textura y se decodifica la imagen original |
| `.ktx2` mayor de 64 MB | Ignorado |

## Empaquetado

`tools/package_quest_assets.py` ahora, por defecto:

1. Genera texturas optimizadas con `tools/texture_optimize.py` (si no existe o falla, empaqueta los originales con
   aviso). En esta rama el optimizador reduce el bundle de 56,4 MB a 42,5 MB (medido al empaquetar; no es un dato de
   VRAM ni de carga).
2. Incluye `<imagen>.ktx2` desde `build/textures-astc` (o `--astc-sidecars`) **solo si** su `sourceSha256` coincide
   con la textura que se empaqueta y su hash coincide con `astc-manifest.json`; si no, lo descarta con aviso.
3. Escribe `asset-index.json` (con `kind` por fichero; el esquema de `bundleSha256` no cambia) y, fuera de los assets
   del APK, `packaging-manifest.json` con `kind` (`original`, `optimized`, `astc-sidecar`) y los hashes de origen.

`--originals-only` empaqueta exactamente lo de antes (mismo `bundleSha256`; comprobado contra la version anterior del
script). `-PquestOriginalTextures=true` hace lo mismo desde Gradle. El empaquetado es determinista.

`verify_apk` (llamado por `tools/quest.py`) exige que cada fichero coincida con el indice, el manifiesto y:
original -> el fuente actual; optimizado -> que el fuente actual sea el del que se derivo; sidecar -> que derive
de la textura empaquetada a su lado y que sea un KTX2 valido. Sin manifiesto solo acepta originales. Faltantes,
corruptos u obsoletos fallan.

## Codificador

`python tools/quest_astc.py [--textures build/textures-optimized] [--out build/textures-astc]` usa **Khronos `toktx`
>= 4.3** (`--encode astc`). Es incremental por hash (fuente + ajustes + version de la herramienta), valida cada salida
con el mismo criterio que el runtime y solo procesa lo que la politica de `tools/texture_policy.json` declara
elegible (denegar por defecto: fotos, pistas, UI, rostros y skybox no se comprimen). Normales: las referenciadas como
`normalTexture` en la escena o con nombre `normal/nrm/...`. Si no hay `toktx`, informa y termina sin error
(`--require-tool` lo convierte en error 2).

Estado de la herramienta: **no hay `toktx` ni `astcenc` en esta maquina y no se descargo ninguno** (no se pudo
verificar una firma o suma publicada por el proyecto). La linea de comandos de `toktx` esta escrita a partir de su
documentacion y **no se ha ejecutado**; la logica del codificador se probo con un ejecutor simulado que escribe
fixtures KTX2 hechos a mano (bloques ASTC de extension vacia, generados por script, sin material de terceros).
Revisar `--assign_primaries` y la orientacion de filas con la version real.

## Comandos (Mac del propietario)

```sh
# 1. (una vez) instala KTX-Software (toktx) tu mismo y comprueba la version
toktx --version
# 2. texturas optimizadas y sidecars ASTC
python3 tools/texture_optimize.py --out build/textures-optimized
python3 tools/quest_astc.py --textures build/textures-optimized --toktx "$(command -v toktx)"
# 3. compilar y empaquetar (el .gradle usa optimizadas + sidecars por defecto)
python3 tools/quest.py --no-install          # ejecuta verify_apk al terminar
# solo originales:  (cd android && ./gradlew -PquestOriginalTextures=true :app:assembleLocalDebug)
# 4. verificar un APK existente con su manifiesto
python3 -c "import sys; sys.path.insert(0,'tools'); import quest; quest.verify_apk(quest.DEFAULT_APK)"
```

Pasar de `--no-install` a instalar queda a cargo del propietario (ADB y Developer Mode).

## Que esta verificado

| Nivel | Detalle |
|---|---|
| Implementado | parser, subida GLES, codificador, empaquetado, verify_apk |
| Prueba unitaria (escritorio) | `Ktx2ParserTests` (C++, compilado con g++ de MSYS2; registrado en CTest, no ejecutado por CTest aqui), `tests/test_quest_astc.py`, `test_package_quest_assets.py`, `test_texture_optimize.py` |
| Compilado | `QuestAstcTexture.cpp` y `QuestSceneRenderer.cpp` con NDK 27 clang; `:app:assembleLocalDebug` completo (sin red, con las caches existentes) y `verify_apk` sobre ese APK |
| No verificado | `toktx` real; que el driver del Quest acepte los ficheros; calidad visual; tiempo de carga; memoria; el APK en el visor; las 17 luces/render con texturas ASTC |

Nota: el APK construido aqui lleva texturas optimizadas pero **sin sidecars** (no hay codificador), asi que la ruta
ASTC no se ejercito ni siquiera en compilacion de extremo a extremo.

## Comprobaciones manuales pendientes

1. Calidad visual: comparar capturas con y sin sidecars (paredes, suelo, techo; ASTC 6x6 puede mostrar bloques en
   degradados suaves; si molesta, pasar esas a 4x4 en `classify`).
2. Tiempo de carga: lineas `Quest GLES texture ready` y el total de carga (antes: 793 ms con decodificacion
   paralela y tope 2048).
3. Memoria de texturas (`MB` en el log) y tamano del APK (los sidecars lo hacen crecer, ver FORMATS.md).
4. Normales con 4x4 lineal: iluminacion correcta con las 17 luces (sin cambiar shaders).
5. Reiniciar con un `.ktx2` borrado/corrompido a proposito para ver la caida a la imagen original.
