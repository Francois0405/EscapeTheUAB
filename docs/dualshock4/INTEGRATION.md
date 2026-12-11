# DualShock 4 en escritorio

El soporte es opcional. GLFW lee controles de mandos compatibles en Windows y macOS. En Windows, HIDAPI se usa solo para las funciones USB específicas del DualShock 4: panel táctil, barra luminosa, vibración y configuración de la salida del altavoz. Si no hay HIDAPI o mando conectado, teclado y ratón siguen funcionando con normalidad. Quest no incluye este servicio de escritorio.

## Controles

| DualShock 4 | Acción |
| --- | --- |
| Stick izquierdo | Moverse |
| Stick derecho | Mirar; sensibilidad independiente del framerate |
| L3 | Correr |
| L2 | Agacharse |
| R2 | Interactuar; mantener para cargar y soltar para lanzar |
| Triángulo | Linterna |
| Panel táctil | Móvil (USB/HID en Windows) |
| Options | Pausa |

Las zonas muertas de movimiento y cámara, sensibilidad, volumen físico del altavoz, ganancia digital y modo de voz se guardan en `dualshock4_settings.ini`. Las indicaciones del HUD cambian al último dispositivo que produjo una entrada.

## Audio de Hirity

- **Normal:** voz por la salida principal del ordenador.
- **Inmersivo:** voz por el endpoint de reproducción del mando, si Windows lo enumera. Si no está disponible, se usa la salida principal.
- **Presentación:** una voz lógica con ID, subtítulos y secuencia facial únicos se reproduce en el ordenador y en el mando.

La copia del mando se decodifica a mono, aplica la ganancia digital y un limitador suave. El volumen físico se conserva en los informes HID junto con RGB y vibración. La salida secundaria selecciona el endpoint del mando sin cambiar el dispositivo predeterminado de Windows. Al desconectarlo, una voz inmersiva activa continúa por la salida principal desde el cursor aproximado; las sesiones de presentación ya tienen activa la salida principal.

## Validación física en Windows

1. Conecta el DualShock 4 V2 por USB antes de iniciar el juego.
2. Desde la raíz, ejecuta `run-windows.cmd -Configuration Debug`.
3. En **Opciones → Controles**, revisa el estado del mando y ajusta zonas muertas, sensibilidad, volumen físico y ganancia digital.
4. Comprueba caminar, correr, agacharse y mirar; apunta a una puerta u objeto y prueba R2 con pulsación, mantenimiento y liberación. Comprueba Triángulo, panel táctil y Options.
5. Prueba **Normal** y confirma que la voz sale por el ordenador. Prueba **Inmersivo** y confirma que sale por el mando; compara con **Presentación**, donde debe oírse una sola voz en ambos dispositivos y mostrarse una sola línea de subtítulo.
6. Mientras se reproduce una voz, desconecta el USB y confirma que continúa por el ordenador; vuelve a conectar y comprueba la recuperación de la barra y el audio en la siguiente voz.
7. Observa los efectos de Hirity, cordura baja, advertencia y finalización del puzle. Pausa y entra al editor para comprobar que los motores paran. Sal del juego y comprueba que ambos motores queden detenidos.
8. Repite teclado y ratón sin mando conectado. En macOS comprueba controles GLFW; RGB, vibración, panel táctil HID y altavoz integrado son funciones exclusivas de Windows.

Las pruebas físicas de esta lista deben registrarse como ejecutadas solo después de realizarlas en el equipo correspondiente. Los tests automatizados cubren las matemáticas de entrada, prioridades de efectos, formato HID y procesamiento de audio; no simulan una sesión audible ni el hardware USB.

## Estado de validación

- **Diagnóstico físico:** Carlos confirmó en DualShock 4 V2 por USB que la voz de Hirity se reproduce por el altavoz integrado y que el control del volumen físico corrigió el nivel bajo.
- **Integración del juego:** compilada y cubierta por pruebas automáticas de protocolo, entrada y prioridades. La nueva ruta secundaria miniaudio y los controles completos del juego todavía requieren la lista de pruebas físicas anterior; no se consideran validados por el diagnóstico independiente.
- **Windows Debug:** compilación completa y CTest ejecutado en esta rama. `SceneLoaderTests` mantiene un fallo previo sobre la posición de `obj_keycard` junto al frasco químico, en archivos de escena no modificados por esta integración.
