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
    QInput[Touch controllers + OpenXR]
    QAdapter[NativeActivity + EGL / GLES3]
    QInput --> QAdapter
  end
  DAdapter --> Shared
  QAdapter --> Shared
  subgraph Shared[EscapeTheUAB C++ gameplay]
    Scene[Scene and resources]
    Game[Gameplay, interactions, doors, puzzles]
    Physics[Bullet physics]
    Net[ENet client / host transport]
    Scene --> Game
    Game --> Physics
    Game --> Net
  end
  Shared --> DRender[Desktop renderer]
  Shared --> QRender[Quest GLES renderer]
  Net <-->|UDP 7777, protocol v2| Host[Desktop host: authority]
```

Las plataformas comparten lógica y datos de juego donde los módulos existentes lo permiten. Cada adaptador aporta ventana/ciclo de vida, entrada y renderer. El host desktop conserva la autoridad multijugador; iniciar ENet en Quest por sí solo no constituye una sesión cliente validada.

## Bibliotecas y referencias externas

| Componente | Versión en la configuración comprobada | Aporta | Licencia / uso en el proyecto |
|---|---|---|---|
| [Khronos OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source), especialmente `hello_xr` | Android loader Maven `1.1.65`; Windows vcpkg `openxr-loader 1.1.63` | API/loader OpenXR, ciclo de sesión y ejemplo oficial de referencia para aplicación XR. | El proyecto de Khronos publica el SDK bajo Apache-2.0; componentes concretos pueden tener avisos propios. El juego usa el loader/API; `hello_xr` es referencia, no código copiado en bloque. |
| [Meta OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK), `SampleXrFramework` y muestras de input/manos | Referencia consultada: release `v85` (tag visible en la página oficial al revisar; no está fijado ni integrado en el APK). | `SampleXrFramework` ilustra creación de instancia/sesión, loop, swapchains y entrada Touch; las muestras enseñan extensiones Meta y seguimiento de manos. | Oculus/Meta SDK License Agreement, no Apache. No se incorpora código ni assets de Meta en esta revisión; estudiar la licencia antes de reutilizar archivos de muestras. |
| Bullet 3 | vcpkg manifest baseline `e456309491fd875487bf02b8a0dca76c1b1b00cc`; paquete instalado observado `3.25` (Windows) | Simulación, cuerpos rígidos, colisiones y raycasts usados por física/gameplay. | zlib; verificar los avisos incluidos antes de redistribución. |
| ENet | `1.3.18` (vcpkg) | Transporte fiable/no fiable sobre UDP para el protocolo existente. No decide autoridad ni reglas del juego. | MIT. |
| GLM | `1.0.3` (vcpkg) | Vectores, matrices, cuaterniones y operaciones matemáticas. | MIT. |
| cgltf | `1.15` (vendorizado en `third_party/cgltf/cgltf.h`) | Parser C de glTF 2.0/GLB. | MIT; conservar el aviso del archivo vendorizado. |
| Khronos OpenXR API Android | `org.khronos.openxr:openxr_loader_for_android:1.1.65` | Loader Android empaquetado como Prefab para enlazar el cliente nativo. | Avisos y licencia de la distribución Khronos correspondientes a ese paquete. |

Las versiones son evidencia de la configuración/build local de esta revisión, no una política automática de actualización. El baseline vcpkg fija las versiones efectivas por plataforma; el artefacto Android incluye Bullet, ENet y loader OpenXR. `stb` se usa para decodificar imágenes en la plataforma donde se habilita; su licencia está en sus avisos vendorizados.

## Código propio de EscapeTheUAB

- `src/gameplay/`, `src/physics/`, `src/scene/` y `src/networking/`: reglas, objetos, interacciones, colisiones y protocolo/autoridad del juego. Las bibliotecas no implementan estas reglas académicas.
- `src/vr/OpenXRManager.cpp` y `src/vr/VrView.h`: integración OpenXR desktop con el estado/render path existente.
- `src/platform/android/QuestEntry.cpp`: NativeActivity, sesión OpenXR Android, acciones/bindings, poses y puente a los módulos compartidos.
- `src/platform/android/QuestSceneRenderer.cpp` y `QuestAssets.cpp`: renderer GLES3 y carga/paquete de recursos Quest. Este renderer es un adaptador GLES propio, no una implementación completa del renderer desktop.
- `src/rendering/GlbModel.*`: adaptación de datos GLB que requiere el renderer compartido, incluyendo materiales, UV y bytes de imágenes embebidas.
- `tools/package_quest_assets.py`, Gradle y CMake Android: empaquetado y construcción del APK local.

El APK actual contiene GLES/GLB y los cambios de bindings, locomoción e interacciones compilados. Sin dispositivo conectado, no se puede afirmar que la iluminación, input, colisiones o puertas se vean y respondan correctamente en la Quest.

## Alternativas evaluadas

- **Unity o Unreal:** descartados para este port porque duplicarían el gameplay C++ y cambiarían el motor, contra el alcance acordado.
- **Reemplazar Bullet, ENet, GLM o cgltf:** descartado; ya proporcionan exactamente física, transporte, matemática y parsing que el código requiere.
- **Adoptar `SampleXrFramework` entero:** no se justifica en esta fase. El proyecto ya tiene lifecycle OpenXR y render loop NativeActivity/GLES enlazados con sus módulos. Se consulta el framework y las muestras Meta como referencia para corregir integración de input/manos. Reemplazar el loop ahora ampliaría el riesgo; cualquier pieza reutilizada debe evaluarse por licencia, dependencias e integración incremental.
- **Copiar `hello_xr` como el juego:** descartado. Sirve de referencia para la secuencia OpenXR y diagnóstico mínimo; no sustituye escena, renderer, física, juego ni networking.
- **Crear un sistema propio de tracking de manos antes de inspeccionar recursos y muestras oficiales:** pendiente de inspección. No se declara disponible un modelo 3D de mano redistribuible; primero se comprobarán recursos con licencia clara y APIs/muestras Meta.

## Límites actuales

- Ventana/renderer desktop y NativeActivity/GLES son específicos de plataforma; el objetivo es compartir gameplay, no forzar un renderer idéntico.
- APK local Debug con firma de desarrollo; no es distribución.
- `assets/licenses/README.md` conserva recursos con derechos unresolved. No publicar APK/paquete con esos recursos hasta completar revisión.
- No se ha incorporado el código ni los modelos de manos de Meta. La compatibilidad visual y de tracking requiere dispositivo real.
- Cualquier reutilización futura de Meta OpenXR SDK debe fijar tag/commit y documentar el acuerdo de licencia aplicable.
