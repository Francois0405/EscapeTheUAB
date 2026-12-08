# EscapeTheUAB Studio (Debug de escritorio)

No se añade otro motor ni se sustituye el editor de escenas. F6 sigue siendo
PLAY/EDIT; F1 abre las herramientas existentes con tres pestañas nuevas.
Los componentes de terceros están fijados y vendorizados, con licencias en
third_party. No hay descarga de dependencias nueva al compilar.

## Audio
- Copiar música y efectos (WAV, OGG, MP3 o FLAC) a assets/audio.
- En F1 > Audio pulsar Actualizar biblioteca, seleccionar archivo, Escuchar o
  Ver onda. La vista previa no dispara subtítulos ni eventos de gameplay.
- Mezclar efectos (pasos y puertas), ambiente (viento) y música. Los controles
  de volumen se aplican al vuelo; el volumen maestro sigue en el menú de pausa.
- Elegir archivos independientes para tres pasos, apertura/cierre, viento
  y música en bucle (opcional). Aplicar y guardar usa el motor existente,
  valida y carga los archivos. Si alguno falla no sustituye los sonidos previos.
- El archivo assets/audio/editor_mix.json permite compartir la mezcla con el
  equipo. En Debug se carga directamente del árbol fuente al reiniciar; una
  compilación lo copia a los assets de distribución. No hay música añadida por
  defecto: se conserva la experiencia original hasta elegir una pista.

## Animaciones
1. Durante la partida, F6 (EDIT), luego F1 > Animaciones.
2. Elegir instancia GLB y nodo. El primer fotograma parte del reposo o de la
   animación original. Opcionalmente importar inicio/final del GLB.
3. Elegir un fotograma con el deslizador o ImSequencer, modificar posición
   local, rotación en grados y escala, y pulsar Crear / actualizar clave.
4. Tener al menos dos claves, una en 0. Reproducir o previsualizar sobre la escena.
5. Guardar y activar en juego. Al salir del editor se usa la nueva animación al
   interactuar con E. La puerta se mueve del primer fotograma (cerrada) al
   último (abierta), y se reproduce en sentido inverso al cerrarla.

Los clips JSON están en assets/animations/clip-<id-escena en hex>/ y se guardan
por instancia: dos puertas del mismo modelo no comparten la edición. Restaurar
animación del GLB desactiva el clip en un JSON, sin tocar el modelo original.

Esta primera versión edita una pista de transformación local de un nodo por
instancia, hasta 60 s / 128 claves a 30 FPS. No es un editor de esqueletos,
cámara, escenas cinemáticas, ni mezcla simultánea de varias pistas. La edición
y los atajos son locales y Debug; la reproducción de clips guardados está
disponible en escritorio local. No se promete replicación de clips ni edición
en Quest/OpenXR.

## Developer
F1 > Developer después de recoger el móvil y antes o durante el puzle 1, en
PLAY local. Activar modo developer. Elegir resolver y revelar llave, o resolver
y recogerla. Se deshacen los movimientos legales hasta el estado resuelto,
incluido el mezclado inicial; se usa la función real de recompensa, desaparecen
las piezas y la llave se revela/recoge una sola vez. No se modifica la dificultad
de la partida normal. El segundo botón está deshabilitado: no existe aún en
esta revisión una rutina del segundo puzle que se pueda ejecutar. Cuando se
integre, conectar esa rutina en StudioPanels.cpp y UiFrame.cpp, con los mismos
controles de partida local.

## Verificación
StudioTests (keyframes, persistencia, estado de puertas y configuración),
DemoRunTests (historial del tablero), AudioPlaybackTests (decodificador y música)
y SharedInteractionRuntimeTests (recompensa y teleports Bullet).
