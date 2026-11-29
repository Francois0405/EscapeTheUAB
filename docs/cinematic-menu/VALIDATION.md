# Cinematic Retro Menu — implementación y validación

## Implementado

- Menú principal, pausa, opciones, créditos y acceso al multijugador con una capa de presentación separada en `src/ui/CinematicMenu.cpp`.
- Fondo del escenario activo con velo oscuro en gradiente y viñeta discreta; ya no se carga la imagen de Hirity para tapar el escenario.
- Menú vertical a la izquierda, logotipo tipográfico, filas dibujadas a medida, marcador pixelado, desplazamiento y color de hover interpolados con delta time, pulsación breve y fundido entre pantallas.
- Navegación por ratón, flechas y Enter. Escape cierra subpantallas; en la raíz conserva el comportamiento de pausa/reanudación existente.
- Opciones conectadas a los estados actuales: volumen maestro, controles gráficos ya presentes en `retro::Settings`, ayuda de teclado y ajustes de subtítulos/avisos existentes. No se añadieron remapeo, sensibilidad ni opciones de pantalla que no tengan backend.
- La pantalla Multijugador abre `DrawMultiplayerPanel` y sus callbacks actuales. No se modificó ENet ni el protocolo.
- Las ventanas heredadas y herramientas F1/F4 no se muestran encima de los menús; F4 arranca cerrado y sigue disponible durante el juego.

El volumen maestro conserva su persistencia anterior (solo durante la sesión). Los parámetros de imagen, subtítulos y avisos siguen usando `retro_settings.ini`. No se modificó el preset PSX Classic ni se añadió sonido de navegación porque no se encontró un recurso autorizado adecuado.

## Compilación y pruebas

| Comprobación | Resultado |
|---|---|
| Debug, `run-windows.ps1 -NoRun` | Compila |
| Release, `run-windows.ps1 -NoRun` | Compila |
| CTest Debug | 21/25; `RuntimeUiTests` pasa |
| CTest Release | 21/25; mismos resultados que Debug |
| Generador de Visual Studio | Ejecutado; 100 fuentes |
| `git diff --check` | Sin errores |

Los cuatro tests que fallan en ambas configuraciones son `SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests` y `RetroTests`. Sus aserciones tratan la escena calibrada, sus colisionadores/fingerprint y la selección de subtítulos; sus ejecutables no compilan la nueva capa de menú. Los resultados son ajenos al cambio de presentación según sus dependencias, aunque no se ejecutó un CTest independiente sobre un checkout base limpio para demostrar formalmente que ya fallaban antes.

## Capturas de la aplicación

`captures/main_menu.png` y `captures/pause.png` salen del capturador integrado del juego. La misma ejecución recorrió las fases de redimensionado 1280×720, 2560×1080 y 800×900; `captures/metricas.csv` conserva las dimensiones y los errores GL de cada fase. El capturador no escribe `retro_settings.ini`.

Se abrió además la versión Release en un escritorio de 3840×2160 físicos con Windows a 192 DPI (200 %). La captura `captures/menu-window-4k-200dpi.png` es la imagen de la ventana que devuelve Orca, reducida a 1280 px de ancho; la aplicación no generó una captura PNG nativa de 4K en esa prueba.

## Validación interactiva pendiente

La captura del menú en la ventana de 4K/200 % es legible y muestra la escena. La herramienta de control pudo observar la ventana, pero Windows no permitió a Orca enfocarla para enviar las teclas; por ello Escape desde un slider, el recorrido de teclado, el hover grabado y la transición entre pantallas aún requieren terminarse con la ventana al frente. No se declara esa parte como validada manualmente.
