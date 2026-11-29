# Decisiones de Retro Visual Polish

1. El indicador circular representa estamina; el progreso de lanzamiento se presenta en una escala angular separada.
2. El HUD nuevo se guarda en `retro_settings.ini`, pero queda desactivado por defecto hasta aprobación del equipo.
   La clave es aditiva: archivos existentes sin ella conservan el modo clásico.
3. El preset PSX Classic aprobado no cambia. Original, Retro Cinematic y ajustes personalizados se preservan.
4. `playerHoldsObject()` es la fuente del HUD: delega en `game::interaction::PlayerHasGrab`, incluyendo la lógica
   existente de agarre multijugador autoritativo.
5. El viewmodel se mantiene experimental y apagado por defecto. Solo cambia la representación local.
6. No se editan transcripciones ni se marcan subtítulos verificados sin escucha humana.
7. Worktrees compartidos se coordinan por propiedad exclusiva de archivos; solo el coordinador cambia refs Git.
8. La rama parte de `origin/master` verificado durante la sesión (`8653b998`), que difiere del SHA investigado
   (`5a2ee8c`). El worktree Quest se conserva sin cambios.
