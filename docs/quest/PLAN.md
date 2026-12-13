# Quest nativo y host macOS — plan de integración

Actualizado: 2026-12-01. Objetivo de entrega: 2026-12-18. Coordinación local, sin push, PR, publicación ni cambios a `master`.

APK actual: se compiló e instaló en la Quest autorizada `app-local-debug-mtl-whitespace-fix.apk` desde HEAD `bcb69ba` más el fix local de referencias OBJ `mtllib` (SHA-256 `b0a3c3bfc54b2cf70ea54b7d4e5684d3fca151190f44fe6f2701f8bae05c2f04`). Carlos reporta en el candidato anterior manos visibles, tirones y texturas ausentes de mesas/pizarra. La nueva instalación cargó la escena según logcat, pero su respuesta visual aún no está confirmada; en esa captura de logs no se observó transición OpenXR `READY`. Locomoción, colisiones, objetos, puerta y puzzle siguen pendientes de resultado manual. Windows Debug/Release y CTest 26/26 se validaron antes del cambio Android-only.

## Alcance

Un repositorio C++20 que conserva el juego Windows, añade un host FPS macOS ARM64 y un cliente Meta Quest 3 Android ARM64 autónomo con OpenXR/GLES3 y ENet. La prioridad inmediata es una partida local VR con spawn, movimiento, colisiones, manos, puertas y puzles compartidos; después se valida la pareja LAN con host autoritativo. El actualizador completo no es requisito de la primera partida.

Contratos invariables: protocolo ENet v2 y host autoritativo, claves/IDs JSON, nombres de recursos/uniforms y 17 luces, controles desktop, HUD y preset PSX Classic. No se modifica `feat/retro-visual-polish`, no se usan assets de derechos desconocidos en paquetes distribuibles y no se cambia configuración de red del sistema para depurar.

## Preflight y base

| Campo | Evidencia al 2026-12-01 |
|---|---|
| Checkout | Worktree Orca de Quest, rama `feature/quest-native-multiplatform`; limpio antes del merge y cambios Q-110 |
| HEAD de inicio | `808328e80a42c7b665afb1c6e2ec37a2eca34a3b` |
| SHA auditada previa | `5a2ee8c8e9d426ab4dcb78ba833ff50224437150` |
| Worktrees | `git worktree list` mostró el checkout `master` en Z: y este checkout Quest. No se editaron otros worktrees ni ramas. |
| Referencias | Antes de integrar: Quest `808328e80a42c7b665afb1c6e2ec37a2eca34a3b`, `origin/master=731506f55f13fa0214ce7251d768bc545e398fba`; `git rev-list --left-right --count HEAD...origin/master` dio `9 22`. |
| Fetch remoto | No se pudo actualizar: `git ls-remote` falló al conectar con GitHub por el proxy local (`127.0.0.1:443`). Los SHA anteriores son referencias locales verificadas, no una lectura remota en esta sesión. |
| Integración de master | Merge local `b0d8671df86a1eccb12e658a0d5ba887803b3deb` de `origin/master` en Quest; grafo posterior `10 0`. Sin cambios a la rama `master` ni a otros worktrees. |
| Permisos de repositorio/UAB | La metadata GitHub muestra `push=true`, `admin=false` para la conexión autenticada; detalle de colaborador devolvió HTTP 403 `Resource not accessible by integration`. API informa `master` no protegido. El acceso UAB/equipo y la aprobación de distribución no están confirmados. No se almacena identidad personal. |
| Diff desde SHA auditada | `EntornVGI/assets/models/estanteProductos.obj` añadido; `server.png` y `servers.mtl` reubicados a `assets/models`; añadido `assets/models/servers.obj`; `assets/scenes/aula_informatica_calibrada.json` modificado. No se atribuye este material a Quest ni se altera. |
| Herramientas Windows | VS 2026/MSVC, CMake/Ninja y vcpkg presentes. Debug y Release compilan desde `binaryDir` corto exclusivo del worktree; CTest 26/26 en ambos. Generador VS actualizado y `--check` PASS. El launcher admite directorio externo corto para evitar C1083 en árboles profundos. |
| Android | JDK 17.0.20+8 reutilizado; SDK/NDK/CMake/Platform Tools instalados fuera de worktrees. APK ARM64 compilado desde el contenido fuente luego comprometido en `10790f6`; hash y límites en [VALIDATION.md](VALIDATION.md) y [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md). |
| Mac / Quest | Mac no disponible. ADB 37.0.3 lista cero dispositivos; APK actual no instalado ni ejecutado en visor. |
| Herramientas/configuración UAB | Permisos de cuentas/dispositivos no confirmados; no se accedió a cuentas ni se instalaron herramientas. |

## Registro de tareas

