# Sanity: cordura y exposición al núcleo

La cordura es una señal de tensión local del cliente, no una condición de victoria o
derrota. Fuera de la sala de servidores pasa de 100 a 0 % en 900 segundos de juego
activo. Dentro de sus límites físicos se deteriora a x3 al inicio, x5,5 a los cinco
minutos y x8 a los diez minutos. La región se deriva de las mismas paredes reales que
usa el audio; una puerta abierta o una habitación contigua no amplían la zona.

La cordura acumulada no se restaura al salir. Una exposición temporal aparte aumenta
suavemente dentro de la sala y se desvanece en unos 3,6 segundos al abandonarla.
Exposición y cordura permanecen locales por jugador. El reloj de infección compartido
por cada cliente es el `runClock` existente; esta mecánica no introduce cronómetros.

No se avanza durante pausa, menús de partida, introducción, editor, F2, pérdida de foco
ni el tutorial inicial. Quest aplica la misma lógica con la posición de la cabeza
convertida a coordenadas del juego. A cero no hay derrota automática ni bloqueo de
interacción.

## Presentación visual y audio

- El HUD muestra porcentaje, barra fina y pulso ECG.
- El latido original (lub-dub) escala de 64 a 112 BPM y respeta el volumen maestro.
- Escritorio reactiva las capas existentes de `SanityEffects` (escaneo, glitches y
  lluvia) solo durante el juego. La intensidad combina cordura acumulada con exposición
  temporal, acotadas para mantener objetivos y subtítulos legibles.
- Quest combina una viñeta periférica limitada a 0,22 con la viñeta de confort. No usa
  ojo de pez, deformación de proyección ni camera shake; la pose OpenXR permanece intacta.
- Los efectos no cambian física, colisiones, protocolo ENet ni el aspecto aprobado de
  HIRITY CORRUPTION V9.

La duración base se puede ajustar desde las herramientas de depuración entre 10 y
3600 s. `assets/audio/sanity/heartbeat.wav` es una muestra original sintetizada para
EscapeTheUAB, mono PCM 16 bits a 22,05 kHz.

## Implementación y validación

`Sanity.h` contiene deterioro, exposición temporal y reloj de latidos. `EnvironmentAudio.h`
deriva la región desde las paredes de la escena y la comparte entre exposición y mezcla
ambiental. `MainLoop.cpp` y `QuestEntry.cpp` controlan avance, pausa y audio; el overlay
de escritorio vive en `SanityOverlay.cpp`.

`SanityTests` cubre degradación, multiplicadores, exposición, pausa, reinicio y
persistencia de cordura perdida. `ServerRoomTests` cubre los límites de región y curvas
de carga. Aún requieren validación humana la lectura del overlay en Windows/macOS y la
comodidad de la viñeta en un visor; la mezcla percibida de ventiladores tampoco se ha
validado en hardware. No existe una ruta activa confirmada de ojo de pez en el código
revisado, por lo que no se declara implementada.
