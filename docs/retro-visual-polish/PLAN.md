# Retro Visual Polish

## Objetivo

Aplicar la fase de pulido visual con el preset PSX Classic intacto. Tras la aprobación manual de la posición del
objeto, el viewmodel y el HUD retro quedan activados por defecto. El círculo comunica estamina y la potencia de
lanzamiento usa una escala angular independiente. El HUD clásico y el interruptor del viewmodel siguen disponibles
en F1; las elecciones se persisten.

## Base y coordinación

- Repositorio: `Francois0405/EscapeTheUAB`.
- Rama: `feat/retro-visual-polish`.
- SHA de `origin/master` actualizado en esta sesión: `8653b998b59e7c44105b9f0e3fa7e1953c59d54f`.
- SHA de investigación comunicado en el encargo: `5a2ee8c8e9d426ab4dcb78ba833ff50224437150` (no coincide con el remoto actual).
- Los worktrees retro y Quest estaban en `7ff09af`; el checkout retro avanzó por fast-forward. El worktree Quest no se editó.
- Implementador HUD y subtítulos: agente Codex asignado a `RuntimeUi*`, `UiFrame.cpp` y `RuntimeUiTests.cpp`.
- Implementador viewmodel: agente Codex asignado a renderer/adaptadores y pruebas específicas.
- Coordinación y revisión: agente principal, único operador Git y propietario de ajustes, captura y documentación.
- Restricción del entorno: no existe selector GPT-5.5; Orca CLI no arrancó por `CreateFile: Access is denied`. Se usaron agentes Codex disponibles con propiedad exclusiva de archivos en el mismo checkout.

## Fases

1. Baseline de Git, código, compilación, pruebas y capturas.
2. Implementación HUD y viewmodel en archivos separados.
3. Persistencia, integración de capturas y documentación.
4. Compilación Debug/Release, CTest, evidencia visual y revisión independiente.

## Alcance y restricciones

No cambiar Bullet, ENet, autoridad del host, física de lanzamiento, protocolo, preset oficial, shaders gráficos ni
assets de subtítulos. No modificar el workspace Quest, hacer push o merge a `master`, ni sobrescribir ajustes de
usuario. Las capturas de valores inyectados son evidencia de presentación, no validación de interacción real.
