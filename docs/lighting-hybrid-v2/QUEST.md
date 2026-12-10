# Hybrid Lighting V2 en Quest — rejilla de visibilidad horneada

Rama `feat/quest-baked-visibility` (desde `feat/lighting-hybrid-v2`). Complementa [DESIGN.md](DESIGN.md) (sección 6, «No hecho / siguiente»).
**Nada de esto se ha ejecutado en un visor.** Estado por nivel de evidencia:

| Nivel | Qué |
|---|---|
| Implementado | integración Quest (carga, subida progresiva, uniforms, invalidación), parcheador GLES puro, herramienta de horneado sin ventana |
| Compilado | tests de escritorio (MSVC, Debug); `:app:assembleLocalDebug` completo con NDK 27.3 (arm64-v8a, vcpkg `arm64-android`): APK generado, **sin instalar ni ejecutar** (sección 8) |
| Probado automáticamente (escritorio) | parcheador contra los `.vert/.frag` reales, clave del grid, ciclo de vida (enviado → caché → horneado), invalidación, tabla slot→canal |
| Validado a mano / en hardware | **nada** |

## 1. Qué se añade

Las mismas 8 texturas 3D RGBA8 que en escritorio (4 de visibilidad fina + 4 de rebote a media resolución, canales por lámpara), con los mismos nombres de sampler
(`uLightVis0..3`, `uLightBounce0..3`) y la tabla `uLightVisChannel[17]`. El shader compartido `assets/shaders/phong_shdrML.frag` **no se ha modificado**
(`git diff assets/shaders/` vacío): Quest activa su rama horneada inyectando `#define ENTORN_BAKED_LIGHTING` en el texto GLES.

| Pieza | Fichero |
|---|---|
| Parcheo GLSL 330 → GLSL ES 3.00 (función pura, testeada) | `src/rendering/GlesPhongPatch.h` |
| Fuente del shader nativo de Quest (movida para poder testear con el texto real) | `src/platform/android/QuestShaderSources.h` |
| Origen de la rejilla, invalidación, tabla slot→canal, hilo de horneado (puro, sin GL) | `src/rendering/BakedLightingController.h` |
| Subida a GPU, unidades, uniforms, comprobación de capacidades | `src/platform/android/QuestBakedLighting.{h,cpp}` |
| Generador sin ventana del grid enviado | `tools/lightvis_bake.cpp` (objetivo CMake `LightVisBakeTestTool`, ejecutable `LightVisBake`, solo escritorio; el nombre contiene «Test» para que `generate_vs_project.py` no lo meta en el proyecto del juego) |
| Tests | `tests/QuestBakedLightingTests.cpp` |

El código de horneado/caché (`LightVisibilityBake.h`, `LightVisibilityCache.h`, `SceneLightUniforms.h`) es el mismo que en escritorio; solo se añadió el parámetro
`maxWorkers` (por defecto 8: escritorio idéntico; el resultado es idéntico para cualquier número de hilos). Ya compilaba con el NDK (solo `<thread>`, `<filesystem>`, glm).

## 2. De dónde sale la rejilla (nunca bloquea el render)

Un hilo de trabajo, por este orden:

1. **Enviada**: `assets/lightvis/lightvis_<clave>.bin`, generada en escritorio. La clave es FNV-1a de (versión del horneador, parámetros, **bytes del JSON de la escena** con CRLF normalizado).
   No depende de floats hasheados en otra CPU/compilador (la clave por contenido de la caché de escritorio, `LightVisibilityKey`, sí lo haría y no coincidiría entre MSVC x64 y clang arm64).
   Al cargarla, Quest reescribe `lampKeys` desde las lámparas de la escena realmente cargada (mismo JSON = mismo orden) y comprueba `lampCount`.
