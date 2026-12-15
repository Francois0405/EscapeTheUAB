# Contrato de integración — efectos visuales de la victoria (V7.5)

Rama `feat/vr-immersive-interface` (solo local; sin push ni merge a master).

## 1. Commit base

- Base de gameplay V7.5 (no se toca): `af22a5b` (último commit con lógica; informe en `44e34cf`).
- Interfaz de presentación para los efectos: `49b40bb` (**partir de este commit**; compila en Windows Release y Quest ARM64).
- Cadena: `b8f2d39` laberinto → `540faf9` código/caja/vaso → `006fb6f` flechas → `432706d` secuencia final → `af22a5b` Hirity verde → `44e34cf` informe → `49b40bb` interfaz.

## 2. Qué existe ya (no reimplementar)

| Pieza | Archivo / símbolo |
|---|---|
| Reloj y victoria autoritativa | `src/gameplay/run/RunClock.h`: `Clock::Escape()` (solo host/local), `ApplyAuthority()` (clientes), `FinalSequenceTime()` (s desde la validación; **negativo = sin secuencia**), `CinematicTime()` (amanecer), `FinalSequenceSerial()` (identidad de la ejecución) |
| Cronología pura | `src/gameplay/run/FinalSequence.h`: `kFinalSequenceSeconds = 4.6`, `EvaluateFinalSequence(t)`, `FinalCueTracker`, `kFinalSplashAt/ShortCircuitAt/HirityReactAt` |
| Aplicación a render + interfaz de lectura | `src/rendering/FinalSequenceVisuals.h`: `final_sequence::Apply(...)`, **`final_sequence::Current()`** (struct `Presentation`), `SetHirityWorld`, `SetImpactFromScene` |
| Tinte verde provisional de Hirity | `src/rendering/HirityOverload.h` (`Tint`, `Level`, `Spark`); aplicado como `runtimeTint` en `LegacyVgiSceneRenderer.cpp` (GL) y `QuestSceneRenderer.cpp` (GLES) |
| Racks | `src/rendering/ServerActivity.h`: `RackIds` (8), `Shutdown()/SetShutdown()` multiplica los LEDs en `RackLevels` |
| Validación del agua | `src/gameplay/interaction/InteractionRuntime.cpp` (`WaterServerHit`, `ValidateRemoteWaterEscape`, `onValidatedEscape`); vaso en `BroomPuzzleObj` (`vasoGuardado`, flag 0x20 del snapshot del puzle 3) |
| Sonido | `assets/audio/sfx/final_short_circuit.wav` (sintetizado, `tools/generate_final_sfx.py`), disparado en el cue `splash` |
| Cableado por plataforma | Escritorio: `src/app/MainLoop.cpp` (junto a `server_activity::SetTime`). Quest: `src/platform/android/QuestEntry.cpp` (mismo punto) |

## 3. Interfaz para el efecto (`rendering::final_sequence::Current()`)

Solo lectura, hilo de render, idéntica en GL y GLES (cabecera sin dependencias de API gráfica):

| Campo | Significado |
|---|---|
| `active` | hay secuencia en curso (`FinalSequenceTime() >= 0`) |
| `sequenceId` | `Clock::FinalSequenceSerial()`: sube 1 por victoria (host al resolver, cliente al recibir el resultado). Úsalo para disparar cada efecto una sola vez |
| `elapsed`, `duration` | s desde la validación y 4.6 |
| `overload` | 0..1, intensidad de sobrecarga (curva de la tabla) |
| `shutdownPhase` | 0..1, fracción de racks apagados |
| `rackLevel[8]` | 1 = encendido, 0 = apagado (orden de `RackIds`) |
| `corruptionRetreat` | 0..1 |
| `impactRack`, `impactPosition` | rack destino y su posición (espacio de juego). **`impactAuthoritative = false`**: ver §7 |
| `hirityWorld`, `hirityWorldValid` | matriz de objeto de Hirity del último fotograma dibujado, **espacio de juego** |

Para animar fuera del plazo de 4.6 s (p. ej. colapso final), usa `Presentation` más `Clock::CinematicTime()` (el amanecer
posterior dura 3.8 s); no añadas un reloj propio.

## 4. Cronología exacta (segundos desde la validación)

