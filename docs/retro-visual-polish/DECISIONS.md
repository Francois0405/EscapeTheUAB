# Decisiones de Retro Visual Polish

1. El indicador circular representa estamina; el progreso de lanzamiento se presenta en una escala angular separada.
2. Tras QA manual, HUD retro y viewmodel quedan activos por defecto. El formato v3 migra las opciones v2
   desactivadas a los valores aprobados; después, v3 conserva fielmente elecciones explícitas, incluido HUD clásico.
   Esta migración no toca preferencias gráficas, preset, subtítulos ni otras claves.
3. El preset PSX Classic aprobado no cambia. Original, Retro Cinematic y ajustes personalizados se preservan.
4. `playerHoldsObject()` es la fuente del HUD: delega en `game::interaction::PlayerHasGrab`, incluyendo la lógica
   existente de agarre multijugador autoritativo.
5. La posición inferior derecha del viewmodel fue aprobada por Carlos y queda activa por defecto. La opción F1
   conserva un control para desactivarla. Solo cambia la representación local.
6. No se editan transcripciones ni se marcan subtítulos verificados sin escucha humana.
7. Worktrees compartidos se coordinan por propiedad exclusiva de archivos; solo el coordinador cambia refs Git.
8. La rama parte de `origin/master` verificado durante la sesión (`8653b998`), que difiere del SHA investigado
   (`5a2ee8c`). El worktree Quest se conserva sin cambios.
