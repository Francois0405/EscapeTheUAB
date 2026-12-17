# EscapeTheUAB — EntornVGI

Proyecto académico de visualización gráfica 3D basado en el entorno del profesor.
Utiliza **C++20, OpenGL, GLFW, GLEW, GLM, SOIL2, Dear ImGui**, carga de
modelos **OBJ/MTL** y escenas en **JSON**. **CMake** es el sistema de compilación principal; la solución de Visual Studio
se genera a partir de él.

**Por dónde empezar:** [mapa del código](docs/architecture/CODE_MAP.md) ·
[guía del equipo](docs/TEAM_GUIDE.md) · [instrucciones para agentes de IA](AGENTS.md) ·
[estado del aspecto retro](docs/midnight-hoops/TASKS.md).

## Inicio rápido — una sola orden

Después de instalar los requisitos de tu sistema **una vez**, desde la raíz
del repositorio (la carpeta que contiene `CMakePresets.json`):

| Sistema | Compilar y ejecutar | Compilar sin abrir | Release |
| --- | --- | --- | --- |
| **Windows** | Doble clic en `run-windows.cmd` o `./run-windows.cmd` en PowerShell | `./run-windows.cmd -NoRun` | `./run-windows.cmd -Configuration Release` |
| **Linux** | `bash run-linux.sh` | `bash run-linux.sh --no-run` | `bash run-linux.sh --release` |
| **macOS** | `bash run-macos.sh` | `bash run-macos.sh --no-run` | `bash run-macos.sh --release` |

En Windows, el lanzador localiza Visual Studio y vcpkg, inicializa **MSVC x64**,
configura el preset, compila y abre `build/windows-debug/bin/EntornVGI.exe`.
**Si la compilación falla, no ejecuta un EXE antiguo.** No es necesario
configurar `$env:INCLUDE`, `$env:NINJA` o `$env:VCPKG_ROOT` manualmente en cada
terminal, siempre que las herramientas estén instaladas en una ruta detectable.
Se respeta `VCPKG_ROOT` si ya está definido. CMake reutiliza los resultados de
compilación: los cambios posteriores se compilan incrementalmente. En Windows
se usa temporalmente la página de códigos UTF-8, que permite a CMake y Ninja
registrar correctamente las dependencias de cabecera que MSVC emite mediante
`/showIncludes`; al terminar se restaura la página anterior de la consola.

En Linux y macOS se usa el compilador de CMake, Ninja y los presets del sistema.
Los scripts **no instalan paquetes, no actualizan Git, no cambian de rama y no
hacen commits ni merges**. Ejecutan lo que tengas actualmente en tu copia local.

Los scripts Bash se pueden ejecutar con `bash` aunque Git o el sistema de
archivos no conserve el permiso ejecutable. Si el checkout conserva ese
permiso, también se pueden llamar directamente con `./run-linux.sh` o
`./run-macos.sh`.

## Requisitos por plataforma

### Windows 10/11 — Visual Studio con C++

Instala Visual Studio 2026 con los componentes **Desarrollo de escritorio con
C++**, **MSVC x64**, **Windows SDK**, **CMake** y **Ninja**. El proyecto utiliza
`vcpkg.json` para gestionar GLFW, GLEW, GLM, Bullet Physics (`bullet3`), ENet (`enet`, multijugador LAN, ver `docs/MULTIJUGADOR_LAN.md`) y Native File Dialog Extended.

El lanzador localiza Visual Studio mediante la instalación abierta o `vswhere`, y vcpkg mediante
`VCPKG_ROOT`, la instalación de Visual Studio o `~/vcpkg`.

Desde PowerShell:

```powershell
# desde la raíz del repositorio
.\run-windows.cmd
```

Para compilar únicamente:

```powershell
.\run-windows.cmd -NoRun
```

En Visual Studio también puedes abrir la raíz como proyecto CMake y seleccionar
`windows-debug` o `windows-release`. Se conserva `EntornVGI.slnx` y el proyecto
`.vcxproj` original, pero **no debes confundir su salida con la de CMake**:
son compilaciones distintas.

### Linux (Ubuntu / derivados)

Instala las dependencias una sola vez:

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build pkg-config \
    libgl1-mesa-dev libglfw3-dev libglew-dev libglm-dev libbullet-dev libopenxr-dev libenet-dev libgtk-3-dev libstb-dev
