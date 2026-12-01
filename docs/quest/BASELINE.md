# Q-002: baseline local y handoff Mac M1 Pro

## Alcance y checkout

- Evidencia tomada en este equipo Windows, en el worktree `quest-q002-baseline`.
- Rama: `itsCarlosDev/quest-q002-baseline`.
- SHA base: `7ff09af9ea280a1f1464db50bc23fe97b34041ca`.
- Al comenzar, `git status -sb` mostró solo la rama, sin cambios locales.
- No se instaló ninguna herramienta ni se inició el juego. Solo se editó este documento.

## Windows local

Herramientas visibles en `PATH`: `python` (Python 3.12) y `pwsh` (PowerShell 7). `cmake`, `ctest`, `cl`, `msbuild` y `vswhere` no se resolvieron mediante `Get-Command`. El lanzador encontró Visual Studio 2026 Developer PowerShell y vcpkg, pero eso no implica que CMake/CTest estuvieran disponibles directamente.

### Build Debug sin ejecutar

Comando prescrito para sesión no interactiva:

```powershell
pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug -NoRun
```

**Resultado: FALLÓ durante la configuración, antes de compilar.** El lanzador informó que `vswhere.exe` no se reconocía, pero encontró el entorno Developer PowerShell y continuó. vcpkg requería CMake 4.4.0 y trató de extraerlo; la creación de `<user-profile>\AppData\Local\vcpkg\downloads\tools\cmake-4.4.0-windows.partial.<id>` devolvió `Access is denied`. Luego CMake informó `vcpkg install failed`, `CMAKE_C_COMPILER not set` y `CMAKE_CXX_COMPILER not set`; el script terminó con `Fallo de configuracion CMake (1)`. No hubo compilación ni ejecución del juego. No se intentó Release.

### CTest

Se comprobó `Test-Path build/windows-debug` y `Test-Path build/windows-debug/CTestTestfile.cmake`: ambos dieron `False` antes del build. Por ello no se ejecutó el comando prescrito:

```powershell
ctest --test-dir build/windows-debug --output-on-failure
```

**Estado: NO DISPONIBLE**, porque no existe un build configurado ni `ctest` resoluble en `PATH`; no es un resultado de pruebas fallidas.

### Generación de Visual Studio

La opción `--check` está soportada por el script. Comando ejecutado:

```powershell
python tools/generate_vs_project.py --check
```

**Resultado: FALLÓ (código 1) por prerrequisito ausente.** Informó que `build/windows-debug/build.ninja` no existe y pidió ejecutar primero una configuración CMake/Ninja válida. El generador necesita esa configuración para comparar fuentes; no pudo verificar si el proyecto generado está actualizado. No se regeneró ningún archivo.

## Handoff: Mac M1 Pro físico pendiente

## Revalidación del coordinador — 2026-11-29

- `cmake`, `ninja` y `ctest` no aparecen en `PATH`, pero están instalados con Visual Studio: CMake/CTest
  `4.3.1-msvc1`, Ninja `1.13.2`; VS `18.10.12224.181` / MSVC `19.51.36260.0`. El `run-windows.ps1`
  oficial detectó VS y configuró CMake sin modificar el script.
- JDK visible: Temurin `25.0.5`; Gradle del proyecto es Wrapper `8.7`. AGP `8.6.1` requiere JDK 17;
  no se encontró JDK 17, Gradle CLI instalado, Android SDK, NDK ni ADB. `ANDROID_HOME`, `ANDROID_SDK_ROOT`
  y `VCPKG_ROOT` no estaban establecidos en esta sesión. No se ejecutó Gradle ni se creó APK.
- vcpkg disponible en la instalación de VS: `2026-07-27`; el manifiesto Windows resolvió OpenXR Loader
  `1.1.63` y ENet para `x64-windows`. El triplet `arm64-android` no está instalado; tampoco se resolvió el
  OpenXR Android Prefab AAR porque falta ejecutar Gradle/SDK/NDK.
- Primer build sin terminal Orca: `vcpkg install` falló con `CreateFileW stdin failed with 5 (Access is denied)`.
  En el terminal normal, `VCPKG_FORCE_SYSTEM_BINARIES=1` evitó descargas de CMake/Ninja pero faltó 7-Zip.
  Se repitió el build oficial con `VCPKG_DOWNLOADS` limitado a `build/vcpkg-downloads` y sin esa variable:
  vcpkg descargó CMake `4.4.0`, 7-Zip `26.02` y completó dependencias; no modificó configuración global.
- `run-windows.ps1 -Configuration Debug -NoRun`: **compilación PASS**, configuración y 507 pasos de build
  completados; no se ejecutó el juego. CTest Debug: **21/25 PASS**, fallaron `SceneLoaderTests`,
  `PhysicsTests`, `NetJuegoTests` y `RetroTests`. Los detalles muestran expectativas de escena/puertas y
  luminarias que no coinciden con el checkout anterior a `origin/master`; el test de red también reportó
  transporte ENet no incluido aunque la configuración CMake detectó ENet. No se alteraron esos tests.
