# Quest nativo y host macOS — plan de integración

Actualizado: 2026-11-29. Objetivo de entrega: 2026-12-18. Coordinación local, sin push, PR, publicación ni cambios a `master`.

## Alcance

Un repositorio C++20 que conserva el juego Windows, añade un host FPS macOS ARM64 y un cliente Meta Quest 3 Android ARM64 autónomo con OpenXR/GLES3 y ENet. Primera meta jugable: demo LAN cooperativa offline con dos jugadores y un puzle autorizado. El actualizador completo no es requisito de la primera partida.

Contratos invariables: protocolo ENet v2 y host autoritativo, claves/IDs JSON, nombres de recursos/uniforms y 17 luces, controles desktop, HUD y preset PSX Classic. No se modifica `feat/retro-visual-polish`, no se usan assets de derechos desconocidos en paquetes distribuibles y no se cambia configuración de red del sistema para depurar.

## Preflight y base

| Campo | Evidencia al 2026-11-29 |
|---|---|
| Checkout | Rama `feature/quest-native-multiplatform`, limpio antes de editar documentación |
| HEAD de inicio | `7ff09af9ea280a1f1464db50bc23fe97b34041ca` |
| SHA auditada previa | `5a2ee8c8e9d426ab4dcb78ba833ff50224437150` |
| Worktrees | raíz `master` en Z:, `feat-retro-visual-polish` y checkout Quest; no se eliminaron ni editaron los otros. Al inicio Retro estaba en `7ff09af`; después se observó en `8653b99` con cambios locales, mientras Quest permanece en `7ff09af`. |
| Fetch | `git fetch origin master` falló: permiso denegado al abrir `.git/worktrees/feature-quest-native-multiplatform/FETCH_HEAD` |
| `origin/master` actual | SHA `8653b998b59e7c44105b9f0e3fa7e1953c59d54f`, verificado por lectura GitHub API el 2026-11-29; coincide con la referencia local `origin/master`. El grafo muestra HEAD como ancestro y cuatro commits posteriores (`0 4`). |
| Integración de master | `origin/master=8653b998`; integrada únicamente en esta rama con merge local `3ee2264`. No se modificó `master` ni `feat/retro-visual-polish`. |
| Permisos de repositorio/UAB | La metadata GitHub muestra `push=true`, `admin=false` para la conexión autenticada; detalle de colaborador devolvió HTTP 403 `Resource not accessible by integration`. API informa `master` no protegido. El acceso UAB/equipo y la aprobación de distribución no están confirmados. No se almacena identidad personal. |
| Diff desde SHA auditada | `EntornVGI/assets/models/estanteProductos.obj` añadido; `server.png` y `servers.mtl` reubicados a `assets/models`; añadido `assets/models/servers.obj`; `assets/scenes/aula_informatica_calibrada.json` modificado. No se atribuye este material a Quest ni se altera. |
| Herramientas Windows | CMake 4.3.1-msvc1, Ninja 1.13.2, CTest 4.3.1 y VS 2026/MSVC 19.51; vcpkg 2026-07-27. JDK17 y Android SDK34/NDK27.3/Build Tools34/Platform Tools37/CMake3.30.5 aislados bajo `build/android-toolchain`; Java25 conservado. |
| Mac / Quest | MacBook M1 Pro no disponible; ADB37.0.3 instalado, pero `adb devices -l` no encuentra visor. APK generado; prueba física pendiente. |
| Herramientas/configuración UAB | Permisos de cuentas/dispositivos no confirmados; no se accedió a cuentas ni se instalaron herramientas. |

## Registro de tareas