2. **Caché local**: `<files>/lightvis-cache/` (hermana de `quest-content`; **nunca** dentro del bundle verificado por hash). Clave por contenido local. Solo se activa si la ruta de assets tiene la forma `.../quest-content/<digest>/assets`.
3. **Horneado en segundo plano**: 2 hilos de cálculo, `nice` 10 (heredado por los hilos auxiliares; **no verificado en el visor**), resultado a la caché.
4. Mientras no haya rejilla válida: `uBakedLighting = false`, camino exacto por fragmento (el de siempre).

Subida a GPU: **una textura por llamada a `DrawShared`** (≤ 2,8 MB cada una) y `uBakedLighting` pasa a `true` solo con las 8 residentes; luego se libera la copia en CPU.
Se guarda y restaura `GL_UNPACK_ALIGNMENT` (compartido con el cargador de texturas 2D) y se vuelve a `GL_TEXTURE0`.
El hilo es *detached* con copias de todo lo que lee: `Release()` no espera a un horneado en curso.

## 3. Particularidades GLES (verificadas solo por revisión + glslang, ver sección 8)

- Preámbulo: `precision highp sampler3D;` y `#define ENTORN_BAKED_LIGHTING`.
- El preámbulo de Quest define `#define texture(s, uv) gammaTexture(s, uv)`. Sin cuidado, las 8 lecturas 3D acabarían en `gammaTexture(sampler3D, …)`, que no existe (y aplicaría gamma a datos de visibilidad).
  Se añade antes de la macro la sobrecarga `vec4 gammaTexture(sampler3D, vec3)` que lee sin gamma. El test comprueba que está definida **antes** de la macro.
- Unidades: 0 textura de color, 1 normal map, 2 sombra de linterna, 3 libre, **4–11 rejilla**. Los sampler3D se fijan a 4–11 justo tras enlazar, aunque la rejilla acabe desactivada (un sampler3D en la unidad 0 junto a `texture0` invalida todos los draws).
- Texturas: RGBA8, `GL_LINEAR`, `CLAMP_TO_EDGE`, sin mipmaps.
- Muestreadores del fragment shader: 3 + 8 = 11 de los ≥ 16 garantizados. Se exige `GL_MAX_TEXTURE_IMAGE_UNITS ≥ 12` y `GL_MAX_3D_TEXTURE_SIZE ≥ dimensión máxima`; si no, la rejilla se desactiva con un log.
- `uLightVisChannel` (17 enteros) se sube con `glUniform1iv`.
- Si la variante horneada no compila/enlaza en el driver, se reconstruye el texto **exacto** previo y se registra el motivo: el cambio no puede dejar a Quest sin shader compartido.
- Interruptor para el A/B en el visor: `adb shell setprop debug.escapetheuab.bakedlighting 0` (por defecto activo) antes de arrancar.
- Autocomprobación de anclas: todas las sustituciones de `replaceOnce` son ahora **obligatorias**; si una deja de coincidir (p. ej. alguien edita el shader), el parcheador devuelve el nombre de la ancla, Quest lo registra y cae al shader nativo, y `QuestBakedLightingTests` falla en escritorio.
  Hallazgos al hacerlo: (a) la ancla multilínea de `portalBlocks` usa `\n`, así que un árbol de trabajo con CRLF (como el de Windows de este repo) la hacía fallar en silencio: el parcheador normaliza los finales de línea;
  (b) `inverse(viewMatrix)` ya no existe en el shader (muerta), se mantiene como opcional.
- Con `bakedLighting = false` el texto GLES es **idéntico byte a byte** al de antes de la refactorización (verificado una vez con un arnés que compila el código antiguo extraído de `HEAD`).

## 4. Invalidación (mismas reglas que escritorio; `BakedLightingController`)

| Cambio | Efecto |
|---|---|
| Color, intensidad, encendido/apagado, parpadeo | ninguno (uniforms de ejecución); test: ni se descarta ni se reconstruye |
| Lámpara nueva, movida o editada | su canal pasa a `-1` (camino exacto); el resto mantiene la rejilla; se lanza una reconstrucción |
| Oclusores estáticos | se descarta toda la rejilla; camino exacto hasta que llegue la nueva |
| Puertas animadas, linterna | siguen siendo prueba por fragmento en el shader |

