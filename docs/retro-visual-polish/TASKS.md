# Tareas de Retro Visual Polish

Estados: `IN_PROGRESS`, `IMPLEMENTED_UNVERIFIED`, `BLOCKED`, `TODO`, `PASS`.

| ID | Estado | Alcance | Evidencia o pendiente |
|---|---|---|---|
| RVP-01 | IMPLEMENTED_UNVERIFIED | Retícula fija, Pixel Arc de estamina, escala independiente de potencia; HUD retro activado por defecto y HUD clásico seleccionable en F1 | Pruebas lógicas, migración y capturas automáticas; QA manual de F1/escalado pendiente |
| RVP-02 | IMPLEMENTED_UNVERIFIED | Aviso y ayuda abajo a la derecha, estado real incluido agarre del host | Captura automática; flujo manual y DPI pendientes |
| RVP-03 | IMPLEMENTED_UNVERIFIED | Sistema actual preservado, estilo y tamaño F1 opcional; nota y fixture sincronizadas con 12/13 verificadas | Captura española legible; escucha humana solo pendiente para saludo gallego |
| RVP-04 | IMPLEMENTED_UNVERIFIED | Pase local tras el mundo, limpieza de depth, autooclusión y restauración de uniforms/estado; posición inferior derecha aprobada y opción activa por defecto | Captura básica; pared cercana/teléfono/F2/OpenXR requieren QA |
| RVP-05 | PASS | PSX Classic no se modificó; Original y Retro Cinematic se conservan | Valores por defecto y serialización probados |
| Docs | PASS | Cuatro documentos de fase, referencias AGENTS/CODEX y nota histórica de subtítulos | Actualizado en esta rama |

## Fuera de alcance

No introducir geometría o recursos de otros juegos, un inventario, nuevas mecánicas, cambios de red o física, ni
nuevos efectos gráficos. No reemplazar el sistema de subtítulos.
