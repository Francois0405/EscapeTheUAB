# DualShock 4 en escritorio

El soporte es opcional. GLFW lee controles de mandos compatibles en Windows y macOS. En Windows, HIDAPI se usa para las funciones específicas del DualShock 4 (panel táctil, barra luminosa, vibración y, solo por USB, el altavoz) por USB, Bluetooth nativo o Bluetooth mediante DS4Windows; véase [BLUETOOTH.md](BLUETOOTH.md). Si no hay HIDAPI o mando conectado, teclado y ratón siguen funcionando con normalidad. Quest no incluye este servicio de escritorio.

## Controles

| DualShock 4 | Juego | Menús |
| --- | --- | --- |
| Stick izquierdo | Moverse | Navegar (con repetición controlada) |
| Stick derecho | Cámara (independiente del framerate) | — |
| L3 | Correr | — |
| Cuadrado | Interactuar, coger y soltar objetos | — |
| R2 | Mantener para cargar y soltar para lanzar el objeto sujeto | — |
| Triángulo | Linterna | — |
| Círculo | Agacharse (mantener) | Volver / cancelar |
| Cruz | — | Confirmar |
| Options | Abrir/cerrar la pausa | Cerrar la pausa |
| Panel táctil | Abrir/cerrar misiones y cordura | — (Círculo también cierra el panel) |
| Cruceta | — | Navegar |

Teclado: **Tab** abre/cierra el panel de misiones y cordura; el resto no cambia (E, F, Esc, WASD, ratón). L1, R1 y L2 no se usan.

Lanzar/soltar: antes R2 interactuaba y mantenerlo cargaba el lanzamiento. Ahora Cuadrado interactúa y, con un objeto en la mano, lo **suelta sin velocidad** (verter/validar un químico sigue teniendo prioridad); R2 inicia la carga (`StartThrowCharge`) y al soltarlo se lanza con la misma física y velocidades que el teclado (3–15 m/s). Soltar no dispara el evento de tutorial de lanzamiento. Un botón consumido por un menú queda enmascarado hasta soltarlo, así que cerrar un menú con Círculo no agacha ni Cruz actúa en el mundo.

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
- **Bluetooth/DS4Windows:** protocolo `0x11` y CRC32 cubiertos por pruebas; el informe de entrada se verificó con el mando real por Bluetooth (428/428 CRC válidos) y el DS4 virtual (USB `0x01`). La escritura de luz/vibración por Bluetooth directo y vía DS4 virtual, la voz por Bluetooth y los menús con mando **no se han probado a mano**.
- **Integración del juego:** compilada y cubierta por pruebas automáticas de protocolo, selección de dispositivos, entrada y panel de misiones. La nueva ruta secundaria miniaudio y los controles completos del juego todavía requieren la lista de pruebas físicas anterior; no se consideran validados por el diagnóstico independiente.
- **Windows Debug:** compilación completa y CTest ejecutado en esta rama. `SceneLoaderTests` mantiene un fallo previo sobre la posición de `obj_keycard` junto al frasco químico, en archivos de escena no modificados por esta integración.

## Menús, guía visual y panel de misiones

- **Navegación:** ImGui 1.89.4 solo lee `GLFW_JOYSTICK_1` y navega por posición; con dos "Wireless Controller" y filas propias eso duplicaría sistemas. Se mantiene la selección por filas de `CinematicMenu` y se reutiliza de ImGui la entrada y su repetición de teclas (`io.KeyRepeatDelay/Rate`) alimentándola con el pad elegido (`GamepadImGui.cpp`). La navegación nativa de ImGui solo se activa en el resultado final y la página multijugador. Foco inicial en la primera fila, resaltado dorado, memoria del foco al volver de un submenú, Izquierda/Derecha ajustan sliders/combos, Cruz activa casillas y botones. Salir y volver al menú principal piden confirmación (foco inicial en Cancelar). El formulario multijugador no permite escribir IP con el mando.
- **Guía del mando:** `DualShockGuide.h`, dibujo vectorial propio con símbolos estilo PlayStation (`PlayStationGlyphs.h`); sin imágenes ni atribuciones. Aparece a la derecha en Pausa y Opciones → Controles y se escala con resolución y DPI. Los textos de interacción y tutoriales cambian a Cuadrado/R2/Triángulo/Options con el último dispositivo usado.
- **Panel de misiones y cordura:** `QuestPanelModel.h` solo reorganiza las filas de `game::objectives` que ya muestra el HUD (actual, pendientes conocidas, completadas), el porcentaje de cordura y avisos derivados de los mismos indicadores que usan los efectos (cordura baja, interferencias, menos de 60 s). No inventa progreso ni diálogos de Hirity. Mientras está abierto, el mundo y el reloj se detienen como en pausa.
