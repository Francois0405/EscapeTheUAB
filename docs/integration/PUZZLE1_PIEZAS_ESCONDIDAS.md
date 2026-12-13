# Puzle 1: piezas escondidas (integración de `master` c5b634d)

Fecha: 2026-12-14. Base: `integration/presentation-prep` 4f2345d. Cambios de Jiafu: 76a7d43, 8f7d932, 6b27962 y
c5b634d (merge-base 24fae84). La integración queda como **merge sin commit** (`MERGE_HEAD` presente): al hacer
`git commit` se conserva la autoría de Jiafu y un merge posterior de `master` no repetirá estos conflictos.

## Comportamiento

- Las piezas 6 y 14 faltan en el tablero; sus copias (`obj_pieza6_copy`, `obj_pieza14_copy`) están escondidas.
- El tablero no se mueve hasta recoger las dos. Objetivos, muñeca de Quest e indicaciones lo dicen.
- Cualquier jugador recoge; el host valida distancia (2,5 m desde la cabeza) y unicidad.
- La copia encoge 0,4 s y desaparece; la pieza real aparece en su casilla.
- La recompensa (llave, puerta, cinemática 41–43) no cambia: las piezas no emiten `PuzzleKey`.

## Decisiones

| Tema | Decisión |
|---|---|
| Estado | Bits 3 y 4 de `flags` del puzle 1. La recompensa exige ambos. `aplicarEstado` es lo único que muestra u oculta. |
| **Protocolo ENet** | `kProtocolVersion` **3 → 4**: flags nuevos y solicitudes 16/17 (recoger pieza 6/14). Los pares v3 se rechazan; host y clientes deben compilarse de la misma revisión. |
| Física de las copias | Cinemáticas y fijas (no caen, no se empujan, no se agarran). |
| Posición | La pieza 6 no cambia. La 14 baja de z −0,692 a −0,873, que es donde la dejaba caer la física de la versión original. |
| Animación | Factor de escala visual por cuerpo en `PhysicsScene`; no se modifica `SceneObject.escala`. |
| `PhysicsScene.cpp` de master (`objeto.escala`) | **Descartado**: afectaba a todos los objetos dinámicos. |
| Recarga de puzles en `SceneAdapters` de master | **Descartado**: la rama ya preserva el estado al reconstruir la física. |
| Tablero inicial | El literal de Jiafu coincide con la secuencia legal que ya tenía la rama; se conserva esta para mantener el historial. |
| Guía de ruta | Mientras faltan piezas sigue apuntando al tablero, como antes; nunca señala las piezas. |
| Voz de Hirity | Mirar una copia no dispara `tutorial.puzzle` (es de un solo uso y corresponde al tablero). |
| Escenas sin copias | Las piezas se dan por encontradas (editor, escenas propias). |
| Historial del tablero | Restaurar el mismo tablero ya no borra el historial (el salto de desarrollo fallaba tras reconstruir la física). |

Sobre la auditoría externa: en c5b634d `m_tiempoAnimacion[i] += delta` sí está presente; 6b27962 solo quitó trazas y
reformateó esa función. Los otros tres puntos se confirmaron y están corregidos.

## Archivos

- Puzle: `slidingPuzzleObj.{h,cpp}`, `slidingPuzzle.cpp`, `PuzzleReward.h`.
- Red: `NetGameLogic.h`, `NetGame.cpp`, `NetProtocol.h`.
- Física: `PhysicsScene.{h,cpp}`.
- Interacción e interfaz: `InteractionRuntime.cpp`, `InteractionAdapters.cpp`, `DesktopObjectives.h`,
  `VrWristDevices.h`, `QuestEntry.cpp`, `MainLoop.cpp`.
- Escena: `aula_informatica_calibrada.json` (solo se añaden las dos copias).
- Pruebas: `HiddenPieceTests.cpp` (nuevo), `NetJuegoTests.cpp`, `tests/CMakeLists.txt`.

- Guía: `NavigationAdapters.cpp`. Proyecto VS regenerado; añade también `HorrorSequence.h`, que faltaba de la
  tarea anterior.

Conflictos textuales: el JSON de escena, `SceneAdapters.cpp`, `InteractionRuntime.cpp`, `PuzzleReward.h` y
`slidingPuzzleObj.{h,cpp}`. `PhysicsScene.cpp`, `slidingPuzzle.cpp` y `MainLoop.cpp` se fusionaron solos; los dos
primeros se revirtieron a la versión de la rama.

## Verificación

| Comprobación | Resultado |
|---|---|
| Windows Debug y Release (MSBuild `-m:1`) | Compilan |
| CTest Debug y Release | 61/61 |
| APK `localDebug` ARM64 | Compila; `verify_apk` pasa. 51.315.736 bytes, SHA-256 `e6fda2b8c927087bdb7038a575c96dc658feb9e38126a75c6d74e94ebb8f493d` |
| Pruebas Python (`tests/test_*.py`) | Pasan salvo `test_lab_navigation.test_player_routes`, que falla igual con el escenario anterior |

Cubierto por pruebas: tablero bloqueado y resoluble, alcance y visibilidad física de ambas piezas desde suelo
caminable, recogida y repetición, recogida simultánea, rechazo fuera de alcance, sincronización, cliente tardío,
reconstrucción de física, reinicio, llave y evento de recompensa único.

## Reinicio

El estado de las piezas vive en el mismo objeto que la llave y la puerta, así que se limpia por los mismos caminos:
partida nueva offline (`resetSlidingPuzzle` / recarga de escena) en escritorio. Como antes de este cambio, no hay
reinicio dentro de una sesión LAN ni recarga de puzle en `BeginPlay` de Quest, y una reconstrucción de física al
montar una sesión conserva el estado. Las pruebas cubren `iniciar()`, no el recorrido completo de menús.

## Pendiente de validación manual

- Ver las piezas en el juego: la prueba de alcance usa colisionadores, no descarta que una malla sin física las tape.
- Recogida y animación con teclado, DualShock 4 y Quest 3; textos en el panel de muñeca.
- Partida LAN real entre dos equipos (las pruebas usan transporte en memoria).
- La cinemática 41–43 no tiene cambios aquí; su activación única sigue cubierta solo a nivel de evento de llave.
