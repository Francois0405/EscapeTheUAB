# Arquitectura nativa de EscapeTheUAB

Estado: 2026-12-01. Este documento describe el port nativo Quest y la arquitectura desktop. Las dependencias y referencias se identifican para que puedan explicarse y auditarse; consultar también `vcpkg.json`, `android/app/build.gradle` y `assets/licenses/README.md` antes de distribuir.

## Vista general

```mermaid
flowchart LR
  subgraph Desktop[Windows / macOS]
    DInput[Teclado, ratón, OpenXR]
    DAdapter[GLFW + OpenGL + desktop adapters]
    DInput --> DAdapter
  end
  subgraph Quest[Meta Quest: Android ARM64]
    QInput[Touch controllers + OpenXR actions]
    QAdapter[NativeActivity + EGL / GLES3]
    QInput --> QAdapter
    QHands[Quest runtime hand joints / FB mesh]
    QHands --> QAdapter
  end
  DAdapter --> Shared
  QAdapter --> Shared
  subgraph Shared[EscapeTheUAB C++ gameplay]
    Scene[Scene and resources]
    Game[Gameplay, interactions, doors, puzzles]
    Physics[Bullet physics]
    Scene --> Game
    Game --> Physics
  end
  Shared --> DRender[Desktop renderer]
  Shared --> QRender[Quest GLES renderer]
  DAdapter --> DNet[NetworkGame + ENet]
  DNet <-->|UDP 7777, protocol v2| Host[Desktop host: authority]
  QAdapter --> QNet[Quest shared NetworkSessionRuntime]
  QNet -. session runtime is wired; no Quest connect UI yet .-> DNet
```

Las plataformas comparten lógica y datos de juego donde los módulos existentes lo permiten. Cada adaptador aporta ventana/ciclo de vida, entrada y renderer. El host desktop conserva la autoridad multijugador. Quest ya instancia `NetworkGame`, crea `SessionContext`, obtiene poses solo con tracking válido y ejecuta `UpdateSession()` por frame. La interacción de puertas pasa por la autoridad cuando existe una sesión cliente. Sin una interfaz para proporcionar IP/rol e iniciar sesión, no hay una ruta de usuario para conectar; LAN Quest–Mac/Windows, replicación visible y reconexión no están validadas.

## Bibliotecas y referencias externas

