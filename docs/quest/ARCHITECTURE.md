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
  QAdapter -. ENet linked, client integration pending .-> QNet[Quest multiplayer client]
```

Las plataformas comparten lógica y datos de juego donde los módulos existentes lo permiten. Cada adaptador aporta ventana/ciclo de vida, entrada y renderer. El host desktop conserva la autoridad multijugador. Android ya compila `NetGame.cpp` y `NetworkSessionRuntime.cpp` como bibliotecas estáticas ARM64, pero `QuestEntry.cpp` todavía no instancia `NetworkGame` ni llama al runtime: la app activa solo inicializa ENet y no conecta con el host ni replica poses, puertas u objetos. La conexión Quest del diagrama es una integración pendiente, no una capacidad implementada.

## Bibliotecas y referencias externas

| Componente | Versión en la configuración comprobada | Aporta | Licencia / uso en el proyecto |
|---|---|---|---|
| [Khronos OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source), especialmente `hello_xr` | Android loader Maven `1.1.65`; Windows vcpkg `openxr-loader 1.1.63` | API/loader OpenXR, ciclo de sesión y ejemplo oficial de referencia para aplicación XR. | El proyecto de Khronos publica el SDK bajo Apache-2.0; componentes concretos pueden tener avisos propios. El juego usa el loader/API; `hello_xr` es referencia, no código copiado en bloque. |
| [Meta OpenXR SDK](https://github.com/meta-quest/Meta-OpenXR-SDK), `SampleXrFramework`, `XrHandsFB` y `XrHandsAndControllers` | Referencia consultada: release `v85`; no fijada ni integrada en el APK. | Las muestras explican input Touch, `XR_EXT_hand_tracking`, malla articulada del runtime (`XR_FB_hand_tracking_mesh`) y seguimiento simultáneo opcional (`XR_META_simultaneous_hands_and_controllers`). El runtime proporciona joints/malla; no se copia un modelo de Meta al paquete. | Oculus/Meta SDK License Agreement; distinto de Apache-2.0. No se incorpora su framework, código de muestra ni assets. La implementación consume extensiones OpenXR publicadas usando cabeceras/loader Khronos. |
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
- `src/platform/android/QuestHandRenderer.*`: código propio que solicita la malla articulada al runtime mediante OpenXR, actualiza el skinning y la dibuja en GLES. Solo se habilita si están disponibles las extensiones requeridas; el seguimiento simultáneo con mandos Touch depende de la extensión Meta opcional. No contiene geometría provisional ni modelos redistribuidos.
- `src/platform/android/QuestSceneRenderer.cpp` y `QuestAssets.cpp`: renderer GLES3 y carga/paquete de recursos Quest. Este renderer es un adaptador GLES propio, no una implementación completa del renderer desktop.
- `src/rendering/GlbModel.*`: adaptación de datos GLB que requiere el renderer compartido, incluyendo materiales, UV y bytes de imágenes embebidas.
- `tools/package_quest_assets.py`, Gradle y CMake Android: empaquetado y construcción del APK local.

El APK actual contiene GLES/GLB y los cambios de bindings, locomoción e interacciones compilados. Sin dispositivo conectado, no se puede afirmar que la iluminación, input, colisiones o puertas se vean y respondan correctamente en la Quest. ENet está presente como dependencia nativa; el cliente multijugador Quest sigue pendiente.

## Alternativas evaluadas

- **Unity o Unreal:** descartados para este port porque duplicarían el gameplay C++ y cambiarían el motor, contra el alcance acordado.
- **Reemplazar Bullet, ENet, GLM o cgltf:** descartado; ya proporcionan exactamente física, transporte, matemática y parsing que el código requiere.
- **Adoptar `SampleXrFramework` entero:** no se justifica en esta fase. El proyecto ya tiene lifecycle OpenXR y render loop NativeActivity/GLES enlazados con sus módulos. Se consulta el framework y las muestras Meta como referencia para corregir integración de input/manos. Reemplazar el loop ahora ampliaría el riesgo; cualquier pieza reutilizada debe evaluarse por licencia, dependencias e integración incremental.
- **Copiar `hello_xr` como el juego:** descartado. Sirve de referencia para la secuencia OpenXR y diagnóstico mínimo; no sustituye escena, renderer, física, juego ni networking.
- **Modelo de manos empaquetado:** descartado para este spike. No se encontró un modelo propio con licencia de redistribución comprobada; se solicita la malla que el runtime de Quest entrega a través de la extensión OpenXR de Meta, conforme al contrato de runtime. La implementación es específica del proyecto y no reutiliza el renderer de `SampleXrFramework`.

## Límites actuales

- Ventana/renderer desktop y NativeActivity/GLES son específicos de plataforma; el objetivo es compartir gameplay, no forzar un renderer idéntico.
- APK local Debug con firma de desarrollo; no es distribución.
- `assets/licenses/README.md` conserva recursos con derechos unresolved. No publicar APK/paquete con esos recursos hasta completar revisión.
- El renderer de manos compila, pero el runtime del Quest debe anunciar las extensiones y aún falta validar su escala, orientación, animación y coste en el visor. No se ha incorporado código/modelos de Meta.
- Multijugador Android no implementado: el transporte ENet está enlazado, pero falta crear la sesión compartida, UI VR de endpoint/estado, pose local/remota y aplicar replicación autoritativa de puertas/objetos. No se ha probado LAN Quest–Mac ni Quest–Windows.
- Cualquier reutilización futura de Meta OpenXR SDK debe fijar tag/commit y documentar el acuerdo de licencia aplicable.
