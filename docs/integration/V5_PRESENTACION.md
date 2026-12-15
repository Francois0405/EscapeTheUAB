# Preparación de la presentación (rama integration/presentation-prep)

Decisiones de esta fase. El protocolo LAN sigue en v4 y no se cambian ids ni claves JSON existentes.

## Cambios de contrato, todos aditivos

- Uniforms nuevos: `uHirityFill` (escritorio), `uHintFlat` y `uHintLamp[2]` (escritorio y Quest). En
  escritorio se añaden además los uniforms de luminarias que Quest ya usaba.
- Las 17 luces de la escena no cambian. El shader tiene 13 ranuras de lámpara: cuando la tormenta del menú
  no la usa, la ranura 2 se presta a la lámpara atenuada del pasillo, que antes se quedaba fuera.
- Objetos nuevos en la escena: `story_flower_note`, `story_maze_note`, `lab_safe`.

## Notas, placas y caja fuerte

- Textos en `src/gameplay/story/Notes.h`. Leer una nota es local de cada jugador, no pausa el reloj y no
  otorga nada. En escritorio se releen desde el inventario (Tab). Quest no tiene inventario: se releen
  volviendo al papel.
- Puzzle 3: el teclado de código 4695 abre `lab_safe`; se muestra `cajaFuerteAbierta.obj`, se desactiva la
  colisión cerrada y aparece `obj_water` dentro como objeto recogible.
- Pistas químicas: tres avisos, uno cada 75 s junto a la planta, sin cantidades.

## Susto «No mires detrás de ti»

`src/gameplay/hirity/BehindScare.h`: tras aceptarse y sonar entera la frase `hiro.ambient.18`, si el jugador
gira 140° en los 8 s siguientes aparece una copia visual de Hirity. Una vez por partida y por jugador. Se
desactiva con «Sustos intensos» (Ajustes en escritorio, Accesibilidad en Quest). Sonidos generados con
`tools/generate_scare_audio.py` y `tools/generate_plaque_audio.py`.
