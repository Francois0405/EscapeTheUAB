# Quest — presentación inmersiva, sin recuadro

El menú de PC no cambia. En Quest, el título y la pausa conservan sus
opciones, tipografía y paleta, pero la composición es central y no tiene
una superficie de fondo. Solo se dibujan los textos con un pequeño contorno
oscuro para facilitar la lectura. Los submenús usan separadores discretos,
y el teclado de IP conserva sus teclas individuales.

El título se sitúa en el pasillo existente, no en la cámara elevada del PC:
X=9.95, Y=-13, Z=-1.35 (1.70 m por encima del suelo). Hay cerca de dos metros
a cada pared lateral. El menú está anclado al pasillo, 1.55 m al frente, y
respeta la profundidad del escenario. Se puede mirar alrededor físicamente,
sin que se mueva ni rote el menú. La pausa se ancla frente al jugador al
abrirla; sus letras se mantienen visibles aunque haya una pared cercana.
El reloj, las misiones, el audio y el confort del juego siguen disponibles.

La presentación tiene un límite de desplazamiento físico conservador.
A 0.45 m de dicho límite se aplica un fundido suave en ambos ojos, que
llega a negro antes de atravesar las superficies. Se indica que hay que
volver al centro. No se altera ni se bloquea el movimiento físico de la
cabeza, no se introduce giro virtual y no se cambia la posición del jugador
durante la partida. No sustituye a los límites físicos de seguridad de Quest.

Pruebas: navegación, zonas de interacción, anclaje y recentrado, fundido
en los seis sentidos y relación entre el pasillo y sus paredes en el JSON.
La validación de la imagen estéreo y el rendimiento requieren las gafas.
