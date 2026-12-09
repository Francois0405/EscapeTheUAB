# Quest — terminal de emergencia UAB (diseño histórico)

**Sustituido por [CINEMATIC_PAUSE.md](CINEMATIC_PAUSE.md).** Las pruebas actuales corresponden al nuevo menú centrado.

## Implementación
- Menú de pausa con cinco tarjetas de acción (Continuar, Ajustes, Multijugador,
  Controles, Salir del juego) y estado a la derecha: reloj de la partida,
  objetivo y progreso reales, cordura y versión/canal de actualización.
- Identidad original grafito, ámbar y turquesa; trazos vectoriales sin iconos
  de terceros, tarjetas achaflanadas, foco animado sin mover sus hitboxes,
  jerarquía tipográfica y rutas de navegación. La salida conserva confirmación.
- Los ajustes y teclado IP mantienen las páginas, botones, valores y callbacks
  de VrMenuModel. Una única función MakePage proporciona las coordenadas del
  dibujo y HitRow; las tarjetas de estado no reciben interacción. El menú
  queda anclado en el mundo tal como antes; no se añade giro de cámara.
- Estado LAN explícito: se indica que el mundo continúa; no se modifica
  la pausa, reloj, colisiones, interacción ni autoridad de red. Reloj
  izquierdo y misiones derechas siguen funcionando fuera del menú.
- CanvasLine genera dos triángulos por segmento; usa el atlas de Dear ImGui
  y el shader GLES existente. Solo geometría UI, no cambia shaders;
  no introduce nuevas fuentes, recursos, dependencia, sesión XR ni FBO.

## Referencias comprobadas y decisión
- https://github.com/ocornut/imgui/blob/master/docs/BACKENDS.md :
  se reutiliza el atlas existente; no se añade un segundo bucle de widgets.
- https://github.com/meta-quest/Meta-OpenXR-SDK : ejemplos nativos; una capa
  quad requiere swapchain, gestión de vida, composición y puntero coherentes
  (incluyendo la transformación mundo/espacio de seguimiento). No se activa
  antes de probar profundidad, recenter y raycast estereoscópico en visor.
- https://github.com/memononen/nanovg/blob/master/README.md : el propio README
  indica mantenimiento inactivo y requisito de stencil. No añadir para esta UI.
- https://github.com/mikke89/RmlUi : HTML/CSS-like, renderizador propio; posible
  evolución tras la entrega, no imprescindible para el diseño actual.
- https://github.com/StereoKit/StereoKit : referencia de interacción XR,
  no se importa su motor. Ningún código/imagen de ejemplo externo se copia.

## Validación
- VrMenuTests: rectángulos de las once páginas, hit-row y límites de iconos,
  navegación, foco, opciones y zonas de estado no interactivas.
- VrWatchTests: las reglas de muñeca, reloj, pose y progreso se conservan.
- Prueba de presentación en host: ejecución de BuildMenuCanvas y DeviceText
  extraídos del código con un canvas de prueba, todas las páginas y LAN.
  Vista preliminar ilustrativa con datos y fuente de prueba, no captura XR.
- Pendiente: compilar APK con SDK/NDK local y validar ambas vistas, puntero,
  teclado IP, opciones, pausa offline/LAN, tres tamaños de texto, reloj,
  misiones y 72 Hz en Quest 3. No se afirma que se haya ejecutado en visor.