En Quest las lámparas y los oclusores del shader se escriben **una sola vez, en `Load`** (el UBO de oclusores estáticos y los uniforms de los slots 4..). Por eso el grid describe una instantánea de la escena de `Load`
(`bakedLoadObjects`), que se entrega al controlador en el primer `DrawShared` y se libera; el juego puede mutar `scene_` después (interacción, puzle, puertas de red) y **no** debe llegar al grid ni disparar reconstrucciones.
La invalidación del controlador (tabla anterior) se prueba en escritorio y queda disponible para un futuro editor/recarga en Quest, pero hoy el grid vive todo el `Load`.
El horneado empieza en el primer dibujo con el shader compartido, no en `Load`: una sesión que nunca lo usa no paga CPU ni los 12 MB.
`PollJob()` y la subida a GPU se ejecutan en el hilo de render (`DrawShared`); `QuestSceneRenderer::Update` ya no toca el controlador. En `QuestEntry` `Update` y `Draw` son del mismo hilo principal.
El mapa slot→canal se deriva de la lista `sceneLights` realmente subida a los slots 4.., como en escritorio (`uploadedSlotKeys`).
Una reconstrucción **no** reutiliza el grid enviado (solo vale para la escena tal como se empaquetó).

## 5. Memoria (calculada con `LightVisBake` sobre `aula_informatica_calibrada.json`)

Rejilla fina 130×206×26 = 696 280 vóxeles de 0,2 m; rebote 65×103×13 = 87 035.

| | Bytes |
|---|---|
| 4 texturas finas RGBA8 (4 × 2 785 120) | 11 140 480 |
| 4 texturas de rebote RGBA8 (4 × 348 140) | 1 392 560 |
| **GPU total** | **12 533 040 (11,95 MiB)** |
| Fichero enviado (cabecera + datos) | 12 533 232 |

RAM transitoria: la misma cantidad en CPU mientras se sube (se libera tras la octava textura); un horneado propio necesita además ese volumen más la copia que escribe a la caché.
APK/instalación: +12,5 MB sin comprimir y su SHA-256 en la primera extracción. Las texturas 2D del juego no se han medido aquí. No hay cifras de rendimiento medidas en Quest.

## 6. Matriz de respaldo

| Situación | Resultado |
|---|---|
| Grid enviado válido | rejilla en cuanto termina la subida (~8 llamadas a `DrawShared`) |
| Sin fichero enviado / clave distinta (escena editada) | caché local; si no, horneado en segundo plano; camino exacto mientras tanto |
| Sin `quest-content` (ruta no estándar) | sin caché de disco; enviado o horneado en RAM |
| Caché corrupta/truncada/versión antigua | rechazada (cabecera, tamaño exacto, hash), se hornea |
| `GL_MAX_TEXTURE_IMAGE_UNITS < 12` o 3D demasiado grande | rejilla desactivada, log, camino exacto |
| La variante horneada no compila/enlaza | texto exacto previo, log |
| Una ancla del parcheo no coincide | shader nativo de Quest (como antes), log con la ancla |
| `setprop debug.escapetheuab.bakedlighting 0` | camino exacto (A/B) |
| Lámpara no horneada (más de 16, nueva, movida) / slots 0–3 / lámpara direccional | camino exacto, igual que escritorio |

## 7. Cómo regenerar el grid enviado

```
LightVisBake --scene assets/scenes/aula_informatica_calibrada.json --out assets/lightvis --threads 8
LightVisBake --scene assets/scenes/aula_informatica_calibrada.json --print-key
```

(`build/windows-debug/tests/LightVisBake.exe` tras `run-windows.cmd`.) No abre ventana ni contexto GL. `assets/lightvis/` está en `.gitignore`: el binario (~12 MB) **no se versiona**; se genera al empaquetar.
Hay que regenerarlo cuando cambie el JSON de la escena o `kLightVisibilityBakeVersion` (si no, la clave no coincide y Quest hornea/cachea por su cuenta).

