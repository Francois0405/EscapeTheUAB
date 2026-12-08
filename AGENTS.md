# EscapeTheUAB — instrucciones comunes para agentes

Juego académico 3D (asignatura VGI, UAB): C++20, CMake, OpenGL, GLFW, Dear ImGui, Bullet, ENet y OpenXR
opcional. Entrega: 18-12-2026.

## Antes de tocar nada

1. `git status -sb` y rama. No descartes cambios ajenos.
2. Lee [docs/architecture/CODE_MAP.md](docs/architecture/CODE_MAP.md): módulos, bucle, estado y pipeline.
3. Estado del trabajo visual: [docs/midnight-hoops/TASKS.md](docs/midnight-hoops/TASKS.md) y
   [VALIDATION.md](docs/midnight-hoops/VALIDATION.md). Paneles: [docs/architecture/UI_PANELS.md](docs/architecture/UI_PANELS.md).
4. Para esta fase, consulta [docs/retro-visual-polish/PLAN.md](docs/retro-visual-polish/PLAN.md),
   [TASKS.md](docs/retro-visual-polish/TASKS.md), [DECISIONS.md](docs/retro-visual-polish/DECISIONS.md) y
   [VALIDATION.md](docs/retro-visual-polish/VALIDATION.md).
5. Para experiencia de escritorio, consulta [docs/desktop-ux-polish/PLAN.md](docs/desktop-ux-polish/PLAN.md),
   [TASKS.md](docs/desktop-ux-polish/TASKS.md), [DECISIONS.md](docs/desktop-ux-polish/DECISIONS.md) y
   [VALIDATION.md](docs/desktop-ux-polish/VALIDATION.md); no declares las pruebas manuales pendientes como realizadas.

## Compilar y probar

- `.\run-windows.cmd -Configuration Debug -NoRun` (o `Release`). El `.cmd` espera una tecla si falla; en sesiones
  no interactivas usa `pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug -NoRun`.
- `ctest --test-dir build/windows-debug --output-on-failure` (el `ctest.exe` del CMake de Visual Studio).
- Tras añadir o quitar fuentes: `src/CMakeLists.txt` y `python tools/generate_vs_project.py`.
- Evidencia visual: `ENTORNVGI_RETRO_CAPTURE=<carpeta>` recorre fases, guarda capturas y métricas y cierra.
- Un arranque normal reescribe `retro_settings.ini` al salir. No borres ni sobrescribas el de otra persona.

## Reglas de arquitectura

- `src/ui`, `src/rendering`, `src/gameplay` y demás módulos no incluyen cabeceras de estado de `src/app`; el
  estado se presta por contextos construidos en `src/app/adapters/` o `src/app/ui/UiFrame.cpp`.
- Los cambios visuales son locales al cliente: no tocan Bullet, el protocolo ENet ni la autoridad del host.
- Editor, estéreo F2 y OpenXR no usan los efectos retro; no añadirlos sin validarlos.
- Contratos que no cambian sin acuerdo: claves JSON, `id` de objetos, nombres de recursos, mensajes de red,
  nombres de uniforms y las 17 luces.
- Aspecto oficial: preset `PSX Classic` en `src/rendering/RetroSettings.h`. `Original` y `Retro Cinematic` son
  alternativas de depuración. Cambiar valores oficiales requiere aprobación del equipo.
- No se incorporan recursos de otros videojuegos.

## Disciplina

- No hacer commits, push, merges ni borrar ramas o recursos sin autorización expresa.
- Distingue implementado, compilado, probado automáticamente y validado a mano. No declares validado lo que no
  se ha ejecutado.
- Los subtítulos solo pasan a `verified: true` después de que una persona escuche el audio.
- Sin rutas personales absolutas en el código ni en la documentación.

## Port Quest y macOS (demo LAN)

- El plan, las puertas y la evidencia del port están en [docs/quest/PLAN.md](docs/quest/PLAN.md),
  [VALIDATION.md](docs/quest/VALIDATION.md), [HOSTS.md](docs/quest/HOSTS.md) y [POC.md](docs/quest/POC.md).
- Android es un cliente nativo ARM64 con EGL/GLES3, OpenXR y ENet; escritorio conserva GLFW/OpenGL y la autoridad
  del host. No cambies el protocolo v2, IDs/JSON, shaders/uniforms ni las 17 luces sin una decisión registrada.
- No instales herramientas ni accedas al visor por ADB hasta que el propietario habilite Developer Mode y ADB.
  Distingue compilación de APK, instalación, arranque autónomo, XR visible y partida LAN física.
- La distribución de assets sigue bloqueada por las entradas unresolved de [assets/licenses/README.md](assets/licenses/README.md);
  usa fixtures/placeholder con derechos conocidos para spikes y no publiques paquetes sin revisión.
- Mantén builds separados por worktree y no compartas directorios `build/` o `vcpkg_installed` entre workers.

### Android Quest NativeActivity

- El cliente Quest se compila como ARM64 `arm64-v8a` con Android NDK, NativeActivity, EGL/GLES3, OpenXR loader Khronos Prefab y ENet. La entrada compartida no incluye GLFW ni emula la ventana desktop.
- Ejecuta Gradle desde `android/` o pasando `-p android`; usa `:app:assembleLocalDebug` para el flavor local. Comprueba JDK/Gradle/SDK/NDK antes de compilar y registra bloqueos concretos; no instales toolchains automáticamente.
- Los scripts `run-quest.ps1`, `run-quest.sh` y `tools/quest.py` deben preservar selección explícita de dispositivo, `--no-install`, `--no-run` e `--install-only`; nunca desinstales, uses root ni lances un APK viejo tras fallo de build.
- ADB requiere Developer Mode y autorización del dueño del visor. La instalación/arranque Android, XR visible y ENet LAN son verificaciones distintas; no informes resultados mock como hardware real.
- Conserva manifest/application ID de desarrollo local, assets y datos existentes; no publiques APK ni recursos con licencia unresolved.
