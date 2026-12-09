# Quest — dispositivos de muñeca

## Uso
- **Izquierda:** acerca la muñeca o el mando y mira el reloj. Pantalla de
  siete segmentos, hora de la noche, minutos reales restantes, seis tramos
  de progreso y cordura. Cada hora dura 100 segundos activos; se conserva el
  sonido y la vibración configurables. Al llegar a las seis, se muestra el
  tiempo extra tal como permite el modo Quest actual (sin cambiar sus reglas).
- **Derecha:** levanta la muñeca o el mando y mira el terminal de misiones.
  Se actualiza a partir del puzle, la disponibilidad y recogida de la llave.
  Muestra luego la exploración del laberinto. No marca la exploración como
  completada sin evento de salida; no inventa el segundo puzle ni una victoria.
  En LAN muestra exploración cooperativa y no promete una recompensa local.
- Ajustes > Reloj y misiones permite elegir cada muñeca o HUD por separado,
  aviso sonoro y vibración. Si una muñeca no tiene seguimiento, su información
  vuelve al HUD. El tamaño de texto también afecta al tamaño de dispositivos.

## Implementación original
- Referencias estudiadas (sin importar código, modelos ni dependencias):
  https://github.com/meta-quest/Meta-OpenXR-SDK (XrHandsAndControllers);
  https://github.com/wayvr-org/wayvr (concepto de interfaz de muñeca).
  El primero ofrece ejemplos OpenXR nativos; el segundo es un compositor
  Linux, no un componente directamente integrable en Quest.
- Se reutiliza la articulación XR_HAND_JOINT_WRIST_EXT de la malla de mano
  existente o el grip del mando. No se añade ninguna extensión de XR ni
  seguimiento ocular; orientación de muñeca y cono de mirada de la cabeza
  controlan la aparición. Hay histéresis y arbitraje si ambos paneles coinciden.
- Geometría procedural de pantalla y carcasa en el canvas existente; ambos
  ojos usan la misma transformación, con profundidad de escena y manos,
  sin escribir al búfer de profundidad ni modificar shaders de escritorio.
  No son modelos de reloj de terceros. Sin nuevas dependencias, sin cambios
  de protocolo, colisión, autoridad LAN, archivos de escenas ni reglas de reloj.

## Validación física pendiente
1. Levantar cada muñeca con mandos y con seguimiento de manos, alternar
   orientación y comprobar que aparecen solo al mirar, en ambos ojos.
2. Juntar muñecas, girar con joystick, caminar y soltar el mando.
3. Probar puzle, llave, panel derecho y modo LAN; cambiar a HUD y volver.
4. Escuchar un aviso de hora y revisar la vibración; comprobar pausa,
   reanudación, legibilidad de textos y rendimiento 72 Hz en Quest 3.
