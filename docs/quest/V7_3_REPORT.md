# V7.3 — candidato local de final multiplataforma (15-12-2026)

## Alcance e historial

- Rama: `feat/vr-immersive-interface`. No se ha hecho push ni merge a `master`.
- Punto de recuperación: tag local `v7.3-pre-merge-128b121`, que apunta al informe V7.2 y preserva todos sus commits.
- Merge local `7e9676b` incorpora `208d3f6` (caja fuerte, vaso, escena, navegación e interacciones) y `256a8fe` (posición y colisiones finales del vaso). Los cambios no estaban en V7.2. Se resolvieron dos conflictos: `VrWristDevices.h` conserva el panel de muñeca V7.2 y nombra la caja fuerte; `QuestSceneRenderer.cpp` conserva la calcomanía de sangre y omite objetos invisibles. La escena F6 de master se integró sin sustituir el ajuste V7.2 del collider de la tarima.
- Código y regresiones V7.3: `2e88d38`. Corrección `const` para compilar Quest: `1a09bf4`. El APK final corresponde al código de `3d31ab3` (regla compartida de victoria); los commits posteriores de documentación no alteran ese código.
- `finDePartida` coincide con `origin/master`; `release_files` es antecesora de master. `esp` conserva dos commits exclusivos antiguos y queda fuera.

## Regla de victoria

La caja fuerte, su variante abierta, el vaso y `aplicarEstadoCajaFuerte()`/`actualizarCajaFuerte()` proceden de master. El código erróneo no la abre; el correcto cambia malla, colisión y disponibilidad del vaso. `obj_Glassware` no sirve como vaso final.

PC y Quest usan `InteractionRuntime` para ofrecer `UseWaterAtServers` solo si el jugador sostiene `obj_water`, tiene resueltos los puzles 1 y 3 y recogida la tarjeta del puzle 2, y el primer cuerpo alcanzado por el rayo es un rack de servidores. El vaso conserva la excepción física de master mientras está agarrado y recupera contactos al soltarlo. La línea de visión del rayo impide activarlo a través de un obstáculo.

Offline y el host resuelven con `run::Clock::Escape()`, que solo acepta un resultado antes del plazo. Quest libera el agarre, detiene el reloj, inicia la música final, avanza la secuencia de victoria sin mover la cámara y muestra el resultado y la ruta al menú. Al regresar al menú se reconstruyen mundo, puzles, reloj, origen virtual e interacción. El reloj izquierdo y el HUD VR no se cambiaron.

Un cliente envía por el protocolo existente una solicitud mínima `kEvWaterEscapeRequest` con su rayo. El host comprueba propiedad autoritativa de `obj_water`, progresión, pose disponible del peer, proximidad entre cabeza y origen de interacción, ausencia de obstáculo entre ambos y primer impacto en un servidor. Solo entonces invoca la misma resolución de partida. El resultado y temporizador se replican mediante el snapshot `RunClockState` existente; Quest publica también la fase `Finished`. La nueva solicitud no declara una victoria del cliente. El host sigue contando tiempo mientras tiene abierto su menú local; ante un empate de llegada con el plazo, su evaluación del reloj precede a la solicitud en ese fotograma. Repeticiones posteriores no cambian un resultado ya fijado.

Después de abrir la caja fuerte, las misiones PC y muñeca derecha Quest piden recoger el vaso; al sostenerlo, indican el uso en los servidores. Quest muestra los controles de Grip/gatillo contextualmente. No se añadió otra mecánica para verter agua.

## Puzle químico y escena

Se preserva la dificultad decidida en `689d6b5` y la corrección textual `d098683`: la nota del superviviente no revela la flor, la nota de la flor plantea reconstruir la combinación sin expresar la equivalencia color‑dosis y el dispositivo se denomina «escáner» (el televisor visible del laboratorio). Las aclaraciones V7.2 explican cómo agarrar, dosificar y validar, sin mostrar objetivos ni cantidades correctas. El contador de seis colores, confirmaciones, Grip/gatillo, aviso de error y localización de la tarjeta se conservan.

`ChemistryHelp` mantiene tres ayudas en orden, tras 75 segundos activos cerca del banco cada una: observar la flor, contar sus colores y comprobar en el escáner. La ayuda se reinicia al empezar otra partida, no avanza durante el menú Quest ni la pausa/F1 del escritorio, y usa estado químico autoritativo en red. No se muestran todas al inicio.

