# Sanity: cordura y latido

La cordura es una señal de tensión local del cliente, no un impedimento para jugar.
En escritorio pasa de 100 a 0 % en 900 segundos (15 minutos): a los 10 minutos queda aproximadamente un 33 % de juego activo.
No consume tiempo durante la introducción, pausa, editor, F2, OpenXR o pérdida de foco.
Un valor de cero no bloquea la interacción ni provoca derrota automática.

- HUD pequeño arriba a la derecha: porcentaje, barra fina y trazo ECG.
- Por debajo del 90 %, doble latido original (lub-dub), de 64 a 112 BPM.
  El volumen relativo escala de 0,16 a 0,55 y respeta el volumen maestro.
  El ECG pulsa brevemente con cada uno de los dos golpes. El sonido se precarga,
  no es espacial, no genera subtítulos y se detiene al pausar.
- Sin tintes de pantalla, texto gigante, lluvia de caracteres, glitches,
  deformación de geometría, pixelación adicional ni temblor de cámara.
  Los uniforms anteriores se conservan con intensidad cero. El preset retro sigue intacto.
- La duración se puede ajustar en el menú de depuración entre 10 y 3600 s.
- La muestra `assets/audio/sanity/heartbeat.wav` es original y sintetizada para
  EscapeTheUAB: dos impulsos con senoidales amortiguadas y ruido de baja amplitud,
  mono PCM 16 bits, 22.05 kHz. No usa grabaciones ni assets de terceros.

## Implementación y pruebas

`Sanity.h` contiene la degradación y el reloj de latidos (lógica pura).
`MainLoop.cpp` controla cuándo avanzar y reproducir/pausar el audio.
`RuntimeUi.cpp` dibuja el indicador. Los efectos históricos permanecen como código
de referencia sin ejecutarse en el juego. No se toca Bullet, ENet, la autoridad del
host ni los demás jugadores.

`SanityTests` verifica el reloj, los límites del BPM/volumen, la pausa, el reinicio
y la ausencia de desplazamiento de cámara y tinte. La comprobación manual de la
mezcla de audio y HUD en macOS/Windows sigue pendiente.
