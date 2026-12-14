# Quest — luminarias de puertas y pizarra

- En Quest y en escritorio (cuerpos de shader compartidos en `src/rendering/AccentSurfaces.h`;
  en escritorio las dibuja `src/rendering/AccentFixtures.cpp`): una luminaria fría encima de la pizarra y dos pequeñas
  luces cálidas por marco animado, una por cada lado. Se calculan a partir de
  la geometría y orientación de la pizarra y del nodo DoorFrame al cargar.
  El marco y las hojas mantienen texturas, colisiones y animaciones existentes.
- El lavado de luz tiene caída vertical, lateral y en profundidad, conserva el
  albedo y solo se aplica al objeto seleccionado. No añade luces a los 17 slots
  de iluminación ni atraviesa paredes hacia otros objetos. No es una luz global
  de sombras físicas: el efecto se limita a estas superficies deliberadamente.
- Pizarra: dos bajadas suaves de intensidad por ciclo de 13 segundos (mínimo
  31% en la luminaria). Se usa el mismo factor para ambos ojos y para el lavado.
  No hay destello de pantalla ni apagón completo. El cuadro de la UAB conserva
  entre 48% y 68% del albedo (gamma), antes de la niebla. Piezas del puzle: sin
  cambios respecto a COMFORT_CLUES.md.
- Decisión de shader: uniforme por objeto en GLES nativo y adaptación GLES
  del Phong compartido en memoria. Una única malla opaca de luminarias,
  dibujada antes del vidrio por ojo. Sin imágenes, assets nuevos o cambios
  de JSON, shader de escritorio, protocolo o jugabilidad.
- Pruebas físicas pendientes: entrar al aula, mirar la pizarra durante 13 s,
  comprobar que ambos ojos coinciden y que las puertas cerradas son visibles
  desde ambos lados. Abrirlas y confirmar que las luminarias quedan en los
  marcos. Comprobar el cuadro y el puzle en sombra y con linterna. Verificar
  los 72 Hz y que no hay iluminación global añadida.