```

Después, desde la raíz del repositorio:

```bash
bash run-linux.sh
# o: bash run-linux.sh --release
```

El preset Linux usa GCC/Clang y las bibliotecas de la distribución, incluido
GTK3 para los diálogos de archivos. Necesitas una sesión gráfica activa y un
driver que soporte OpenGL 3.3 o superior. No hace falta vcpkg para este preset.

### macOS (Apple Silicon o Intel)

Instala una sola vez las herramientas de Xcode, Homebrew, CMake, Ninja y vcpkg:

```bash
xcode-select --install
brew install cmake ninja
git clone https://github.com/microsoft/vcpkg.git "$HOME/vcpkg"
"$HOME/vcpkg/bootstrap-vcpkg.sh"
```

Después:

```bash
bash run-macos.sh
# o: bash run-macos.sh --release
```

El lanzador detecta `~/vcpkg` automáticamente. Si lo has instalado en otra
carpeta, define `export VCPKG_ROOT="/ruta/a/vcpkg"` una sola vez en tu perfil de
shell o antes de ejecutar el script. El contexto OpenGL solicitado en macOS es
**4.1 Core (forward-compatible)** y se usan shaders GLSL 330. Algunas rutas
antiguas del código del profesor no admiten OpenGL Core y deben probarse.
OpenGL está deprecado por Apple: el soporte macOS requiere validación real.

## Estructura del proyecto

```text
CMakeLists.txt, CMakePresets.json, vcpkg.json   Compilacion y dependencias
run-windows.cmd/.ps1, run-linux.sh, run-macos.sh  Lanzadores oficiales
src/CMakeLists.txt        Target del juego y bibliotecas internas
src/app/                  main.cpp (composicion), ciclo de vida (Application, MainLoop, Shutdown),
                          estado compartido (AppState), entrada (input/) y enlaces con modulos (adapters/)