| ID / responsable | Base | Rutas permitidas | Interfaces y validación | Estado / evidencia |
|---|---|---|---|---|
| Q-000 Coordinador | `7ff09af` | `AGENTS.md`, `docs/quest/*` | Preflight Git, instrucciones/licencias y registro; no integrar Retro | PASS documental; árbol limpio antes de docs; fetch remoto bloqueado; hardware ausente |
| Q-001 Codex worker (`ctx_f81e5f3b75ea`) | `7ff09af` | `docs/quest/POC.md` | Khronos `hello_xr`, OpenXR loader/AAR; checklist manual Quest | PASS documental; 1.1.65 propuesto; `git diff --check` limpio según worker; no build/ADB/hardware; archivo revisado e integrado en esta rama |
| Q-002 Codex worker (`ctx_5c5c8bf862da`) | `7ff09af` | `docs/quest/BASELINE.md` | Windows no-run, CTest, generador VS; handoff Mac M1 | Debug y Release compilan tras resolver vcpkg con caché local; ambos CTest 21/25; generador VS regenerado y `--check` PASS; Mac pendiente. |
| Q-010 Coordinador | `a5f446c` | Android Gradle/CMake/vcpkg/toolchain | SDK34, Build Tools34, NDK27.3, CMake3.30.5, OpenXR Prefab1.1.65 y ENet ARM64 | APK compilado; manifest/ELF/firma verificados en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md); prueba física pendiente |
| Q-011 Coordinador | `a5f446c` | `src/platform/android/QuestEntry.cpp`, scripts Quest | NativeActivity/EGL/GLES, ENet lifecycle, rutas app-private, ADB explícito | Compiló en APK ARM64. `tools/quest.py --self-test` 4/4; no Quest conectada ni instalación/arranque físico |
| Q-003 Coordinador + equipo | `7ff09af` | registro/docs únicamente | Confirmar derechos, escena/puzle realmente funcional y responsable humano | BLOCKED: auditoría local encuentra en `aula_informatica_calibrada.json` 4 puertas animadas y 58 objetos; la red tiene sincronización autoritativa de puertas, pero no se identificó un puzle cooperativo completo que podamos asegurar. La licencia de la escena/modelos está unresolved y falta aprobación del equipo. |
| G0 | — | — | muestra oficial ejecutada en Quest y ruta Mac viable | BLOCKED: no hay hardware Mac/Quest; no declarar XR autónomo |
| G1 | — | — | APK ARM64 compilado y arrancando autónomo, ENet/OpenXR enlazados, reinstalación/persistencia en Quest | PARCIAL: APK real ARM64 firmado debug; OpenXR loader y ENet comprobados. ADB lista cero dispositivos; instalación, arranque y persistencia física pendientes, así que G1 no está superado. |

Los estados PASS se limitan a evidencia explícita; “implemented”, “compiled”, “automated” y “manual” se reportan por separado. Q-010/Q-011 y sus resultados están en [VALIDATION.md](VALIDATION.md). La solicitud actual autoriza el commit local de este trabajo.

## Secuencia y puertas

1. **G0 / Q-001–003:** cerrar POC oficial Quest, baseline host y derechos/escena. G0 solo pasa con muestra oficial corriendo en Quest y ruta Mac viable documentada. Si hardware no está conectado, mantener BLOCKED y avanzar preparación local reversible.
2. **G1 / Q-010–011:** un único owner CMake/Gradle y otro de platform paths/scripts, con interfaces acordadas antes de editar headers/listas compartidas. ARM64, NDK API 28, `ENet` y OpenXR obligatorios, loader Prefab/AAR sin copia duplicada. Build de escritorio preservado.
3. **G2 / Q-020–022:** OpenXR lifecycle y ambos ojos GLES con loader oficial, assets staged de forma transaccional y solo contenido autorizado. Sin migración masiva del renderer antes de G0; usar primero una escena mínima autorizada.
4. **G3 / Q-030–040:** extraer tick/input compartido sin GLFW en lógica Android; HUD/audio XR acotados; host autoritativo ENet v2 y hash de contenido coincidente. La puerta es una partida Mac–Quest LAN real sin Internet.
5. **P5–P7 / Q-050–070:** CI, packaging, updater y release se preparan sin publicar. No retrasan G3. Sin firma/cuentas/Store hasta autorización humana.
6. **P8 / Q-080:** freeze SHA, artefactos/hashes y matriz de 3 partidas de 5 min más soak 15–20 min; revisión independiente y QA manual antes de GO de entrega.

## Bloqueos activos