**Pendiente de integración (no es mío: `tools/*.py`)**: `tools/package_quest_assets.py` solo recoge referencias de la escena, audio, subtítulos y los dos shaders. Para que el grid viaje en el APK hay que añadir en `collect_assets`, junto al bloque de shaders:

```python
    # Rejilla de visibilidad horneada (Quest): solo el fichero cuya clave coincide con la escena se usa; guarda uno.
    for grid in sorted((root / "lightvis").glob("lightvis_*.bin")):
        if grid.is_file():
            seen.add(grid.resolve(strict=True))
```

y ejecutar `LightVisBake` antes de `assembleLocalDebug`. **Hasta entonces el grid enviado no llega al visor y lo que se ejecuta es el horneado en segundo plano** (con caché tras la primera vez).

## 8. Verificaciones hechas aquí

- `QuestBakedLightingTests` (MSVC, Debug): PASS. `SharedRenderingTests`, `QuestObjParsingTests`, `SceneDoorsTests`: PASS. `SceneLoaderTests` falla igual que antes (ya documentado en AUDIT.md).
- Parcheador: baked=false idéntico al código previo; baked=true añade solo `precision highp sampler3D;`, `#define ENTORN_BAKED_LIGHTING` y la sobrecarga 3D.
- GLSL: `glslangValidator` no está instalado, pero el NDK trae `shader-tools/<host>/glslc`. Receta (solo valida sintaxis y tipos; **no es un compilador GLES 3.00 de un driver**):
  volcar el texto parcheado, cambiar `#version 300 es` por `#version 310 es` (glslang no acepta 300 es en modo SPIR-V) y ejecutar
  `glslc -fshader-stage=frag --target-env=opengl -fauto-map-locations -fauto-bind-uniforms -c fichero.frag -o salida.spv`. Resultado: fragment normal y horneado compilan sin errores; un identificador inexistente sí falla (control negativo).
  Las reglas propias de 300 es que 310 relaja no están cubiertas: revisadas a mano (`&` y `>>` enteros, array constructors `vec4[4](...)`, indexación dinámica de arrays y de uniform arrays en fragment, `textureLod` no usado).
- Quest nativo: `gradlew -p android :app:assembleLocalDebug` termina con BUILD SUCCESSFUL (NDK 27.3.13750724, CMake 3.30.5 del SDK, arm64-v8a, Release). Entorno usado, sin ficheros versionados ni rutas fijas:
  `ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT`, `ANDROID_HOME`/`ANDROID_SDK_ROOT` = `<raíz>/android-sdk`, **`ANDROID_NDK_HOME`** = `<raíz>/android-sdk/ndk/27.3.13750724` (lo exige el toolchain de vcpkg; sin él falla «Could not find android ndk»),
  `GRADLE_USER_HOME`, `VCPKG_ROOT`, `VCPKG_DOWNLOADS`, `VCPKG_DEFAULT_BINARIES_CACHE`, `JAVA_HOME` (JDK 17). Antes, `clang++ --target=aarch64-linux-android32 -std=c++20 -fsyntax-only` sobre las dos unidades tocadas: sin errores.

## 8b. Cambio de comportamiento a tener en cuenta (CRLF)

El parcheador normaliza los finales de línea. Antes, con un árbol de trabajo en **CRLF** (el de Windows en este repo, con `autocrlf`), la ancla multilínea de `portalBlocks` no coincidía, `toGles` devolvía texto vacío y Quest caía en silencio al shader nativo.
Con una APK construida en Windows, el shader compartido pasa a compilarse ahora donde antes no. Cualquier cifra de visor anterior «con shader compartido» tomada de una compilación Windows puede haber sido del shader nativo: no es comparable con la de esta rama.

## 9. Diferencias conocidas con el camino exacto actual de Quest (para el A/B)

