# Pantallas de resultado (escritorio individual)

- El reto de 10 minutos termina en derrota al agotarse el tiempo activo. Pausa, F1,
  editor, perdida de foco y capturas no consumen el cronometro. La cordura no causa derrota.
- `finishGameplayRun()` es el punto de entrada para el evento validado de escape.
  Todavia no existe la condicion completa de salida; **no** conectar a la primera llave,
  a una puerta generica ni dar por resuelto el puzle 2. El controlador de progresion debe
  verificar los requisitos acordados y llamarlo una sola vez. No toca cerraduras ni puzle 2.
- Resultado dorado (victoria) o rojo (derrota): tiempo final, cordura y split de primera llave.
  No inventa estados del segundo puzle. Se detienen controles, fisica, cronometro y audio
  ambiental; al volver a jugar se recarga la escena guardada, se crea el jugador en el spawn,
  se reinician intro, movil, Hirity, puzle 1, puertas/objetos de la escena, y cordura.
  Los cambios sin guardar del editor no se descartan ni generan resultados.
- F1 > Tutorial y cordura > Resultado de partida (Developer): Probar victoria / Probar derrota.
  Se ven las pantallas reales, marcadas SIMULACION DEVELOPER. No altera los requisitos de escape.
  Se conserva la opcion de congelar el cronometro de ensayo (no equivale a ganar).
- LAN: la derrota por tiempo la decide el host; el cliente no adelanta su propio plazo y reacciona
  al resultado recibido. Quest muestra la aparición final y el texto FIN.
- Validacion manual: probar derrota, volver a jugar, comprobar intro y objetos/llave iniciales;
  probar victoria desde F1, regresar al menu y jugar de nuevo. Verificar que ESC y WASD no
  reanudan la partida desde el resultado y que el reloj no avanza durante pausa/F1.

## Reloj nocturno y secuencias finales
- El HUD presenta 00:00 AM, 01:00 AM, ... 05:00 AM. Cada hora dura 100 s
  de juego activo; 06:00 AM equivale a 600 s. No cambia la duración real.
- Derrota: giro hacia Hirity, corte a un plano aislado de su modelo verde con
  la cara original 04, aproximación flotante, audio verificado existente
  `assets/audio/hirity/dialogue/search/come_55.ogg` y subtítulo, fundido a FIN / NO HAS HUIDO.
  El catálogo atribuye esa grabación a Voz; sustituirla si se graba específicamente a Hirity.
  No se teletransporta el objeto físico ni se dejan luces/shaders alterados.
- Victoria: epílogo de amanecer, rueda horaria original 05:00 AM -> 06:00 AM,
  luego HAS ESCAPADO con el tiempo real de la partida. No necesita esperar hasta 06:00
  si el evento de escape validado ocurre antes. La animación no consume tiempo de juego.
- F1 permite probar ambos desenlaces completos; siguen marcados SIMULACION DEVELOPER.
  La condición final real continúa pendiente del controlador de progresión.
- Issue #10 (diseño histórico): fotografía botánica -> mezcla de cuatro recipientes
  -> llave del almacén -> recoger fregona y limpiar mancha/revelar pista ->
  lanzar Hirity contra una lámpara concreta para revelar/activar combinación -> salida.
  Issue #24 menciona el laberinto y la mancha final. Posiciones/solución definitivas
  no confirmadas; no se cambia el orden ni se introduce un final falso.