- **B-001 G0 hardware:** MacBook M1 Pro y Quest 3 no conectados a esta sesión. No simular; usar `HOSTS.md` cuando Carlos tenga acceso.
- **B-002 infraestructura Android:** resuelto. JDK17, SDK34, Build Tools34, NDK27.3, Platform Tools37.0.3 y CMake3.30.5 instalados localmente; APK generado. No modificar toolchain global.
- **B-008 Quest física:** ADB lista cero dispositivos. G1 requiere instalación USB, arranque, persistencia y logs en Quest; seguir [HOSTS.md](HOSTS.md).
- **B-003 base Git:** fetch denegado al escribir `FETCH_HEAD`; GitHub API confirmó `8653b998`, ref local coincidente. Integración local completada en Quest como `3ee2264` después del commit Q `bc41e93`.
- **B-004 derechos y puzle:** ver [assets/licenses/README.md](../../assets/licenses/README.md); varios modelos/audio no tienen derechos determinados. El equipo debe elegir escena y contenido redistribuible.
- **Q-003 evidencia preliminar:** `python -c` leyendo `assets/scenes/aula_informatica_calibrada.json` encontró cuatro entradas animadas tipo puerta y 58 objetos; `docs/MULTIJUGADOR_LAN.md` y `NetGameLogic.h` describen puertas sincronizadas por el host. Eso prueba mecanismo replicable, no un puzle cooperativo verificado ni derechos de distribución. No se cambió la escena.
- **B-005 protocolo/semántica:** `sceneId` no garantiza hash semántico de escena; misma build y mismo `gameplayContentHash` requeridos en demo. No cambiar protocolo v2 para resolverlo en esta fase.
- **B-006 residuos de prueba Q-011:** tres directorios temporales vacíos quedaron en el worktree del worker. El auto-review rechazó `Remove-Item` porque la instrucción del repositorio no autoriza borrar recursos; no se repitió la operación ni se tocaron otros worktrees. Se conservan hasta una instrucción autorizada de limpieza.
- **B-007 Windows CTest:** Debug y Release compilan, y en ambos fallan 4/25 (`SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests`, `RetroTests`). El generador VS ya se regeneró y su `--check` pasa. Fallos siguen pendientes de diagnóstico, sin cambios a tests ajenos de Retro.

## Consolidación local

- Commit Q-010/Q-011: `bc41e93` (`feat(android): add Quest NativeActivity scaffold`).
- Merge local de `origin/master`: `3ee2264`; conserva todos los commits locales en la feature, sin push ni cambios a master.
- Generación Visual Studio actualizada para `PlatformPaths.h`; `python tools/generate_vs_project.py --check` pasa.
- Windows Debug y Release compilan. CTest: 21/25 en ambos; los cuatro fallos están enumerados en `VALIDATION.md`.
- APK generado en `android/app/build/outputs/apk/local/debug/app-local-debug.apk`; tamaño, SHA y verificaciones en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md). Validación Quest física pendiente.
- G1 Android build completado: el APK y sus verificaciones están documentados en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md); G1 físico sigue pendiente.

## Fuentes oficiales y artefactos

- POC y versión candidata: [POC.md](POC.md), Khronos OpenXR SDK Source [releases](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases), en particular 1.1.65 (2026-10-16) y su loader Android Maven/AAR.
- Android Quest metadata consultada: Meta [OpenXR Support](https://developers.meta.com/vr/documentation/native/android/mobile-openxr/) (immersive HMD intent y Khronos loader), [Application Manifests](https://developers.meta.com/vr/resources/publish-mobile-manifest/) (target API 34 para apps nuevas del dashboard y valores current-only Quest) y [Device Setup](https://developers.meta.com/vr/documentation/native/android/mobile-device-setup/). La regla de publicación se distingue de la demo sideload.
- Arquitectura actual: [CODE_MAP.md](../architecture/CODE_MAP.md), [UI_PANELS.md](../architecture/UI_PANELS.md), [midnight-hoops/TASKS.md](../midnight-hoops/TASKS.md), [midnight-hoops/VALIDATION.md](../midnight-hoops/VALIDATION.md).
- Evidencia de ejecución por host: [VALIDATION.md](VALIDATION.md), instrucciones copiables: [HOSTS.md](HOSTS.md).
