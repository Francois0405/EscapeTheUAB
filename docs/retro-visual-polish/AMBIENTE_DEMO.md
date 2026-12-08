# Ambiente de la demo: audio, polvo y avisos de compilación

- Sonidos originales de pasos sobre suelo, puerta (apertura/cierre) y viento suave.
  Los pasos se disparan por metros reales de la cápsula, no por mantener WASD.
  La introducción, reposo, choques, teletransporte y aire no generan pisadas.
  Las puertas usan la transición de su estado GLB real, incluido el replicado,
  con atenuación espacial y un pequeño pool para que no se corten las simultáneas.
  El viento se inicia una vez al jugar y se detiene en pausa/menú/falta de foco.
  El AudioManager continúa respetando el volumen general y las voces de Hirity.
- Quest conecta el mismo AudioManager y controlador de eventos para locomoción
  continua; no reproduce pisadas al teletransportarse. Falta prueba en el visor.
- Polvo ambiental en escritorio: motas animadas pequeñas, limitadas por distancia
  y presupuesto (96 por defecto, máximo 256). Se dibujan en una llamada GL_POINTS
  con prueba de profundidad del mundo, antes del pase que limpia profundidad para
  el objeto sujeto. Sin emisión cuando las lámparas están apagadas; sin XR/estéreo
  ni editor. El preset PSX Classic y los uniformes existentes no cambian.
- La versión 5 del ini activa las motas una sola vez (incluidos ini anteriores).
  Se pueden desactivar y ajustar desde F1 > Gráficos; las siguientes sesiones
  guardan la elección. No se toca el resto de ajustes.
- Compilación: corregidos los avisos concretos de código propio (bucles,
  inicializadores, comparaciones, código muerto, temporales de material/geometry).
  En Apple se declara GL_SILENCE_DEPRECATION por usar expresamente OpenGL;
  no se ha desactivado -Wall/-Wextra ni ocultado las demás deprecaciones.
  Includes externos se clasifican como SYSTEM, conservando prioridad de NFD.
- La consulta GPU de escena cubre el mundo hasta antes del polvo; el polvo usa
  el temporizador GPU separado, sin consultas GL_TIME_ELAPSED anidadas.
- Las pruebas sin dispositivo y los análisis de C++ pueden ejecutarse en Linux;
  la compilación nativa, audición, paleta y FPS de la demo en macOS/Quest
  continúan pendientes de validación manual.
