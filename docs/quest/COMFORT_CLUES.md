# Quest — giro cómodo e imágenes legibles (2026-12-08)

## Decisión de diseño
- En Quest se reemplaza el giro continuo predeterminado (90°/s) por saltos de
  30°, uno por inclinación del joystick derecho. Hay un fundido estéreo breve
  (75 ms al negro, un único cambio de yaw, 125 ms de vuelta). No gira continuamente
  mientras se mantiene el joystick; hay que volver al centro. La cabeza física
  sigue el tracking normal. El menú, pérdida de foco/tracking y teletransporte
  impiden iniciar o completar un giro pendiente.
- Se conserva la velocidad de marcha y la opción de viñeta. Preferencias antiguas
  con giro continuo se migran una sola vez (quest_turn_v2); las demás preferencias
  se mantienen. En Ajustes > RV, Tipo de giro permite volver a Continuo de forma
  deliberada. Ángulo / velocidad ajusta 15–90° por salto, o la velocidad continua.
  Equilibrado y Confort usan saltos; Libre conserva giro continuo.
- La pizarra usa Material.005_baseColor.png, la fotografía de las columnas de la
  UAB usa cuadro_puzle_1.png y las 15 piezas del puzle usan UAB-split/{1..15}.jpg.
  Las piezas conservan el mínimo del 90% en espacio gamma. El cuadro tiene
  mínimo del 48% y máximo del 68%; la pizarra, mínimo del 28% complementado
  por una luminaria local con parpadeos suaves (ver ACCENT_LIGHTS.md).
  Se conserva el contraste sin sumar blanco uniforme a texels negros.
- Decisión de shader registrada: uniforme local uQuestClueLight en GLES nativo
  y en la adaptación GLES en memoria de Phong. Se calcula por lote al cargar,
  solo para coincidencias precisas de textura/material, sin búsquedas de disco
  al dibujar, sin cambiar el shader de escritorio. Los OBJ
  con material sobreescrito, marcos, lados, paredes, vidrio, GLB y luces quedan
  sin el mínimo de iluminación. La distancia y la niebla siguen aplicándose.
  No se cambian geometría, imágenes originales, JSON, gameplay ni reglas LAN.

## Validación física pendiente (Quest 3)
1. Actualizar con los datos anteriores intactos; observar log "Comfort
   preferences" con turn=snap y snap=30. Mantener el joystick inclinado varios
   segundos: solo debe girar una vez. Devolverlo al centro y repetir.
2. Abrir menú durante el fundido o perder tracking: no debe ocurrir un giro
   inesperado. Probar ambos sentidos, y que un giro de cabeza real no funde.
3. En Ajustes > RV, cambiar ángulo, probar modo continuo si se desea, volver a
   saltos. Reiniciar para verificar persistencia.
4. Mirar de cerca pizarra, cuadro UAB y las 15 piezas del puzle con iluminación
   ambiental normal y oscura. Sus bordes deben seguir oscuros; la fotografía
   conserva contraste. Probar ambos ojos y los dos modos de shader.
   El log "Quest printed clue surfaces" indica cuántos lotes se han reconocido.
5. Si el giro provoca mareo, quitar el visor y no forzar la prueba.

## Comprobaciones automáticas
VrMenuTests cubre migración, persistencia, límites de ángulo, un único giro a
72/90/120 Hz, cancelación por pérdida de foco y clasificación de texturas.