| t | Evento |
|---|---|
| 0.00 | Validación autoritativa: el reloj de partida se detiene (`Elapsed()` fijo). Estado `Escaped` |
| 0.05 | Cue `splash` (inicia `final_short_circuit.wav`, que incluye salpicadura, cortocircuito y apagado) |
| 0.30 | Cue `shortCircuit`; `overload` empieza a subir (suavizado 0.30→1.10) |
| 0.90 | Cue `hirityReact`: `ReactFace(1, 2.6 s)` (cara de susto, animaciones existentes) |
| 1.30 + 0.32·i | Rack *i* (0..7) empieza a apagarse; cada apagado dura 0.5 s (rack 7 acaba a 4.04) |
| 1.40–4.20 | `corruptionRetreat` 0→1 (suavizado); la corrupción baja vía `infection::PreviewOverride()` |
| 3.50–4.50 | `overload` baja a 0 |
| 4.60 | Fin de la secuencia; empieza el amanecer existente (3.8 s, `CinematicTime()`); los racks quedan apagados |

`overload = smooth(0.30..1.10) · (1 − smooth(3.50..4.50)) · (0.86 + 0.14·sin(9t)·sin(3.1t+0.7))`, sin saltos > 0.06 entre
pasos de 10 ms. Se ejecuta una vez, se reinicia con la partida (`Clock::Start`) y un cliente que se une tarde recibe el
resultado sin repetirla. En Quest la cámara no se mueve.

## 5. Sistema de coordenadas

Espacio de juego: **Z arriba**, metros, suelo en z = −3.05. Es el espacio de `SceneObject.position` y de las matrices de
objeto. Quest dibuja con `gameToXr` (en `QuestSceneRenderer`, `gameToXr_`) delante: aplícalo a lo que dibujes en XR; la
matriz `hirityWorld` se publica **antes** de ese cambio. Hirity en escena: id `hiriti`, modelo `assets/models/Hiriti.obj`.

## 6. Archivos: reservados y disponibles

**Reservados (lógica; no editar sin avisar):** `src/gameplay/**` (en especial `run/RunClock.h`, `run/FinalSequence.h`,
`broomPuzzle/`, `interaction/`), `src/networking/**`, `src/app/adapters/InteractionAdapters.cpp`, bloque de la secuencia en
`MainLoop.cpp` y `QuestEntry.cpp`, `src/scene/**`, `assets/scenes/**` (la escena la guarda el equipo vía F6), validación y
vaso (modelo, MTL y texturas del vaso son de otros compañeros).

**Disponibles para los efectos:** `src/rendering/HirityOverload.h` (sustituible o ampliable), archivos nuevos
`src/rendering/VictoryFx*.h/.cpp`, y los puntos de dibujo de efectos en `LegacyVgiSceneRenderer.cpp` (GL) y
`QuestSceneRenderer.cpp` (GLES), que solo deben **leer** `Current()`. Nuevos fuentes: `src/CMakeLists.txt` y
`python tools/generate_vs_project.py`. Mantener el presupuesto: sin luces dinámicas nuevas ni efectos de pantalla globales.

## 7. Impacto no autoritativo y cómo hacerlo autoritativo (mínimo)

La validación (`onValidatedEscape`) no recibe qué rack se apuntó, y no hay campo de red para ello. Hoy el destino es el
primer rack de `RackIds` presente en la escena, igual en todos los peers (determinista, sin red). Si se quiere el rack
real: (1) pasar `serverIndex` a `onValidatedEscape`; (2) guardar `rackIndex` (1 byte) junto al resultado y replicarlo con el
snapshot de reloj; (3) leerlo en `Presentation.impactRack`. Es un cambio de lógica/red: **lo hace Carlos, no el efecto visual**.

## 8. Previsualización en desarrollo

- Escritorio: panel de desarrollo → *Simulación* de victoria (`previewGameplayResult(true)`): ejecuta la misma secuencia
  (`Clock::Preview`, marcada SIMULACION DEVELOPER). Partida real con `clean_stain` y el script de consola de `MainLoop`.
- Corrupción aislada: `ENTORNVGI_SERVER_CORRUPTION_PREVIEW=<segundos>` o `do infection N`.
- Quest: sin panel de simulación; hay que completar la ruta real (o pedir a Carlos un atajo de desarrollo).

## 9. Conectar tu efecto sin duplicar gameplay

1. Lee `final_sequence::Current()` en tu código de dibujo; no llames a `Clock::*`, no modifiques estados globales de
   `Apply` y no crees relojes ni banderas de victoria.
2. Dispara por `sequenceId` + `elapsed` (p. ej. salpicadura en t≈0.05, arcos con `overload`, chispas por `Spark`, colapso al
   acabar). Para el instante del lanzamiento usa `elapsed` y `impactPosition`; el vaso **no** está en la mano (se guarda en el
   inventario y se usa con una acción), así que la trayectoria del agua es puramente visual desde el jugador/Hirity al rack.