La escena integrada mantiene las posiciones y físicas de los seis frascos, `obj_Glassware`, `obj_keycard` y `obj_televisionVintage` de master. Los dos fallos antiguos de `SceneLoaderTests` correspondían a expectativas anteriores a las ediciones F6: recipiente y tarjeta ya no comparten la misma cota, y `frasco_muestras_sur` es decorativo estático. Ahora el test comprueba que recipiente y tarjeta siguen siendo dinámicos y próximos; `BroomPuzzleTests` verifica la visibilidad y física iniciales y posteriores de la caja fuerte. No se movió ningún objeto para hacer pasar las pruebas.

Los seis OBJ optimizados en `00674de` conservan exactamente sus blobs Git. El OBJ del vaso es el de master. En el APK, la escena, ambos modelos de caja fuerte, el vaso y los seis OBJ optimizados coinciden byte a byte con la fuente.

## Validación automática

| Capa | Resultado |
| --- | --- |
| Windows Debug y Release | Compilación completa con el lanzador oficial, sin arrancar el juego |
| CTest Debug | 68/68 en el commit de código `2e88d38`; la corrección posterior solo afecta a Quest |
| CTest Release | 68/68 en el commit de código `2e88d38` |
| Python `unittest discover` | 120/120 |
| `tools/quest.py --self-test` | 7/7; son fixtures del script, no ejecución en visor |
| Proyecto Visual Studio | `generate_vs_project.py --check`: 137 fuentes |
| Android | `:app:assembleLocalDebug` y verificación de APK/ARM64 correctos en `3d31ab3`; no se usó ADB |
| Regresiones focalizadas | Escena, física del vaso, puzle 3, línea de visión, progresión, misiones, reloj, transporte de solicitud, ayudas progresivas y menús |

Una ejecución de `NetJuegoTests` falló en la aserción preexistente «c1 ve moverse a c2» y pasó al repetirla. La suite Debug completa posterior pasó 68/68. No se afirma que esto pruebe una LAN física.

APK local: `build/quest-artifacts/app-local-debug-V7_3-3d31ab3.apk`, **74.066.082 bytes**, SHA-256 `6561D0AC69560C55348A95C03FEC3811EBEC062462D01EA5C49B0C6684DBFD76`. `quest.py` verificó assets y biblioteca ARM64; `apksigner verify --verbose` confirmó firma v2 con un firmante. El nombre de commit incrustado en la configuración nativa es `3d31ab3`. CTest final en `3d31ab3`: Debug 68/68 y Release 68/68. Los 208 JSON/OBJ/MTL del APK coinciden byte a byte con la fuente. No publicar el APK mientras haya licencias sin resolver en `assets/licenses/README.md`.

## Ramas pendientes y validación física

- `origin/audiosHirity` tiene el commit exclusivo `131df48`, que reemplaza dos OGG (`damegehiritylong.ogg` y `holahiritygallego.ogg`) por versiones más pequeñas. Sin escucha y aprobación de estas tomas no se incorporó.
- `origin/integration/presentation-prep` tiene el commit exclusivo `530ce7a`, con 248 líneas de cambios de escena. Se conserva para revisión F6 y no se fusiona sobre la escena reciente de master sin conocer la intención de cada objeto.
- `origin/esp` sigue fuera por los conflictos de escena y puzle documentados en `docs/integration/V7_FINAL_INTEGRATION.md`.

Pendiente para Carlos en PC y Quest 3 físicos: recorrer los tres puzles sin indicaciones externas; confirmar alcance y legibilidad de notas, escáner y ayudas a los 75/150/225 s; abrir caja, recoger/soltar/recoger vaso, bloquear uso tras pared, ganar una sola vez, volver al menú y empezar otra partida. Repetir con host y cliente en ambos dispositivos, entrada tardía, reconexión, temporizador cerca del plazo, poses, sprint y teletransporte. Quedan sin ejecutar la partida LAN física, ejecución XR visible y macOS. El código de validación remota tiene pruebas de sus capas (solicitud, propiedad, rayo y bloqueo físico), pero no una prueba automática integral de la secuencia host‑cliente hasta la pantalla de victoria.
