# Integración V7 (14-12-2026)

## Alcance e historial

- Base: `a550647` en `integration/presentation-prep`; `origin/master` estaba en `6cfd6c2` antes de esta integración.
- V6.6: `350129e` incorpora el aviso de linterna en la pantalla del móvil 3D y sus pruebas, sin recuperar la tarjeta del HUD.
- `perf_and_sound_fixes`: `915d6f8`, de Francois0405, integrado mediante merge con ambos padres conservados. Añade ajustes de rendimiento, agarre remoto de la escoba, máscara de tinta para el código del puzle 3 y recorte del sonido de servidores.
- El merge resolvió tres conflictos: `AudioManager.cpp` conserva `RoomGain` de V6.3 y aplica `FanTrim`; `BloodDecal` conserva el brillo `shade` de las flechas y añade `inkMask` para el código. La inicialización de la mancha especifica ambos campos para no interpretar el booleano como brillo.
- Se regeneró `visualstudio/` con `tools/generate_vs_project.py`. Incluye `PhoneScreen.h`, `PhoneScreenQuad.h`, `SignGlow.h`, `HeadWallGuard.h` y `QuestControlsPanel.h`; `--check` pasa.
- Respaldo externo al repositorio: carpeta `EscapeTheUAB-V7-backup` del espacio temporal de esta sesión, con un bundle completo verificado, referencias, parche y copia con SHA-256 de los 16 archivos locales iniciales. No se publica con el juego.
- Durante la validación se publicó `579281e` (`perf_v2`) en `master`, con marcadores de conflicto literales en `AudioManager.cpp`, `BloodDecal.cpp` y `BloodDecal.h`. Se incorporó como segundo padre de un merge adicional; en esos tres archivos se conservaron las versiones combinadas y probadas de V7. `git grep` confirma que `src/` no contiene marcadores de conflicto. El árbol de código validado no cambió por este merge.

## Rama `esp` y PR pendientes

`esp` (`0b55dd0`, dos commits exclusivos) permanece sin fusionar. Su escena se basa en un estado anterior: mueve `obj_troll2` del laboratorio, omite `obj_capsula_especimen`, el logo, la caja fuerte, el esqueleto, las notas y los ocho racks; también recupera tres luces de puertas eliminadas por Carlos. El código añade una tercera pieza oculta (`obj_pieza3_copy`) cuando el juego y el protocolo actuales representan dos, e incluye un error de sintaxis en `slidingPuzzleObj.cpp` (`recogida);` dentro de una expresión). Incorporarlo requiere acordar la intención del puzle y portar su estado de red y sus tests. La rama y su historial se conservan; no se ha sustituido el JSON de escena por el de `esp`.

El PR #25 cambia 13 imágenes de Hirity desde un fork y requiere revisión visual y de derechos. El PR #28 de Dependabot actualiza ocho Actions con cambios mayores y requiere validación de CI independiente. Ambos permanecen abiertos.

Tras la confirmación del equipo de que ya estaban inactivas, se borraron las once ramas remotas integradas: `Buscar`, `LLAVES-INVENTARIO`, `audiosHirity`, `feat/dualshock4-integration`, `feat/dualshock4-support`, `feat/story-progression`, `mejora-conectividad`, `pending-puzzle3`, `puzzle3`, `integration/presentation-prep` y `perf_and_sound_fixes`. Para cada una se comprobó su SHA remoto exacto y que era antecesora de `master`; el borrado se protegió con un lease ligado a ese SHA. Permanecen `master`, `esp` y la rama del PR #28.

| Rama borrada | SHA remoto verificado |
| --- | --- |
| `Buscar` | `6b27962132559642fb1b356f43ec8bbeca300e0d` |
| `LLAVES-INVENTARIO` | `f9dd8e6716f2203afbc8a68b95fb3912e90db675` |
| `audiosHirity` | `38cdeffc56de7e108eec9b21129b9addaea36279` |
| `feat/dualshock4-integration` | `bd49174db5dd6a24506901ad7d3d4fa838c585c7` |
| `feat/dualshock4-support` | `0127a46ea2d07d2a3dce5c5400e77d4ef89ca380` |
| `feat/story-progression` | `f939da7110db8f3ad8ffc73832035f61cd195241` |
| `mejora-conectividad` | `0e6848abc83cc11b6ef5629171b64aa00463d5ac` |
| `pending-puzzle3` | `a73ae744b9c6419674308130c5089056a8d3d52d` |
| `puzzle3` | `f7646c2969289d86efb7719631389909381471a7` |
| `integration/presentation-prep` | `350129e4a9ba3813c6c0fc13df9607db30545106` |
| `perf_and_sound_fixes` | `579281e1043d666f3542adb994bd2fd0d341526f` |