3. Cuando tu efecto sustituya al tinte, deja `HirityOverload::Tint` como fallback o ponlo a 1 detrás de un interruptor.
4. No cambies tiempos de `FinalSequence.h` sin acordarlo.

## 10. Pendientes conocidos (no ocultos)

- `RunResultScreenTests.exe` aborta (`abort() has been called`, ventana de Visual C++). Causa no investigada; hipótesis: asume
  la duración antigua de victoria (3.8 s; ahora 4.6 + 3.8). Test **sin modificar**. No se han vuelto a ejecutar CTest ni las
  suites hasta que Carlos lo pida; el resto de V7.5 sin validar a mano.
- Al guardar con F6 la caja fuerte, hacerlo desde una build V7.5 para no sobrescribir el laberinto nuevo.
- Implementado en V7.6 (`feat/hirity-victory-fx`; escritorio compilado, Quest sin compilar, sin validación visual): ver §11.

## 11. Efectos visuales de la victoria (V7.6)

Archivos: `src/rendering/VictoryFx.h` (geometría pura, sin GL), `src/rendering/VictoryFxGpu.h` (dibujo GL/GLES compartido),
y los puntos de integración en `LegacyVgiSceneRenderer.cpp` y `platform/android/QuestSceneRenderer.{h,cpp}`. Solo leen
`final_sequence::Current()`: sin relojes, red ni lógica de victoria. Cabeceras únicamente: no hay fuentes nuevos que añadir a CMake.

| t (s) | Efecto |
|---|---|
| 0.05–1.6 | Salpicadura en el frontal del rack: destello húmedo (α ≤ 0.30), 28 gotas balísticas y 6 regueros |
| 0.30 → apagado del rack + 0.9 | Chispas discretas (14 ráfagas/s, 5 chispas) y un arco corto sobre el panel del rack |
| 0.30–4.5 (`overload`) | 1–6 arcos verdes alrededor de Hirity (resplandor #34CE68 + núcleo blanco-verdoso), reconfigurados a 12 Hz |
| 0.9–1.5 | Respingo: inclinación hacia atrás y +6 % de volumen (además de la cara de susto existente) |
| 0.30–3.5 | Sacudida proporcional a `overload` (≤ 2.6° y ≈ 0.7 cm) |
| 3.5–4.6 | Colapso: se hunde 0.4 m, se inclina y gira (curva c²); el brillo cae hasta −50 % |
| tras 4.6 | Hirity **permanece colapsado** durante el amanecer (`shutdownPhase = corruptionRetreat = 1`); vuelve solo al reiniciar la partida |

Un único lote (≤ 3072 vértices) y un `glDrawArrays` por ojo, mezcla aditiva sin escribir profundidad, sin luces ni
sombras ni post-proceso. Determinista por `(sequenceId, elapsed)`: ambos ojos y todos los peers generan lo mismo.

**Cambio respecto a la §3:** `hirityWorld` se publica ahora DESPUÉS de la mirada (`BlendHirityGaze`) y de la pose del
colapso, es decir, es la matriz con la que se dibujó realmente; así los arcos siguen el cubo. Sigue en espacio de juego.

**Suposiciones y límites (no validados visualmente):**
- Geometría del rack aproximada (`kRackHalfWidth/Depth/HitHeight/Top` en `VictoryFx.h`); `impactPosition` es el origen del objeto (suelo).
  La cara del rack se elige por el lado de `y` desde el que mira la cámara.
- Hirity se trata como un cubo [-1,1]³ local (su OBJ) con Z hacia arriba; los arcos salen de una carcasa de semilado 1.10.
- Sigue valiendo la limitación del §7: el rack impactado es el primero de `RackIds` hasta que Carlos lo haga autoritativo; el efecto
  consume `impactRack/impactPosition` tal cual, sin asumir el primero.
- Validado: `EntornVGI` Release (Windows) compila; prueba aislada de `VictoryFx.h` (0–4.6 s, paso 10 ms): vértices finitos, color en [0,1], múltiplo de 6, determinista, máximo 936 de 3072, vacío sin secuencia o sin rack, pose identidad en t=0 y colapso (−2.0 locales = 0.4 m) en 4.6 s. **No validado:** compilación de los shaders en runtime (GL 330 / GLES 300), APK Quest y aspecto visual.
- `RunResultScreenTests` sigue pendiente (ver arriba).