- El camino exacto de Quest usa 1 muestra de área y 8 oclusores indirectos (`kDefaultAreaSamples`, `kDefaultIndirectOccluders`); la rejilla se hornea con 4 muestras y los 24 oclusores indirectos de escritorio. Esperable: rebote más cercano a escritorio que el actual de Quest y bordes de sombra algo distintos.
- Un valor de visibilidad 0 en la rejilla omite la lámpara aunque el centro fuese visible (con 1 muestra); los valores fraccionarios caen al camino exacto con las muestras de Quest.
- Diferencias residuales de escritorio (rebote horneado ligeramente más oscuro en paredes) aplican igual.

## 10. Comprobaciones manuales del propietario en el visor (pendientes)

1. Tiempo de carga con el grid enviado, con caché fría y con caché caliente (logcat `EntornVGI_quest`: «Baked lighting: grid … source N, built in … ms»; source 1 = enviado, 2 = caché, 3 = horneado).
2. Paridad visual rejilla vs. camino exacto en las mismas poses (`setprop debug.escapetheuab.bakedlighting 0` y reiniciar): bordes de sombra junto a vanos, rebote en suelos y paredes, lámparas apagadas/parpadeo, puertas abriéndose, linterna.
3. Tiempo de frame (GPU y CPU) con rejilla vs. sin ella; hitch durante la subida de las 8 texturas y durante un horneado en segundo plano (no debe verse).
4. Que el horneado en segundo plano no degrada el pose tracking/timing XR (prioridad `nice`).
5. Que no aparecen errores GL ni mensajes «anchor not found» / «compile failed» en logcat.

## 9. Revisión de seguridad: shader compartido, fallback y transparencia

**Cadena de fallback en Quest** (verificada leyendo el código y con el parche aplicado a los shaders reales en
`QuestBakedLightingTests`; no probada en el visor):
1. Se parchea `phong_shdrML.{vert,frag}` con `GlesPhongPatch.h` (todas las anclas son obligatorias; si una falla se
   registra por nombre). Si el parche, la compilación o el enlace de la variante con rejilla fallan, o si enlaza pero
   deja errores GL, se reconstruye el texto **exacto** (sin rejilla) y, si también falla, se usa el shader nativo de
   Quest (`Draw`). La rama «enlaza con errores GL» se añadió en esta revisión.
2. `uBakedLighting` solo se activa con las 8 texturas residentes y los límites del dispositivo cumplidos
   (`GL_MAX_TEXTURE_IMAGE_UNITS` ≥ 12, `GL_MAX_3D_TEXTURE_SIZE`). Mientras no haya rejilla, camino exacto.
3. `adb shell setprop debug.escapetheuab.bakedlighting 0` fuerza el camino exacto.

**Transparencia y early-outs del shader.** El alpha de un fragmento es `aValor / numMat`, acumulado por cada muestra
y término (difuso, especular) **aunque el término sea cero por sombra**. Revisión:
- Early-out de oclusión directa (`sampleCanContribute`): solo se salta el test de sombra; la acumulación de alpha
  queda intacta. Sin efecto en transparencia.
- Early-outs de la sonda de rebote: solo tocan `indirectLampAvailability`. Sin efecto.
- **Hallazgo y corrección:** el `continue` de la rejilla (`bakedLampVis <= 0`) saltaba también la acumulación de
  alpha, que el camino exacto sí realiza. Como los alphas de emisión/ambiente/difuso/especular pueden diferir, el
  alpha de materiales translúcidos podía cambiar según las luces ocluidas. Ahora, antes de ese `continue`, se suma
  lo mismo que habría sumado el camino exacto (`sampleCount` muestras × alpha difuso/especular). `sampleCount` se
  declara antes del bloque para que la ancla `LightSource[i].areaSource ? 4 : 1` del parche GLES siga siendo única.
- Pendiente: comprobar a ojo cristales/ventanas con y sin `ENTORNVGI_LIGHT_MASK=0x100`.
