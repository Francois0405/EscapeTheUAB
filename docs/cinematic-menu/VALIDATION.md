# EscapeTheUAB — menú cinematográfico, iteración 2

## Cambios

- La capa reutilizable de menú vive en `src/ui/CinematicMenu.cpp`: menú principal, pausa, opciones, créditos, navegación por teclado, animaciones y fundido.
- `src/app/adapters/RenderAdapters.cpp` activa una cámara fija solo en `GAME_STATE_MAIN_MENU`. `RuntimeRenderer` dibuja la escena real desde el pasillo, no toma ni escribe el estado del jugador. La pausa conserva la cámara de la partida.
- En el menú principal se ocultan el teléfono y el objeto sostenido. JUGAR llama al reinicio de ratón existente y devuelve el render a la cámara de gameplay.
- El panel Multijugador reutiliza `DrawMultiplayerPanel` y sus callbacks; no se añadió una segunda instancia de ENet ni se modificó el protocolo.
- Las opciones conservan los ajustes y la persistencia existentes. No hay remapeo de teclas, opciones ficticias ni cambios al preset PSX Classic aprobado.
- Las filas usan texto pixelado, acento cálido, desplazamiento de 5 unidades lógicas y pulsación breve. La transición se integra con `DeltaTime`. Los estilos de panel y tipografía siguen el factor de escala de la ventana.

## Evidencia visual

El capturador integrado generó imágenes del juego a 1280×720, 1920×1080, 2560×1440 y 3840×2160. `metricas.csv` registra las dimensiones reales del framebuffer y `gl_error=0` en las cuatro fases del menú. Las cuatro capturas usan el escenario de la escena y el PSX Classic.

| Estado | Captura |
|---|---|
| Menú principal, 720p | [main_menu_720p.png](captures/iteration-2/main_menu_720p.png) |
| Menú principal, 1080p | [main_menu_1080p.png](captures/iteration-2/main_menu_1080p.png) |
| Menú principal, 1440p | [main_menu_1440p.png](captures/iteration-2/main_menu_1440p.png) |
| Menú principal, 4K | [main_menu_4k.png](captures/iteration-2/main_menu_4k.png) |
| Ventana real, escritorio 4K/200 % | [menu-window-4k-200dpi.png](captures/iteration-2/menu-window-4k-200dpi.png) |
| Foco por teclado en Multijugador | [keyboard-focus-multiplayer.png](captures/iteration-2/keyboard-focus-multiplayer.png) |
| Panel Multijugador | [multiplayer-window.png](captures/iteration-2/multiplayer-window.png) |
| Categorías de Opciones | [options-window.png](captures/iteration-2/options-window.png) |
| Ajuste de Audio | [options-audio-window.png](captures/iteration-2/options-audio-window.png) |
| Créditos | [credits-window.png](captures/iteration-2/credits-window.png) |
| Gameplay tras JUGAR | [gameplay-after-menu.png](captures/iteration-2/gameplay-after-menu.png) |
| Pausa con la partida oscurecida | [pause-window.png](captures/iteration-2/pause-window.png) |

La captura del menú de ventana y las pantallas de submenú vienen de la aplicación Release observada con Orca. El capturador integrado produce PNG nativos para las resoluciones indicadas; la captura de ventana 4K se redujo a 1280 px por el límite del capturador de Orca.

## Validación interactiva

- Flechas y Enter: el foco llega a Multijugador y Enter abre el panel real. Escape vuelve al menú.
- Escape desde gameplay abre pausa sobre el mismo pasillo. La opción de menú principal devuelve a la composición cinematográfica; JUGAR vuelve a la vista de gameplay, donde se ve el teléfono sostenido.
- Opciones, Audio y Créditos se abren y se cierran con navegación de teclado. No se inició una sesión de red.
- El ejecutable se abrió en un escritorio Windows de 4K con escala del sistema al 200 %. Las capturas muestran legibilidad y márgenes; la función de escala también tiene cobertura en `EscalaUITests` para 100 %, 150 % y 200 %.
- El intento de automatizar los hovers con el cursor del escritorio produjo algunos fotogramas de transición, así que no se conservan como evidencia. No se declara completada la revisión manual de hover rápido ni se incluye una grabación de vídeo. La interpolación y el reinicio de estados están implementados; hace falta una pasada con movimiento directo de ratón para cerrar esa comprobación visual.

## Compilación y pruebas

| Comprobación | Resultado |
|---|---|
| Debug, `run-windows.ps1 -NoRun` | Compila |
| Release, `run-windows.ps1 -NoRun` | Compila |
| CTest Debug | 21/25 pasan |
| CTest Release | 21/25 pasan |
| `OpenXRTests` | Pasa en Debug y Release |
| `NetworkTests`, `ENetLoopbackTests` | Pasan en Debug y Release |
| `RuntimeUiTests`, `EscalaUITests` | Pasan en Debug y Release |
| Capturas de resolución | 1280×720, 1920×1080, 2560×1440 y 3840×2160; sin error GL |
| `git diff --check` | Sin errores |

Los mismos cuatro tests fallan en Debug y Release: `SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests` y `RetroTests`. Las aserciones reportadas son de fingerprint/escena y colisionadores calibrados, además de reglas de subtítulos. No se ejecutó un CTest sobre un checkout base limpio; por eso se registran como fallos persistentes de esta rama, no se afirma formalmente que sean preexistentes.

## Límites de la validación

No se cambió Bullet, los estados de spawn, el transporte/protocolo ENet ni las rutas OpenXR. El arranque de la aplicación reporta el mismo spawn del laboratorio y la suite OpenXR pasa; no se hizo una sesión física OpenXR ni una partida de dos equipos. Las escalas 100 % y 150 % se comprobaron en el test de cálculo, no cambiando el DPI del escritorio. El hover de ratón, el barrido rápido y la grabación corta quedan pendientes de una captura manual directa.