| ID / responsable | Base | Rutas permitidas | Interfaces y validación | Estado / evidencia |
|---|---|---|---|---|
| Q-000 Coordinador | `7ff09af` | `AGENTS.md`, `docs/quest/*` | Preflight Git, instrucciones/licencias y registro; no integrar Retro | PASS documental; árbol limpio antes de docs; fetch remoto bloqueado; hardware ausente |
| Q-001 Codex worker (`ctx_f81e5f3b75ea`) | `7ff09af` | `docs/quest/POC.md` | Khronos `hello_xr`, OpenXR loader/AAR; checklist manual Quest | PASS documental; 1.1.65 propuesto; `git diff --check` limpio según worker; no build/ADB/hardware; archivo revisado e integrado en esta rama |
| Q-002 Codex worker (`ctx_5c5c8bf862da`) | `7ff09af` | `docs/quest/BASELINE.md` | Windows no-run, CTest, generador VS; handoff Mac M1 | Debug y Release compilan tras resolver vcpkg con caché local; ambos CTest 21/25; generador VS regenerado y `--check` PASS; Mac pendiente. |
| Q-010 Coordinador | `a5f446c` | Android Gradle/CMake/vcpkg/toolchain | SDK34, Build Tools34, NDK27.3, CMake3.30.5, OpenXR Prefab1.1.65 y ENet ARM64 | APK compilado; manifest/ELF/firma verificados en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md); prueba física pendiente |
| Q-011 Coordinador | `a5f446c` | `src/platform/android/QuestEntry.cpp`, scripts Quest | NativeActivity/EGL/GLES, ENet lifecycle, rutas app-private, ADB explícito | El APK previo compiló; ejecución física posterior del 2026-11-30 documentada en VALIDATION. No valida el HEAD actual. |
| Q-003 Coordinador + equipo | `7ff09af` | registro/docs únicamente | Confirmar derechos, escena/puzle realmente funcional y responsable humano | BLOCKED: auditoría local encuentra en `aula_informatica_calibrada.json` 4 puertas animadas y 58 objetos; la red tiene sincronización autoritativa de puertas, pero no se identificó un puzle cooperativo completo que podamos asegurar. La licencia de la escena/modelos está unresolved y falta aprobación del equipo. |
| G0 | — | — | muestra oficial ejecutada en Quest y ruta Mac viable | BLOCKED: no hay hardware Mac/Quest; no declarar XR autónomo |
| Q-100 recuperación | `fa277cc`, `e4f485c` | Entorno persistente Android, vcpkg, Windows Debug/Release, CTest | SDK/JDK y cachés persistentes fuera del worktree; Windows Debug/Release y CTest 26/26 en ambos. Proyectos VS sincronizados; builds aislados por worktree en directorios cortos. APK actual ARM64 anotado en VALIDATION. Instalación Quest pendiente por ADB vacío. |
| Q-110 | `b0d8671` + cambios locales Q-110 | Empaquetador Quest y renderer GLES | OBJ/MTL, baseColor/UV e imágenes GLB empaquetadas; iluminación de escena controlada; referencias MTL cubiertas por tests y salida generada sin assets obsoletos. APK ARM64 vuelve a compilar con la malla de manos opcional. Revisión visual del APK actual sigue pendiente por falta de visor. |
| Q-120/Q-130 parcial | `ce37571`, `2701a54`, `6d0152f`, `984165b`, `852dd15`, `2fc1fa3`, `9a75f14` + renderer manos en checkout | `OpenXRManager`, `VrView`, `QuestEntry`, `QuestSceneRenderer`, `QuestHandRenderer`, `PhysicsWorld`, `InteractionQueries`, `SlidingPuzzleObj` | Android compila trigger/grip, movimiento yaw, snap turn, Bullet, interacción compartida, puertas/puzzle y renderer de malla de manos solicitada al runtime (`XR_EXT_hand_tracking` + `XR_FB_hand_tracking_mesh`; simultáneo con mandos si Meta lo permite). Desktop Debug/Release y CTest 26/26 cada uno. Ningún control ni mano está validado en visor aún. |
| G1 | — | — | APK ARM64 instalado/arrancado de forma autónoma, inspección visual y runtime | APK local actual compilado, manifest/firma/hash comprobados; ADB no ve dispositivos, por lo que instalación, arranque y estabilidad en visor siguen pendientes. |

Los estados PASS se limitan a evidencia explícita; “implemented”, “compiled”, “automated” y “manual” se reportan por separado. Q-010/Q-011 y sus resultados están en [VALIDATION.md](VALIDATION.md). La solicitud actual autoriza el commit local de este trabajo.

## Secuencia y puertas