| Componente | Versión en la configuración comprobada | Aporta | Licencia / uso en el proyecto |
|---|---|---|---|
| [Khronos OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source), especialmente `hello_xr` | Android loader Maven `1.1.65`; Windows vcpkg `openxr-loader 1.1.63` | API/loader OpenXR, ciclo de sesión y ejemplo oficial de referencia para aplicación XR. | El proyecto de Khronos publica el SDK bajo Apache-2.0; componentes concretos pueden tener avisos propios. El juego usa el loader/API; `hello_xr` es referencia, no código copiado en bloque. |
| [Meta OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK), `SampleXrFramework`, `XrHandsFB` y `XrHandsAndControllers` | Referencia consultada: release [`v85`](https://github.com/meta-quest/Meta-OpenXR-SDK/releases/tag/v85), commit `bbed2f2`; no fijada ni integrada en el APK. | Las muestras explican input Touch, `XR_EXT_hand_tracking`, malla articulada del runtime (`XR_FB_hand_tracking_mesh`) y seguimiento simultáneo opcional (`XR_META_simultaneous_hands_and_controllers`). El runtime proporciona joints/malla; no se copia un modelo de Meta al paquete. El manifiesto declara el permiso y la feature opcional requeridos para hand tracking, siguiendo [la guía nativa de Meta](https://developers.meta.com/vr/documentation/native/android/mobile-hand-tracking/) y [su matriz de compatibilidad](https://developers.meta.com/vr/essentials/app-compatibility/). | [Oculus SDK License Agreement](https://developer.oculus.com/licenses/oculussdk/), señalado por el [LICENSE.txt del SDK](https://github.com/meta-quest/Meta-OpenXR-SDK/blob/main/LICENSE.txt); distinto de Apache-2.0. No se incorpora su framework, código de muestra ni assets. La implementación consume extensiones OpenXR publicadas usando cabeceras/loader Khronos. |
| Bullet 3 | vcpkg manifest baseline `e456309491fd875487bf02b8a0dca76c1b1b00cc`; paquete instalado observado `3.25` (Windows) | Simulación, cuerpos rígidos, colisiones y raycasts usados por física/gameplay. | zlib; verificar los avisos incluidos antes de redistribución. |
| ENet | `1.3.18` (vcpkg) | Transporte fiable/no fiable sobre UDP para el protocolo existente. No decide autoridad ni reglas del juego. | MIT. |
| GLM | `1.0.3` (vcpkg) | Vectores, matrices, cuaterniones y operaciones matemáticas. | MIT. |
| cgltf | `1.15` (vendorizado en `third_party/cgltf/cgltf.h`) | Parser C de glTF 2.0/GLB. | MIT; conservar el aviso del archivo vendorizado. |
| Khronos OpenXR API Android | `org.khronos.openxr:openxr_loader_for_android:1.1.65` | Loader Android empaquetado como Prefab para enlazar el cliente nativo. | Avisos y licencia de la distribución Khronos correspondientes a ese paquete. |

Las versiones son evidencia de la configuración/build local de esta revisión, no una política automática de actualización. El baseline vcpkg fija las versiones efectivas por plataforma; el artefacto Android incluye Bullet, ENet y loader OpenXR. `stb` se usa para decodificar imágenes en la plataforma donde se habilita; su licencia está en sus avisos vendorizados.

## Código propio de EscapeTheUAB

- `src/gameplay/`, `src/physics/`, `src/scene/` y `src/networking/`: reglas, objetos, interacciones, colisiones y protocolo/autoridad del juego. Las bibliotecas no implementan estas reglas académicas.
- `src/vr/OpenXRManager.cpp` y `src/vr/VrView.h`: integración OpenXR desktop con el estado/render path existente.
- `src/platform/android/QuestEntry.cpp`: NativeActivity, sesión OpenXR Android, acciones/bindings, poses y puente a física, interacciones y `NetworkSessionRuntime` compartidos. El giro virtual transforma una vez cámara, aim poses, rayos y poses replicadas alrededor de la cabeza; la matemática de posición/orientación vive en `src/vr/VrSpaceTransforms.h` y se prueba sin hardware en `OpenXRTests`.
- `src/platform/android/QuestHandRenderer.*`: código propio que solicita la malla articulada al runtime mediante OpenXR, actualiza el skinning y la dibuja en GLES aplicando la misma transformación yaw de la cámara. Solo se habilita si están disponibles las extensiones requeridas; el seguimiento simultáneo con mandos Touch depende de la extensión Meta opcional. No contiene geometría provisional ni modelos redistribuidos.
- El permiso de hand tracking habilita acceso a poses/malla para representar las manos del jugador en la experiencia. La app no persiste esos datos ni los envía a servicios externos; la replicación de poses solo opera dentro de una sesión ENet iniciada por el usuario.
- `src/platform/android/QuestSceneRenderer.cpp` y `QuestAssets.cpp`: renderer GLES3 y carga/paquete de recursos Quest. Este renderer es un adaptador GLES propio, no una implementación completa del renderer desktop.
- Las texturas de color PNG/OBJ diffuse y GLB base-color se suben en formato `GL_SRGB8_ALPHA8`. GLES las decodifica a lineal para el shader de iluminación y codifica al escribir un attachment sRGB; OpenXR interpreta el formato sRGB del swapchain conforme a sus reglas de composición ([GLES 3.0.6, §3.8.16/§4.1.8](https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf), [OpenXR §10.1](https://registry.khronos.org/OpenXR/specs/1.0-khr/html/xrspec.html)). Se conservan colores de material y escala de luces. La compilación no sustituye la comparación visual en Quest.
- `src/rendering/GlbModel.*`: adaptación de datos GLB que requiere el renderer compartido, incluyendo materiales, UV y bytes de imágenes embebidas.
- `tools/package_quest_assets.py`, Gradle y CMake Android: empaquetado y construcción del APK local.

El APK candidato más reciente preservado es `build/quest-artifacts/app-local-debug-ed0ead3-srgb-color-textures.apk`, versión `0.1.0-dev`, 45,631,562 bytes, SHA-256 `95f90158b9e07d36a82234ac6491140151f52de896afe3dc8d5cd4049bb054b3`; el sidecar identifica el commit `ed0ead3adb8eaaec72c842ad05f0c3d40392cd2d` y registra hashes de los fuentes principales. Firma de desarrollo v2, ABI y manifest están verificados. ADB no enumera una Quest conectada; por ello esta corrección de color aún no tiene confirmación visual. Input, colisiones, manos y puertas tampoco tienen validación física nueva. El cliente LAN aún no se puede iniciar desde la app porque falta la UI de conexión.

## Alternativas evaluadas

- **Unity o Unreal:** descartados para este port porque duplicarían el gameplay C++ y cambiarían el motor, contra el alcance acordado.
- **Reemplazar Bullet, ENet, GLM o cgltf:** descartado; ya proporcionan exactamente física, transporte, matemática y parsing que el código requiere.
- **Adoptar `SampleXrFramework` entero:** no se justifica en esta fase. El proyecto ya tiene lifecycle OpenXR y render loop NativeActivity/GLES enlazados con sus módulos. Se consulta el framework y las muestras Meta como referencia para corregir integración de input/manos. Reemplazar el loop ahora ampliaría el riesgo; cualquier pieza reutilizada debe evaluarse por licencia, dependencias e integración incremental.
- **Copiar `hello_xr` como el juego:** descartado. Sirve de referencia para la secuencia OpenXR y diagnóstico mínimo; no sustituye escena, renderer, física, juego ni networking.
- **Modelo de manos empaquetado:** no se añade en este spike porque no se encontró un modelo propio con licencia de redistribución comprobada. Se solicita la malla que el runtime de Quest entrega a través de extensiones OpenXR de Meta; el renderer/skinning GLES es código propio y aún necesita validación física. La implementación no reutiliza el renderer de `SampleXrFramework`.

## Límites actuales

- Ventana/renderer desktop y NativeActivity/GLES son específicos de plataforma; el objetivo es compartir gameplay, no forzar un renderer idéntico.
- APK local Debug con firma de desarrollo; no es distribución. El artefacto preservado y sus metadatos están en `build/quest-artifacts/`.
- `assets/licenses/README.md` conserva recursos con derechos unresolved. No publicar APK/paquete con esos recursos hasta completar revisión.
- El renderer de manos compila, pero el runtime del Quest debe anunciar las extensiones y aún falta validar su escala, orientación, animación y coste en el visor. No se ha incorporado código/modelos de Meta.
- Multijugador Android parcial: se crea la sesión compartida, se envían poses rastreadas, corre `UpdateSession()` y las puertas consultan la autoridad. Falta UI VR de IP/rol/estado, iniciar y verificar una sesión desde la app, comprobar visualmente poses/objetos/puertas replicados y probar LAN Quest–Mac/Windows.
- Cualquier reutilización futura de Meta OpenXR SDK debe fijar tag/commit y documentar el acuerdo de licencia aplicable.

## Paridad visual PC–Quest: auditoría (2026-12-01)

Mismo commit y escena en ambos clientes: `assets/scenes/aula_informatica_calibrada.json`. El paquete Android se regenera desde `assets/` en cada build y el visor verifica el SHA-256 de cada archivo (`Quest asset bundle staged and SHA-256 verified`), así que los assets no están obsoletos; geometría, spawn, puertas y puzles salen del mismo JSON y de las mismas librerías C++ (`SceneLoader`, física, `InteractionRuntime`).

La diferencia está en el pipeline de imagen:

| Elemento | Escritorio (`RuntimeRenderer` + `phong_shdrML` + `RetroPostFX`) | Quest (`QuestSceneRenderer`, shader propio de ~20 líneas) |
|---|---|---|
| Iluminación | Phong completo: ambiente, difusa, especular, 17 luces con atenuación/foco/área, oclusores (UBO), indirecta hemisférica, suciedad, emisión de lámparas | Ambiente 0,20 + difusa de 17 luces con atenuación fija, compresión tipo Reinhard |
| Niebla | Exponencial desde 3 m (`fogDensity` 0,04) | No |
| Texturas | `nearestTextures` (PSX), emisión de textura | Lineal + mipmaps, tope 2048 px |
| Post-proceso PSX Classic | 360 p interna, 4 bits/canal, dither cromático Bayer 8, saturación 0,90, contraste 1,12, viñeta 0,10 | No (Quest no usa los efectos retro; las reglas de AGENTS.md exigen validarlos antes en XR/estéreo) |
| Linterna, polvo, bloom de lámparas, skybox | Sí | No |
| Objetos dinámicos y manos | Mismos datos físicos; viewmodel retro | Mismos datos; manos con malla del runtime |

Hallazgo medido: el shader real de escritorio **compila en OpenGL ES 3.00 en la Quest** con un preámbulo mínimo (`#version 300 es` + precisión). Solo exigió corregir en la fuente compartida `phong_shdrML.frag` una división `float / int` (`aValor / float(numMaterials)`), válida también en GLSL 330. El vertex shader compiló sin cambios. `package_quest_assets.py` incluye ya `phong_shdrML.{vert,frag}` en el paquete y `QuestSceneRenderer::Load` registra `Desktop shader probe: ... COMPILES` (sondeo; el renderer aún usa su propio programa).

Plan por hitos pequeños (sin segundo renderer ni migración del motor):

1. **Shader compartido en Quest:** sustituir `kFragmentShader` por `phong_shdrML` + preámbulo GLES; alimentar los uniformes (`LightSource[]`, `material`, matrices, oclusores, niebla) desde una función común extraída de `RuntimeRenderer`. Medir con `Quest perf:` (hoy GPU 3,5 ms y CPU 2,4 ms de 13,89 ms: hay margen).
2. **Configuración compartida:** usar `retro::Settings` (`RetroSettings.h`, cabecera pura) con un perfil Quest (texturas, niebla, `nearestTextures`) en lugar de constantes propias.
3. **Post-proceso retro en VR:** dither/cuantización/viñeta como paso por ojo solo tras validarlo en estéreo (regla de AGENTS.md); resolución interna del perfil Quest.
4. **Cargador común de materiales/texturas** (MTL, `material.cpp`) y caché de recursos GPU, sustituyendo el parser MTL/OBJ propio de Android.
5. Evaluación de dependencias: ninguna es necesaria para el hito 1 (glslang/SPIRV-Cross solo si aparecen más incompatibilidades GLSL; bgfx/ANGLE/gl4es/SDL implican migrar el motor y no se justifican con el compilador GLES ya aceptando nuestro GLSL).

## Controles Quest (auditoría de bindings, 2026-12-01)

Perfil `/interaction_profiles/oculus/touch_controller`. "Validado" solo cuando Carlos ha visto la acción en el visor; "Código" = el binding llega a la función compartida (y se registra en logcat), pero falta la comprobación manual.

| Entrada | Acción OpenXR | Efecto en el juego (código compartido) | Estado |
|---|---|---|---|
| Joystick izquierdo | `move_stick` (vector2) | Continuo: `VrMovementVector` + `HorizontalHeadForward` a la velocidad elegida (1,4 m/s equilibrado). Teletransporte: adelante apunta el arco, soltar salta | Validado (continuo); teletransporte pendiente |
| Joystick derecho (horizontal) | `turn_stick` (vector2) | `vr::input::UpdateTurn`: giro suave (defecto) o 30° por saltos | Validado (suave) |
| Clics de los joysticks | — | Sin función (el clic accidental bajó el giro a 45 °/s; las preferencias están en el menú) | Retirado |
| Gatillo derecho | `right_trigger` (float, umbral 0,55) | `InteractionRuntime::Interact`: abrir/cerrar puerta, mover pieza del puzle, agarrar; mantenido con objeto = carga de lanzamiento | Código (puertas sin confirmar por Carlos) |
| Grip derecho | `right_grip` | Agarrar objeto suelto; al soltar el grip se suelta | Código |
| Soltar gatillo con objeto | — | `ThrowChargedObject` (lanzamiento) | Código |
| Menú (izquierdo) | `left_menu` | Abre/cierra el menú de pausa (Continuar, Ajustes, Multijugador, Controles, Salir). Apuntar + gatillo derecho o A confirma, B vuelve, joystick derecho navega | Código |
| Gatillo/grip izquierdos | `left_trigger`, `left_grip` | Sin función de juego asignada | — |

Indicaciones en pantalla (`QuestHud`): panel pequeño bajo la línea de visión (0,24 m por debajo, 0,9 m delante, bloqueado a la cabeza), solo cuando hay una acción relevante: "Gatillo derecho: abrir/cerrar puerta", "Gatillo derecho: mover pieza", "Grip: agarrar", con objeto "Grip: soltar" / "Gatillo (mantener y soltar): lanzar". Tutorial de 4 pasos (girar, moverse, puerta, agarrar), guardado como `vr_tutorial.ini`; la introducción de la silla y el teléfono queda a la espera de master.

## Shader compartido (`phong_shdrML`) en Quest — implementado, experimental

Quest compila los MISMOS `assets/shaders/phong_shdrML.{vert,frag}` que escritorio; en memoria solo se añade lo imprescindible para GLES 3.00 (cabecera `#version 300 es` y precisión, ubicaciones de atributos del VAO de Quest, un envoltorio de gamma y `uInverseView` calculado en CPU). El shader anterior de Quest se mantiene y es el valor por defecto; el selector está en **Menú → Ajustes → Gráficos → Shader de escena**.

- **Un solo mundo para el shader:** `modelMatrix` = matriz de modelo del juego y `viewMatrix` = `V_openxr * gameToXr`, así luces, oclusores, tiling y niebla ven coordenadas de juego (Z arriba) exactamente como en escritorio.
- **Código compartido (nuevo):** `src/rendering/SceneLightUniforms.h` (lámparas de escena, luz de relleno, `LightingFromScene`, niebla del preset PSX Classic, brillo por rugosidad, emisión de lámparas) y `src/rendering/PhongOccluders.h` (UBO de oclusores, mismos bytes). Escritorio los usa ya (`SceneLighting.cpp`), por lo que hay una sola implementación. Test: `SharedRenderingTests` sobre la escena real (11 lámparas, 12 oclusores directos, 24 indirectos).
- **Materiales:** MTL ampliado en el cargador de Quest (`Ka`, `Ks`, `Ke`, `Ns`), rugosidad → brillo, tiling de mundo, suciedad, emisión de lámparas; GLB como en escritorio (color plano, sin texturas).
- **Gamma:** escritorio calcula en gamma sobre texeles crudos; Quest sube texturas sRGB y el swapchain las recodifica, así que el shader convierte en los dos bordes sin tocar sus matemáticas.
- **Resolución interna:** la escena se dibuja a la altura interna del preset oficial (`retro::Settings::internalHeight` = 360 px → 336×352) en un framebuffer por ojo y se amplía con filtro *nearest* (píxeles nítidos); HUD, menú, subtítulos y puntero se dibujan después a resolución completa. (`glBlitFramebuffer` no escribe en la capa 1 del array del swapchain en este driver; se usa un triángulo a pantalla completa.)
- **Perfil de hardware Quest:** 1 muestra por luz de área (escritorio: 4) y 8 oclusores indirectos (escritorio: 24). Constantes `kDefaultAreaSamples` y `kDefaultIndirectOccluders`; propiedades de depuración `debug.escapetheuab.{shader,renderscale,areasamples,indirectocc}` para medir.
- **Pendiente de paridad:** linterna (slot 3) y teléfono, polvo ambiental, dither/cuantización/viñeta del post-proceso PSX, filtrado *nearest* de texturas, y comparación píxel a píxel con capturas de escritorio desde la misma pose (el visor de pruebas estaba sobre una mesa: la pose no es comparable).