## Escena y funcionalidad

La escena fuente conserva 230 objetos, 27 elementos de arquitectura y 6 animados; no tiene IDs duplicados ni referencias a modelos inexistentes. Están `obj_troll2` en la posición manual del laboratorio, `obj_capsula_especimen`, el logo, la caja fuerte y las dos piezas ocultas originales. La escena empaquetada para Debug, Release y Android coincide por SHA-256 con la fuente. La fuente sigue siendo la referencia para el editor F6; no se ha probado un guardado sobre ella.

El código conserva los puzles 1, 2 y 3, misiones progresivas, inventario, puerta de la escoba, transporte ENet con autoridad del host, tutorial y menús VR, hand tracking, reloj, reinicio, DualShock 4, infección V9, audio de servidores y el aviso en el móvil 3D. Su funcionamiento completo aún requiere recorridos manuales. La condición definitiva de victoria **sigue pendiente** según `docs/FIN_DE_PARTIDA.md`: las pantallas de victoria de F1 son simulaciones de desarrollador, no una salida validada del juego.

## Validación automática y límites

| Comprobación | Resultado |
| --- | --- |
| Windows Debug y Release, ejecutable completo | Compilados en directorios separados del worktree de integración |
| CTest Debug | 65/65; tras actualizar la expectativa de 17 a las 14 luminarias existentes |
| CTest Release | 65/65 |
| Copia habitual en `master` | `build/windows-release` recompilado, CTest 65/65 y escena de ejecución idéntica a la fuente |
| Python `unittest discover` | 101/101; se actualizaron las comprobaciones del revestimiento y la orientación de la puerta de servidores |
| Proyecto Visual Studio | 137 fuentes; regeneración y `--check` correctos |
| Arranque Release automático | Escena y shaders cargados; fase `official` capturada, `gl_error=0` |
| Android `:app:assembleLocalDebug` | APK ARM64 compilada y verificada contra los assets actuales |

APK local verificada y preservada en la copia habitual: `build/quest-artifacts/app-local-debug-V7-184563e.apk`, 68.768.431 bytes, SHA-256 `b71d648d3ee0a4ad85aa3f8a7d115b61fa8917ec20b4dda69c66ac921fa55210`. Se copió con hash idéntico desde `android/app/build/outputs/apk/local/debug/app-local-debug.apk` del worktree de integración. No publicar el APK sin resolver las licencias pendientes en `assets/licenses/README.md`.

La captura automática usa un estado de presentación pausado: prueba carga y render inicial, no recogida del móvil ni juego interactivo. CTest de red comprueba loopback local; no equivale a LAN física entre PC y Quest. No se ha compilado macOS ni se ha instalado o ejecutado la APK en un visor.

## Checklist manual pendiente

- [ ] PC: partida nueva, recogida del móvil, una vibración, texto y tecla F en pantalla 3D, cambio a Triángulo con DualShock 4, encendido, desaparición y retorno del móvil; comprobar que no reaparece hasta reiniciar partida.
- [ ] PC: tablero y piezas del puzle 1 desde varios ángulos; puzle 2, tarjeta verde y puerta de la escoba; puzle 3, código, inventario, caja fuerte y progresión final.
- [ ] PC: recorrido por laboratorio, cápsula y laberinto; logo, flechas, ocho racks, colisiones y editor F6 sobre copia aislada.
- [ ] PC y Quest físicos: intro, hand tracking, reloj, interacción, suspensión y reanudación, audio, rendimiento, transparencia de cápsula, derrota y reinicio.
- [ ] Dos equipos: conexión LAN real, autoridad del host, puzles, snapshots, escoba remota, temporizador, reconexión y cierre.
- [ ] DualShock 4 físico: USB, Bluetooth, reconexión, barra luminosa, vibración y altavoz.
- [ ] macOS: compilar con `cmake --preset macos-debug`, `cmake --build --preset macos-debug`, `ctest --test-dir build/macos-debug --output-on-failure` y repetir en Release.

## Repetición

Desde la raíz del repositorio: `pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug -NoRun` (o `Release`), seguido de `ctest --test-dir build/windows-debug --output-on-failure`. Para el proyecto VS, `python tools/generate_vs_project.py` y `python tools/generate_vs_project.py --check`. Para Android, con JDK 17, SDK 34, NDK 27.3 y `VCPKG_ROOT` ya instalados, ejecutar `android\gradlew.bat -p android :app:assembleLocalDebug --offline --no-daemon` desde la raíz.
