# HUD de objetivos de escritorio

Implementacion local para PC (Windows y macOS). No toca menus, Quest, escena,
red, fisica, ni los ajustes visuales del juego. El HUD usa el draw list de
primer plano de ImGui y no recibe input.

- La recogida del movil usa el estado confirmado de IntroSequence. El icono
  usa la posicion real del telefono de la introduccion, proyectada con la
  camara de navegacion (FOV 60, aspecto interno, offsets visuales y pan).
- Movimiento y puerta usan los eventos confirmados del tutorial existente.
- Puzle y llave usan el estado del SlidingPuzzleObj; mover una pieza no es
  resolver el puzle. La salida requiere una victoria real (no preview).
- El registro no se impone sobre LAN ni escenas sin movil/puzle. Conserva
  el tutorial anterior durante la cinematica y en los modos no cubiertos.
- El aviso de completado no modifica el estado del juego. El reset del
  tutorial reinicia sus notificaciones; no se repiten al cerrar la pausa.
- No se inventan hitos del puzle 2 ni del laberinto. El siguiente paso tras
  recoger la llave es encontrar la salida, hasta integrar eventos reales.

Validacion manual pendiente: 1080p/4K, giro rapido frente al escritorio,
recogida, pausa, reinicio, puzle incompleto/completo, llave y multijugador.