1. **Q-100:** Android y Windows Debug/Release compilados; suites solicitadas pasan y el proyecto VS está sincronizado. Instalar este APK actual cuando ADB detecte una Quest autorizada y realizar el checklist físico.
2. **Q-110:** corregir renderer GLES frente al desktop por materiales/UV/luces/GLB; validar APK con escena actual y headset cuando esté conectado. No distribuir recursos con derechos unresolved.
3. **Q-120–140:** entrada OpenXR con estados activos/tracking y bindings; adaptar movimiento e interacción a las mecánicas compartidas; manos/modelos autorizados, física, puertas, puzles, linterna y audio. Priorizar el recorrido local de un jugador antes de LAN.
4. **Q-150:** cliente ENet Android usando protocolo v3, autoridad host y UI mínima; Mac–Quest LAN Wi-Fi y luego Windows–Quest. ADB USB no cuenta como prueba LAN.
5. **Q-160:** build reproducible y metadatos/checksum; CI y diseño de actualización tolerante a falta de Internet sin publicar APK ni credenciales.
6. **P8:** freeze SHA, matriz de tres partidas de 5 min y soak de 15–20 min; QA manual en Quest antes del GO de entrega.

## Bloqueos activos

- **B-001 hardware actual:** Mac no disponible. Quest conectada por USB, pero ADB queda `unauthorized`; la ejecución física del 2026-11-30 corresponde a un APK previo, no al código actual.
- **B-002 infraestructura Android (cerrada):** toolchain persistente y cachés reutilizados fuera del worktree; build ARM64 se repitió después de integrar el renderer de manos. Ver `ANDROID_TOOLCHAIN.md` y `VALIDATION.md`.
- **B-008 Quest física:** falta autorización ADB desde el visor. G1 requiere instalar el APK preservado, arrancarlo y recopilar logs; seguir [HOSTS.md](HOSTS.md).
- **Q-130 manos — permiso corregido:** el APK ahora declara `com.oculus.permission.HAND_TRACKING` y `oculus.software.handtracking` opcional, conforme a la guía nativa Meta. El paquete contiene una nueva compilación firmada; todavía no está instalada, no demuestra que la malla aparezca en el visor y no valida poses/orientación/escala.
- **Q-120 snap turn/poses — alineación compilada:** cámara, aim poses, rayos de interacción, manos skinned y pose local de red reciben el mismo yaw virtual alrededor de la cabeza. `lastGameHeadPose_` queda en espacio raw y la transformación se aplica una sola vez. APK ARM64 compilado y verificado; falta probar visualmente que manos/rayos permanezcan alineados al girar.
- **Q-120 helper/test compartido:** `VrSpaceTransforms.h` proporciona rotación de posición y orientación; `QuestEntry` lo utiliza y `OpenXRTests` prueba pivote, mano y dirección aim. Windows Debug/Release y CTest 26/26 en ambos; helper recompilado en Android ARM64. Sigue pendiente inspección en Quest.
- **Q-150 Android:** integración parcial. `QuestEntry` instancia `NetworkGame`, crea `SessionContext`, suministra poses solo cuando head y ambas manos están rastreadas, llama `UpdateSession()` por frame y consulta la autoridad al accionar puertas. Falta UI VR para IP/rol/estado y para iniciar/desconectar, confirmar replicación visual y hacer pruebas reales Quest–Mac y Quest–Windows; por ello aún no es un cliente LAN utilizable desde el flujo normal.
- **B-003 base Git:** integración local de la referencia `origin/master=731506f` completada en `b0d8671`. El proxy impidió verificar si esa referencia local coincide todavía con el servidor remoto.
- **B-004 derechos y puzle:** ver [assets/licenses/README.md](../../assets/licenses/README.md); varios modelos/audio no tienen derechos determinados. El equipo debe elegir escena y contenido redistribuible.
- **Q-003 evidencia preliminar:** `python -c` leyendo `assets/scenes/aula_informatica_calibrada.json` encontró cuatro entradas animadas tipo puerta y 58 objetos; `docs/MULTIJUGADOR_LAN.md` y `NetGameLogic.h` describen puertas sincronizadas por el host. Eso prueba mecanismo replicable, no un puzle cooperativo verificado ni derechos de distribución. No se cambió la escena.
- **B-005 protocolo/semántica:** `sceneId` no garantiza hash semántico de escena; misma build y mismo `gameplayContentHash` requeridos en demo. La fase cooperativa v3 añade únicamente el estado de sala/introducción/partida; no cambia el fingerprint ni resuelve la equivalencia semántica de escenas.
- **Nota histórica Q-011:** el auto-review rechazó limpiar tres directorios temporales del worktree de aquel worker. El propietario retiró después los worktrees antiguos; no se intentó limpiar ni inspeccionar sus restos desde este checkout.
- **B-007 Windows build (cerrada para HEAD registrado):** Debug y Release compilaron; CTest 26/26 en ambos. El fallo vcpkg fue de un preflight anterior y no describe el estado actual. Ver [VALIDATION.md](VALIDATION.md).