src/legacy_vgi/           Entorno academico VGI: estado, menus, ventana principal y teclado heredados
src/rendering/            Render, iluminacion, shaders en CPU, GLB, framebuffer y posprocesado retro
src/scene/                Carga y aplicacion de escenas JSON y OBJ
src/physics/              Mundo y escena Bullet
src/animation/            Animaciones GLB y puertas
src/gameplay/             player/, interaction/, hirity/
src/networking/           transport/, replication/, session/, preferences/
src/editor/  src/ui/  src/audio/  src/vr/  src/diagnostics/  src/platform/
assets/                   Modelos, escenas, shaders, texturas, audio y UI
tests/                    Pruebas CTest
tools/                    Utilidades de assets y generador del proyecto Visual Studio
visualstudio/             Proyecto Visual Studio generado (abierto desde EntornVGI.slnx)
third_party/              Dependencias de terceros
archive/legacy/           Muestras academicas VGI y modelos fuente; nada se compila ni se carga
build/<preset>/bin/       Ejecutables generados (EntornVGI)
```

El estado compartido sigue siendo global y se declara por responsabilidad en `src/app/state/` y en
`src/legacy_vgi/LegacyVgiState.h`. Fuera de `src/app/` y `src/legacy_vgi/` los módulos lo reciben por
contextos que se construyen en `src/app/adapters/`.

Los recursos bajo `assets/` (modelos, escenas, shaders, texturas, audio y UI)
se sincronizan junto al ejecutable en cada build. CMake registra cada archivo como entrada y usa
`copy_if_different`, así que al modificar JSON, OBJ, MTL, PNG o shaders se
actualiza su copia sin volver a enlazar el juego ni reescribir recursos que no
cambiaron. El programa busca automáticamente la raíz de recursos. Al importar
un OBJ con `.mtl`, las texturas deben referenciarse con nombres o
rutas **relativas** (por ejemplo `map_Kd Phone_BaseColor.png`), nunca con una
ruta `C:\...` o `D:\...`: Linux y macOS no conocen esas rutas.

El juego arranca con `assets/scenes/aula_informatica_calibrada.json`. El formato JSON versión 1 define
nombre, arquitectura, objetos y objetos animados; cada elemento incluye ID, ruta de modelo relativa, posición,
rotación y escala. Las rutas se resuelven desde la carpeta del JSON y una escena inválida no sustituye la que
ya está activa.

En modo FPS se muestra `assets/models/Phone.obj` con
`Phone_BaseColor.png`. El movimiento incluye idle sway, walking bob y mouse
sway. El panel **Movil FPS** aparece con F1. El cargador utiliza `map_Kd` para
la textura difusa; `Phone_Roughness.png` se conserva como recurso, pero
`map_Ns` no se interpreta y no hay sombreado PBR ni flash trasero. El cargador
acepta índices OBJ positivos; rechaza índices relativos negativos en vez de
acceder fuera de los arrays.

## Controles

| Tecla | Acción |
| --- | --- |
| WASD, ratón, Shift, Ctrl | Moverse, mirar, correr, agacharse |
| E | Interactuar o coger; con un objeto, mantener para cargar y soltar para lanzar |
| F | Linterna del teléfono |
| Esc | Pausa |
| F1 | Paneles de depuración ([inventario](docs/architecture/UI_PANELS.md)) |
| F2 / F3 | Vista estéreo de prueba / activar OpenXR |
| F4 | Paneles de multijugador y objetos dinámicos (visibles al arrancar) |
| F6 | Editor de escenas (solo compilación Debug) |

Con F1 abierto, WASD no mueve al jugador.

## Aspecto gráfico, subtítulos y ajustes

El aspecto oficial es el preset **PSX Classic**: 360p, 4 bits por canal, dithering Bayer 8×8 cromático,
saturación 0,90, contraste 1,12, viñeta 0,10, niebla 0,040 y texturas nearest. En F1, ventana **Graficos retro**,
se pueden elegir `Retro Cinematic` y `Original` (alternativas de depuración), retocar parámetros y configurar
los subtítulos. El editor, F2 y OpenXR no aplican estos efectos.

Los ajustes se guardan al cerrar en `retro_settings.ini`, junto a los recursos (`build/<preset>/bin/`). Si ya
habías ejecutado una versión anterior, tu fichero se respeta: para pasar al aspecto oficial elige
`PSX Classic (oficial)` en F1 o borra el fichero.

Los subtítulos de Hirity están en `assets/subtitles/hirity.json`. Mientras `verified` sea `false` se muestran
marcados como «sin verificar».

## Multijugador en un equipo

```powershell
build\windows-release\bin\EntornVGI.exe --host --port 7777 --name Host
build\windows-release\bin\EntornVGI.exe --connect 127.0.0.1:7777 --name Cliente
```

## Qué hacer cuando algo no funciona

**Windows: `fatal error C1083: Cannot open include file: float.h`.**
Ocurre si `cl.exe` se ejecuta fuera del entorno MSVC o falta el Windows SDK.
Usa `run-windows.cmd`: inicializa automáticamente
`Launch-VsDevShell.ps1`. El hecho de que `float.h` no aparezca dentro de la
carpeta de MSVC no implica un error; suele estar en la UCRT del Windows SDK.
Si persiste, verifica la instalación de **Desktop development with C++** y SDK.

**Los cambios no aparecen y se siguen viendo modelos antiguos.**
Comprueba que el lanzador terminó con éxito y no ejecutaste un EXE antiguo.
El ejecutable CMake Debug es `build/windows-debug/bin/EntornVGI.exe` en Windows;
el de Linux/macOS está bajo el directorio de su preset. La solución `.slnx`
puede producir ejecutables en otra ubicación. Si has modificado un modelo o
una textura, ejecuta el build mediante el lanzador para sincronizar los
recursos; no hace falta forzar una recompilación del código.

**No carga una textura / un OBJ.** Confirma que el `.obj` referencia un
`mtllib` válido, que `.mtl` tiene `map_Kd` con ruta relativa y que los archivos
están presentes en `assets/models/` (o en sus subcarpetas). El cargador OBJ
actual utiliza `map_Kd` para color; un mapa PBR `map_Ns` de rugosidad **no es
una garantía de soporte de roughness**. Revisa los mensajes de consola.

**Linux/macOS no compilan o no arrancan.** Guarda el registro completo con:

```bash
bash run-linux.sh --no-run 2>&1 | tee build-linux.log
# macOS: bash run-macos.sh --no-run 2>&1 | tee build-macos.log
```

Adjunta el primer `error:` o `fatal error:` de la compilación, no solo los
warnings heredados. Para problemas gráficos, incluye la salida de ejecución,
GPU, driver y versión de OpenGL.

## Pruebas y estado de validación

Ejecuta las pruebas con `ctest --test-dir build/<preset> --output-on-failure` (25 en Windows con ENet).
Cubren escena, editor, GLB, física, red, audio, subtítulos, presets gráficos y lógica de la interfaz.
`ObjLoaderTests` necesita un contexto OpenGL oculto; sin sesión gráfica CTest lo marca como omitido.

Para generar capturas y métricas del juego sin manejarlo (no guarda ajustes y se cierra solo):

```powershell
$env:ENTORNVGI_RETRO_CAPTURE = "$PWD\build\capturas"
.\build\windows-release\bin\EntornVGI.exe
Remove-Item Env:ENTORNVGI_RETRO_CAPTURE
```

Qué está comprobado y qué falta probar a mano:
[docs/midnight-hoops/VALIDATION.md](docs/midnight-hoops/VALIDATION.md). La validación del refactor está en las
secciones 30 y 31 de [docs/REFACTOR_MIGRATION_MAP.md](docs/REFACTOR_MIGRATION_MAP.md).

`SceneLoader` y el cargador propio OBJ/MTL son la ruta de carga; la procedencia de los assets está en
[assets/licenses/README.md](assets/licenses/README.md). El repositorio ignora salidas CMake,
artefactos temporales, ImGui y archivos generados. Las rutas de assets y las
escenas deben conservarse en control de versiones cuando sus licencias lo
permitan.

## Contribuciones del equipo

Antes de incorporar cambios, ejecuta `git status -sb` y confirma en qué rama estás. Respeta el trabajo
de tus compañeros: no uses `git reset --hard` ni `git clean`. La propuesta de ramas y los requisitos
antes de un merge están en [docs/TEAM_GUIDE.md](docs/TEAM_GUIDE.md).
Los scripts de ejecución no hacen ninguna operación Git.
