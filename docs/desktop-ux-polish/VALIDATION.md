# Validation

The official Debug and Release launchers built the current source. CTest passed 25/25 in both configurations after the ring/viewmodel changes. The fingerprint-sensitive `NetJuegoTests` passed five consecutive Release repetitions; the earlier isolated failure did not recur. The capture runner produced 37 PNG phases and metrics at the active desktop environment; it includes injected states and is not evidence of real mouse, stamina, launch or held-object interaction. Source and build directories are synchronized by the CMake runtime-resource target.

Still required: compare menu, pause/options, F1/F4, HUD stamina/throw, viewmodel and lighting at 720p, 1080p, 1440p, 4K, ultrawide and Windows DPI 100/125/150/200. Retina/macOS remains unverified unless run on hardware.

Human checks still pending: effective camera sensitivity under real input at each DPI/resolution; held objects of varied sizes beside walls; grab/release/throw transitions offline, host and client; phone plus subtitles; visual readability and hover behavior. Automated state injection is not a substitute for these checks.

## Resolución del atlas de fuente (3 de diciembre de 2026)

- Causa de pixelación/blurring: ImGui rasterizaba ProggyClean en el atlas integrado a 13 px, y `FontGlobalScale`, estilos DPI y textos explícitos lo dibujaban más grande. El menú se compone a resolución completa después del blit PSX; el filtro nearest de la escena no reduce la resolución del menú.
- `Application.cpp` ahora crea el atlas predeterminado a 52 px por la escala DPI detectada al inicio (hasta 2x), con sobremuestreo H/V y `ImFont::Scale` compensatorio. Las medidas lógicas, estilo, menú y regiones de navegación permanecen iguales. El backend ImGui ya muestrea el atlas con `GL_LINEAR`.
- Compilación local de `EntornVGI` y pruebas selectivas de menú/UI pasaron; no hubo inspección visual manual en Windows, macOS ni pantalla Retina. Cambios de monitor/DPI después del arranque siguen pendientes de QA.

## Ajuste responsive de menús (3 de diciembre de 2026)

- Confirmado en el código: `RuntimeUi.cpp` multiplicaba `uiScale` por `DisplaySize.y / 720` después de que `ComputeUiScale` ya combinara resolución lógica y DPI. A 4K esto aumentaba de nuevo el tamaño de todo el menú. También usaba el alto lógico (no framebuffer) para ese factor.
- `RuntimeUi` ahora aplica una sola escala a geometría y estilo y la limita usando el viewport lógico y el diseño de mayor tamaño. El framebuffer sigue siendo responsabilidad del backend ImGui para densidad de raster. El factor manual también se limita para evitar recortes.
- El panel gráfico conserva altura suficiente para sus controles, pero se centra con la altura real de su página. Controles y accesibilidad tienen alto propio para que la última acción y VOLVER no se solapen.
- `NetworkPanels` limita ancho/alto al viewport lógico y conserva el scroll vertical para los diagnósticos largos. El panel mantiene su posición a la derecha y el contenido de LAN no cambia.
- `EscalaUITests`, `RuntimeUiTests` y `VrMenuTests` pasan; build macOS `EntornVGI` también. No hay captura de pantalla nueva: la sesión no ofrece una captura/automatización GUI disponible y no se inició un arranque normal que pudiera reescribir `retro_settings.ini`.
- Pendiente inspección visual real en 1280x720, 1920x1080, 2560x1440, 3840x2160, Retina y Windows al 200 %, redimensionamiento y flujos reales de ratón/teclado. Los resultados lógicos de las pruebas no sustituyen esa QA.