## Consolidación histórica (2026-11-29)

- Commit Q-010/Q-011: `bc41e93` (`feat(android): add Quest NativeActivity scaffold`).
- Merge local de `origin/master`: `3ee2264`; conserva todos los commits locales en la feature, sin push ni cambios a master.
- Generación Visual Studio actualizada para `PlatformPaths.h`; `python tools/generate_vs_project.py --check` pasa.
- Windows Debug y Release compilan. CTest: 21/25 en ambos; los cuatro fallos están enumerados en `VALIDATION.md`.
- APK generado en `android/app/build/outputs/apk/local/debug/app-local-debug.apk`; tamaño, SHA y verificaciones en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md). Validación Quest física pendiente.
- G1 Android build completado: el APK y sus verificaciones están documentados en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md); G1 físico sigue pendiente.

## Registro del preflight inicial (2026-12-01, histórico; sustituido por la sesión actual)

- SHA inicial: `808328e80a42c7b665afb1c6e2ec37a2eca34a3b`. SHA tras merge: `b0d8671df86a1eccb12e658a0d5ba887803b3deb` (`origin/master=731506f...` local). El merge modificó únicamente esta rama.
- Commit Q-110: `9159a9d` (`fix(quest): preserve packaged scene material textures`); parser MTL GLES y empaquetador incluidos en el APK ARM64 compilado. La revisión visual en visor sigue pendiente.
- Q-120 desktop en `ce37571`, acciones Android en `2701a54`, locomoción Bullet en `6d0152f` y corrección de bindings en `9a75f14`: el helper vectorial de movimiento es compartido; Quest instancia `PhysicsWorld`/`PhysicsScene`, valida spawn y aplica el offset Bullet a cámara; stick derecho aplica snap turn. `InteractionQueries` comparte la selección por raycast/oclusión entre desktop y Quest; Quest integra `SlidingPuzzleObj`, y trigger/grip actúan sobre objetos y puertas GLB con aim pose rastreada. Touch usa componentes analógicos compatibles y OpenXR desktop incluye perfiles Valve/Microsoft/Vive. `QuestHandRenderer` pide al runtime Quest su malla skinned mediante OpenXR y la dibuja GLES si hay extensiones; aún no se ha visto en visor. Implementación compilada, experiencia física pendiente.
- El escenario de master contiene spawn actualizado, 37 elementos de arquitectura, 107 objetos, 5 animados y 16 instancias declaradas del sliding puzzle. Esto es evidencia de datos presentes, no de interacción VR funcional.
- En ese preflight faltaba el toolchain dentro del checkout y Windows no llegó a configurar MSVC. Posteriormente se recuperó toolchain persistente, compilaron APK y Windows Debug/Release y pasaron los tests indicados arriba. Esta sección conserva únicamente el registro histórico inicial.
- `tools/package_quest_assets.py` y `tests/test_package_quest_assets.py`: 2/2 pruebas Python pasan. Cubren referencia MTL con `-o`/nombre entre comillas y limpieza de assets generados viejos.
- `adb devices -l` con ADB 37.0.3 listó cero dispositivos; esta sesión no instaló ni ejecutó APK. No se afirma PASS físico.
- GitHub remoto no se pudo consultar por fallo del proxy; la referencia integrada es la referencia local. Revisar/fetch antes de otra integración.

## Fuentes oficiales y artefactos

- POC y versión candidata: [POC.md](POC.md), Khronos OpenXR SDK Source [releases](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases), en particular 1.1.65 (2026-10-16) y su loader Android Maven/AAR.
- Android Quest metadata consultada: Meta [OpenXR Support](https://developers.meta.com/vr/documentation/native/android/mobile-openxr/) (immersive HMD intent y Khronos loader), [Application Manifests](https://developers.meta.com/vr/resources/publish-mobile-manifest/) (target API 34 para apps nuevas del dashboard y valores current-only Quest) y [Device Setup](https://developers.meta.com/vr/documentation/native/android/mobile-device-setup/). La regla de publicación se distingue de la demo sideload.
- Arquitectura Quest/plataformas y dependencias: [ARCHITECTURE.md](ARCHITECTURE.md); mapa de módulos: [CODE_MAP.md](../architecture/CODE_MAP.md), [UI_PANELS.md](../architecture/UI_PANELS.md), [midnight-hoops/TASKS.md](../midnight-hoops/TASKS.md), [midnight-hoops/VALIDATION.md](../midnight-hoops/VALIDATION.md).
- Evidencia de ejecución por host: [VALIDATION.md](VALIDATION.md), instrucciones copiables: [HOSTS.md](HOSTS.md).
