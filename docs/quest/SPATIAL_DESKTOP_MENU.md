# Quest — menús del escritorio en el espacio (iteración anterior)

La presentación actual se describe en [menú inmersivo sin recuadro](IMMERSIVE_TITLE_CORRIDOR.md).

- Al arrancar, Quest muestra el menú principal de master: UAB / VGI, ESCAPE /
  THE UAB y JUGAR, MULTIJUGADOR, OPCIONES, CREDITOS y SALIR. La cámara utiliza
  el punto de vista del pasillo de RuntimeRenderer, sin inclinación ni giro
  artificial de la cabeza. No se inicia el reloj ni la simulación local antes
  de JUGAR. Se conserva el mecanismo de sesión LAN (si se entra en multijugador,
  el servidor sigue simulando).
- La pausa reproduce PAUSA / SECTOR EN PAUSA y REANUDAR, OPCIONES y MENU
  PRINCIPAL. La gradación oscura está en la superficie del menú; no oscurece
  todo el visor. Se usa el mismo tipo de letra embebido de ImGui y la misma
  paleta de master. Las opciones de Quest, controles, reloj, misiones, audio
  y accesibilidad siguen disponibles. El teclado IP sigue siendo espacial.
- En ambas pantallas se captura una superficie fija a 1,35 m al abrir.
  Se puede girar físicamente 360 grados y mover la cabeza; la superficie no
  sigue la mirada, ni rota durante el cambio de página o la aparición.
  La cara posterior no se dibuja. El rayo y ambos ojos comparten la misma
  transformación. El joystick derecho sigue navegando opciones, no gira la
  cámara mientras están abiertas. B vuelve o reanuda en pausa; en inicio B
  no omite JUGAR. Solo una acción explícita de recentrado recoloca el panel.
- MENU PRINCIPAL vuelve a la vista del pasillo sin destruir la partida;
  JUGAR reanuda dicha partida si ya se había empezado. La cámara de
  presentación no modifica la posición física del personaje. Al cambiar
  entre presentación y juego hay una breve transición negra binocular.
- El escritorio, el renderer PC y sus assets no se cambian. Sin dependencias
  nuevas ni recursos de terceros.
- Pruebas: navegación y acciones de todas las páginas; orden y geometría de
  filas; reloj sin iniciar; orientación inicial, giro físico de 180 grados,
  cara posterior y recentrado de referencia. El APK y la legibilidad estéreo
  requieren validación en las Quest físicas.
