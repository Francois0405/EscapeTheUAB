# Tareas Quest (estado a 2026-12-01)

Estados: IMPLEMENTED_UNVERIFIED · BUILD_PASS · TEST_PASS · HARDWARE_PASS · PARTIAL · TODO. Evidencia en [VALIDATION.md](VALIDATION.md).

| ID | Tarea | Estado |
|---|---|---|
| VR-LOCO-01..06, VR-COMFORT-01..05 | Giro, confort, velocidad, recentrado, teletransporte | HARDWARE_PASS (Carlos, `c56e02f`) salvo perfiles Confort/Libre y recentrado en otras posturas |
| VR-UX-02 / VR-DOORS-02 | Puntero del mando y puertas | HARDWARE_PASS en el recorrido probado |
| VR-HIRITI-01/02 | Hirity compartido (`HiritiRuntime`) | HARDWARE_PASS (sigue y se agarra); audio ambiental y lanzamiento sin validar |
| VR-MENU-01..05 | Menú de pausa inmersivo (panel, puntero, 6 páginas, pausa, guardas de entrada) | BUILD_PASS + TEST_PASS (`VrMenuTests`); aspecto y navegación en visor: pendiente |
| VR-NET-01 | Crear/conectar/desconectar desde el menú (teclado IP) | IMPLEMENTED_UNVERIFIED; plan de prueba real en LAN_TEST_PLAN.md, sin ejecutar |
| PARITY-02 | `phong_shdrML` como shader de Quest | IMPLEMENTED + medido (72 Hz con el perfil Quest); selector experimental en Gráficos; luces y oclusores compartidos con escritorio; faltan linterna/teléfono, post-proceso PSX y comparación visual validada por una persona |
| PARITY-03 | Comparación visual PC–Quest | TODO |
| PARITY-04 | Rendimiento del nuevo pipeline | MEDIDO en un punto de vista (GPU 9,8 ms, 13,88 ms/frame); falta recorrido completo y percentiles P95/P99 con juego real |
| PARITY-05 | Auditoría de gameplay compartido | PARTIAL: puzle, puertas, Hirity, interacción, teletransporte y menú comparten código; faltan misiones/llaves/introducción (pendientes de master / `feat/hirity-character`) |
| PARITY-06 | Subtítulos compartidos | IMPLEMENTED_UNVERIFIED (catálogo y `SubtitleManager` de escritorio; opciones en Accesibilidad); validación en visor pendiente |
| BUILD-01 | Una orden por plataforma (`tools/build.py`, `docs/BUILD.md`) | IMPLEMENTED_UNVERIFIED (Windows y Quest compilados con las órdenes equivalentes; macOS sin equipo) |
| BUILD-02 | GitHub Actions (Windows, macOS, Quest, manifiesto; publicación protegida) | IMPLEMENTED_UNVERIFIED: YAML válido, nunca ejecutado en GitHub |
| BUILD-03 | Comprobación de actualizaciones | PARTIAL: lógica + manifiesto con tests y aviso en el menú desde manifiesto en caché; falta el transporte HTTPS |
| AUDIT-01 | Auditoría independiente (Codex) | HECHA para el menú/teletransporte (6 de 7 hallazgos corregidos); pendiente para shader, subtítulos y red |
| UI-V71 | Interfaz inmersiva y reloj 3D (rama `feat/vr-immersive-interface`) | BUILD_PASS + TEST_PASS; HARDWARE pendiente (lista en WRIST_DEVICES.md) |
