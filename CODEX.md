# Codex

Las instrucciones del proyecto están en [AGENTS.md](AGENTS.md). Aquí solo lo específico de ejecutar Codex en
Windows:

- Lanza PowerShell con `-NoProfile` para evitar ruido y errores de escritura del perfil del usuario.
- Usa `run-windows.ps1`, no `run-windows.cmd`: el `.cmd` se queda esperando una tecla tras un error.
- Si el sandbox impide escribir en la caché de vcpkg o descargar herramientas, informa del error exacto. No
  cambies permisos ni protecciones.
- Los ficheros de `docs/` y `assets/subtitles/` están en UTF-8; léelos con esa codificación antes de reportar
  caracteres corruptos.
- Las auditorías son de solo lectura.
- Para `feat/retro-visual-polish`, confirma `git status`, worktrees y `origin/master` actualizado antes de editar.
  Si el checkout comparte almacenamiento de referencias con otra línea, limita los cambios de rama al nombre
  autorizado y no modifiques los otros worktrees. Los agentes que compartan checkout deben tener archivos
  exclusivos y solo el coordinador opera Git.
- Registra por separado compilación, CTest, capturas automáticas, validación visual manual y aprobación del equipo
  en `docs/retro-visual-polish/VALIDATION.md`; no infieras una de otra.