- `python tools/generate_vs_project.py --check`: FAIL; `EntornVGI.vcxproj` y `.filters` están desactualizados.
  Repetir tras integrar `origin/master` y regenerar los proyectos según las instrucciones del repositorio.
- Ejecución real del wrapper desde `run-quest.ps1 -NoInstall`: se descargó Gradle 8.7 a la caché local de
  `build/gradle-home`. Primer intento detectó que Q-011 omitía `-p android`; corregido. El siguiente llegó a
  Gradle pero falló al evaluar Groovy bajo Java `25.0.5` con `Unsupported class file major version 69`.
  No hay JDK 17 ni Android SDK/NDK/ADB en este equipo, por lo que no puede continuar a CMake ni empaquetado.

La rama Retro tiene un commit local adicional y cambios de trabajo en `SceneLoaderTests.cpp`, `PhysicsTests.cpp`,
`NetJuegoTests.cpp` y `RetroTests.cpp`. Se inspeccionó solo su estado Git; esos archivos no se leyeron ni editaron,
y no se copiarán a la rama Quest.

## Actualización después de consolidar Quest — 2026-11-29

- El commit Q local es `bc41e93`; se integró `origin/master=8653b998` únicamente en esta rama mediante merge local `3ee2264`.
- Windows Release ya está compilado: `run-windows.ps1 -Configuration Release -NoRun`, CMake/Ninja/MSVC, 522 pasos.
- CTest Release: 21/25; los mismos cuatro tests fallan que en Debug (`SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests`, `RetroTests`).
- Se regeneraron `visualstudio/EntornVGI.vcxproj` y `.filters`; `python tools/generate_vs_project.py --check` pasa.
- `python tools/quest.py --self-test`: 4/4 mocks PASS. No representa instalación ADB.
- Estado a la fecha de esta auditoría original: no había APK; Gradle fallaba con JDK25 y faltaba SDK. La actualización actual del APK/toolchain está en [ANDROID_TOOLCHAIN.md](ANDROID_TOOLCHAIN.md).
- Fetch continúa bloqueado por permiso al escribir `FETCH_HEAD`; no fue necesario reintentar ni mutar `origin/master`. No se tocó Retro.

No se simuló macOS. Ejecutar desde la raíz del repositorio en un Mac M1 Pro real; guardar la salida y anotar el modelo/versión de macOS. Ninguno de estos pasos se ha ejecutado todavía.

### Identidad y prerrequisitos

```bash
uname -m
sw_vers
cmake --version
ninja --version
xcode-select -p
printf 'VCPKG_ROOT=%s\n' "${VCPKG_ROOT:-<no definido>}"
```

Confirmar que `uname -m` informa `arm64`. Si falta una dependencia, detenerse y registrar cuál; este handoff no autoriza instalar herramientas.

### Configuración/compilación sin ejecutar y Release

```bash
./run-macos.sh --no-run
./run-macos.sh --release
```

El primer comando configura y compila `macos-debug` sin arrancar el juego. El segundo configura/compila `macos-release` y, según el contrato del lanzador, arranca el ejecutable; ejecutarlo durante la sesión de validación manual. Registrar comandos, salida y códigos de retorno.

### CTest

Después de cada configuración que termine correctamente:

```bash
ctest --test-dir build/macos-debug --output-on-failure
ctest --test-dir build/macos-release --output-on-failure
```

Anotar los conteos PASS/FAIL/SKIP y distinguir pruebas no registradas por dependencias opcionales de fallos reales.

### Binario y dependencias enlazadas

```bash
file build/macos-debug/bin/EntornVGI
otool -L build/macos-debug/bin/EntornVGI
file build/macos-release/bin/EntornVGI
otool -L build/macos-release/bin/EntornVGI
```

Guardar salidas; comprobar que la arquitectura del binario incluye arm64 y revisar las dependencias dinámicas sin inferir compatibilidad solo por el nombre del ejecutable.

### Arranque real y ENet entre dos equipos

En el Mac M1 Pro, iniciar una sesión host y observar que aparece la ventana y que el proceso permanece activo:

```bash
./build/macos-release/bin/EntornVGI --host --port 7777 --name MacHost
```

En un segundo equipo de la misma LAN con un build compatible, reemplazar `192.168.1.50` por la IP LAN del M1 Pro:

```bash
./build/macos-release/bin/EntornVGI --connect 192.168.1.50:7777 --name MacClient
```

Validar manualmente que ambos procesos arrancan, el cliente se conecta y los jugadores/estado replicado se ven en ambos extremos; mover un jugador y confirmar el cambio en el otro. Anotar sistema/arquitectura del segundo equipo, IP utilizada sin credenciales, mensajes visibles y resultado. Revisar las reglas de firewall del sistema si bloquean UDP/7777. Cerrar ambos procesos normalmente y confirmar que terminan. Este recorrido LAN real es distinto de las pruebas automáticas de ENet loopback que puedan estar registradas por CTest.

**Estado Mac actual: PENDIENTE de acceso físico a un Mac M1 Pro y de un segundo equipo LAN para la comprobación ENet.** No se declara compilación, ejecución ni validación multiplataforma.
