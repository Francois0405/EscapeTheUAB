# Linterna y HUD del reto
- Escritorio: origen cercano al ojo, desplazamiento limitado por el rayo de Bullet,
  direccion alineada con la mirada, haz suave y especular moderado. No se toca el modelo de movil.
- Phong: slot 3 usa hasta 24 cajas de colision activas y cercanas (incluidas puertas
  y objetos dinamicos). Excluye la capsula del jugador y cajas que contienen el origen.
  Suaviza intersecciones rasantes y caras receptoras. No es un shadow map por triangulos:
  depende de la precision de los colliders.
- Decision de interfaz GPU: se mantiene el nombre PhongOccludersBlock, sus campos
  anteriores y todas las 17 luces; se anade al final un array de 24 cajas para slot 3.
  UBO std140 pasa de 2880 a 4800 bytes, por debajo de 16 KiB. Quest dimensiona su
  UBO segun el shader y mantiene desactivado slot 3; no se activa una nueva linterna XR.
- Resto de luces, rebote, presets PSX, fisica y protocolo: sin cambios.
- Prueba manual macOS pendiente: encender/apagar F frente a libros, mesa, silla y pared;
  mirar hacia abajo y acercarse. El haz sigue la mira, sin atravesar el mueble grueso.
  Comprobar que el tablero no queda oculto, las ventanas siguen visibles y no hay caida
  de FPS perceptible. Revisar 10:00 al inicio y extra al superar el reto.

## Correccion 2: sombras reales
- La primera aproximacion OBB no era suficiente en la prueba de macOS.
- Se conserva como fallback, pero escritorio FPS ahora genera un mapa de profundidad
  de 1024 x 1024 desde el foco, con las mallas OBJ opacas, la misma transformacion del
  mundo, las puertas GLB animadas y las piezas habilitadas. Cristales transparentes
  y viewmodels no proyectan sombra de mundo. PCF 3x3 con sesgo en metros.
- Se reduce la saturacion de superficies cercanas; no se cambia el preset PSX.
- Decision GPU: se anaden tres uniforms opcionales uFlashlightShadowEnabled,
  uFlashlightShadowVP, uFlashlightShadowMap. Los nombres existentes, las 17 luces,
  el UBO de 4800 bytes y los contratos LAN/JSON siguen intactos.
  Quest y VR/estereo conservan el fallback; el mapa no se activa para cada ojo.
- Se cambia el rotulo del HUD a HUYE DE LA UAB + cuenta atras.
- Pendiente comprobar la partida en macOS, incluyendo FPS y casos de colision.
- Validacion aislada con EGL/Mesa: enlazaron Phong desktop y la variante GLES;
  mapa de profundidad real con receptor tras un cuadrilatero: rojo 0 frente a
  83 sin el mapa, lateral 72 en ambos, cara del oclusor iluminada. Prueba de
  cronometro C++ Debug y Release correcta. No equivale a compilar el juego
  completo ni medir rendimiento/navegacion real en macOS.

## Correccion 3: puertas y paredes
- Los cinco GLB de puerta aportan sus cajas de hoja y marco en la pose actual,
  sin depender del cache estatico. Luz directa, rebote y linterna consultan
  estas cajas; se conservan el mapa de sombras de la linterna y las 17 luces.
- Las paredes con aperturas aportan sus secciones solidas, no una caja completa
  que cerraria el hueco incluso con la puerta abierta.
- El UBO compartido conserva los primeros 4800 bytes y añade 32 cajas para
  paredes con aperturas y 24 para animados (9280 bytes en total, por debajo
  del minimo garantizado de 16 KiB en GL/GLES).
- Se sustituye la unica referencia restante al material industrial antiguo
  del laberinto por el mismo ladrillo oscuro y normal de sus paredes vecinas.
- Prueba manual macOS/Quest pendiente: abrir/cerrar las puertas con las luces
  encendidas, comprobar ausencia de luz directa/rebote al otro lado y paso de
  luz por el hueco abierto. La luz ambiente global no se elimina.
