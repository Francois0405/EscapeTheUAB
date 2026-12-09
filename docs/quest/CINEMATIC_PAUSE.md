# Quest — pausa cinematográfica (iteración anterior)

Sustituida por [menús espaciales de master](SPATIAL_DESKTOP_MENU.md).
- Se sustituye el terminal de emergencia por un menú de pausa de videojuego:
  marca original centrada, cinco acciones de texto, foco cálido y una pequeña
  línea de selección. No hay barra lateral, tarjetas, bordes ni columnas de estado.
- El escenario se mantiene visible con un oscurecimiento global moderado y un
  velo de alfa interpolada detrás del texto. No se aplica pixelado, desenfoque
  de postproceso, cambio de cámara ni recursos de terceros.
- Ajustes, teclado IP, salida confirmada, indicación LAN, puntero y navegación
  por joystick conservan sus acciones. El reloj y las misiones permanecen
  en sus respectivas muñecas/HUD; el tiempo aparece discretamente en pausa
  si se eligió HUD. No se altera la autoridad de red.
- Referencias conceptuales de interfaz espacial: Meta OpenXR SDK y StereoKit.
  Se conserva el atlas de Dear ImGui, sin incorporar otro framework ni copiar
  interfaces de otros juegos.
- Validación: coordenadas y hit tests compartidos en VrMenuLayout y VrMenuTests;
  prueba de presentación en host de todas las páginas y estados. Pendiente:
  compilación APK y comprobación física de legibilidad y puntero en Quest 3.
