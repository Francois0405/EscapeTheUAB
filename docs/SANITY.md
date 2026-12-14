# Sanity: cordura y exposición al núcleo

La cordura es una señal de tensión local del cliente, no una condición de victoria o
derrota. Se deteriora durante el gameplay activo usando la duración base de 900 segundos;
dentro de los límites físicos de la sala de servidores se acelera a x3 al inicio, x5,5 a
los cinco minutos y x8 a los diez minutos. La región se deriva de las mismas paredes reales
que usa el audio; una puerta abierta o una habitación contigua no amplían la zona.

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
- El latido original (lub-dub) escala de 58 a 92 BPM con ganancia moderada; baja durante
  las voces de Hirity y se suspende al pausar.
- Las capas continuas de escaneo, glitches, lluvia, ojo de pez y temblor no se activan
  por cordura baja. Las alteraciones visuales de los puzles son pulsos de 4 s: ataque
  suave de 350 ms y desvanecimiento, con intensidad acotada según la cordura local.
- La exposición de servidores solo modula sutilmente la iluminación periférica en
  escritorio y la atmósfera de Quest. Quest no usa ojo de pez, deformación de proyección
  ni camera shake; la pose OpenXR permanece intacta.
- Los pulsos de los puzles 1 y 3 se publican como eventos fiables del host. No forman
  parte del snapshot, por lo que un cliente tardío o una reconexión no repite el efecto.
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

`SanityTests` cubre exploración sin pérdida, deterioro al exponerse, multiplicadores,
salida, pulso temporal, pausa, reinicio y persistencia de cordura perdida. `NetJuegoTests`
cubre el evento de pulso y su ausencia en snapshots tardíos; `ServerRoomTests` cubre los
límites de región y curvas de carga. La apariencia del pulso y el balance audible aún
requieren revisión humana en escritorio y visor; no se declara validación física.
