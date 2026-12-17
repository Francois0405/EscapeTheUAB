# Compilar EscapeTheUAB (Windows, macOS y Meta Quest)

Una orden por plataforma. Todas reutilizan los lanzadores existentes y no instalan herramientas ni publican nada.

| Plataforma | Orden | Resultado |
|---|---|---|
| Linux x86_64 | `./run-linux.sh --release` | `build/linux-release/bin/EntornVGI` |
| Windows x64 | `run-windows.cmd -Configuration Release -NoRun` | `build/windows-release/bin/EntornVGI.exe` |
| macOS arm64 | `python tools/build.py macos [--release] [--test]` | `build/macos-<config>/bin/EntornVGI` |
| Meta Quest 3 (APK arm64) | `python tools/build.py quest [--test]` | `build/dist/EscapeTheUAB-quest-<version>-<commit>.apk` |
| Versión | `python tools/build.py version` | `<versionName> <commit>` |

`--test` ejecuta CTest (Windows/macOS) o los tests del empaquetador de assets (Quest). Los lanzadores originales siguen funcionando (`run-windows.cmd`, `run-macos.sh`, `run-quest.ps1`).

Para desarrollo Quest usa `run-quest.cmd` en Windows o `./run-quest.sh` en macOS/Linux. Ambos aceptan `--build-only`, `--install-only`, `--no-launch`, `--device SERIAL` y `--clean`; también se conservan los nombres anteriores `--no-install`, `--no-run` y `--serial`. Sin dispositivo conectado, la compilación deja el APK preparado. Con varios dispositivos indica el serial explícitamente; si aparece `unauthorized`, acepta la depuración en el visor. La instalación usa `adb install -r`, conserva datos si la firma es compatible y no desinstala ante errores.

Define `JAVA_HOME`, `ANDROID_HOME` (o `ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT` apuntando al directorio que contiene `android-sdk`) y `VCPKG_ROOT` con instalaciones existentes. No se instalan toolchains. Gradle regenera los recursos desde `assets/` en cada build; el lanzador verifica el índice y los hashes del APK frente a los archivos actuales y comprueba la biblioteca ARM64. Las 13 caras de Hirity se incluyen desde `assets/models/hirity/` en todas las plataformas.

En Windows el lanzador también busca un JDK 17 existente en la caché de Gradle cuando no se ha definido `JAVA_HOME`. Con `ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT`, reutiliza las cachés `caches/gradle`, `caches/vcpkg-downloads` y `caches/vcpkg-binaries` si existen, y configura el NDK para vcpkg en el proceso. Los valores explícitos del entorno tienen prioridad. Para las compilaciones Windows, las variables `VCPKG_DOWNLOADS` y `VCPKG_DEFAULT_BINARY_CACHE` pueden apuntar a esas mismas cachés existentes cuando el acceso a la caché predeterminada esté restringido.

## Requisitos

- Windows: Visual Studio 2022+/MSVC, CMake, Ninja y `VCPKG_ROOT` (ver `README.md`).
- macOS: `cmake`, `ninja` y vcpkg (`VCPKG_ROOT`).
- Quest: JDK 17, Android SDK/NDK/CMake fijados en [quest/ANDROID_TOOLCHAIN.md](quest/ANDROID_TOOLCHAIN.md) y `VCPKG_ROOT`. En Windows se usa `tools/quest-android-environment.ps1` (toolchain persistente fuera del worktree: no se descarga dos veces). El código nativo de Android se compila siempre en Release (`-O3`); la firma del APK local es de depuración y conserva `org.escapetheuab.game.local`.

## Versión y procedencia

La versión del juego vive en un solo sitio: `gameVersionName` en `android/app/build.gradle`. Se propaga al APK (`versionName`), al pie del menú VR (`ENTORNVGI_VERSION` + commit) y a `tools/release_manifest.py`.

## Integración continua

El workflow [build.yml](../.github/workflows/build.yml) se ejecuta en pushes a
`master` y `experimental/**`, pull requests y manualmente. Primero valida los
manifiestos y ejecuta las pruebas Python; un trabajo independiente analiza el
workflow con actionlint. Después compila y prueba Windows x64, macOS ARM64 y Meta Quest ARM64 por separado.
Una plataforma que falla no cancela las otras. Los pushes sucesivos a la misma
rama cancelan una ejecución obsoleta; las ejecuciones manuales son independientes.

| Plataforma | Runner estándar |
|---|---|
| Windows x64 | `windows-2025-vs2026` |
| macOS ARM64 | `macos-15` |
| Quest ARM64 | `ubuntu-24.04` + JDK 17 Temurin |

Las tres plataformas usan el commit exacto de `builtin-baseline` de
`vcpkg.json`, con cachés de binarios independientes. Python 3.12 es común.
`tools/ci_config.py` obtiene los paquetes SDK de Gradle y comprueba su
concordancia con `tools/quest_environment.py`. No se solicita el antiguo
paquete Android `tools`. Quest utiliza el Gradle Wrapper del proyecto,
comprueba el entorno antes de compilar y verifica el índice, los hashes y la
biblioteca nativa ARM64 del APK antes de preparar la copia local. CTest falla si
no encuentra ninguna prueba.

### Mantenimiento y diagnóstico

- Ante un fallo, abre Actions → build → trabajo rojo → primer paso que falla.
  Si es de aprovisionamiento (p. ej. runner retirado), no es un fallo del juego.
  Consulta [runner-images](https://github.com/actions/runner-images), cambia
  la etiqueta a una imagen compatible y revisa también su clave de caché.
- Las Actions se fijan a commits completos; `.github/dependabot.yml` propone
  semanalmente actualizaciones agrupadas para revisarlas antes de fusionar.
  No se presupone que una actualización mayor sea compatible.
- Para cambiar el SDK/NDK/CMake, actualiza Gradle, `tools/quest_environment.py`
  y [quest/ANDROID_TOOLCHAIN.md](quest/ANDROID_TOOLCHAIN.md) en el mismo cambio,
  y ejecuta `python tools/ci_config.py` y las pruebas Python. Para vcpkg,
  actualiza el baseline del manifiesto y valida las tres plataformas.
- Una ejecución verde demuestra compilación y pruebas automáticas; no prueba
  que la escena, entrada, audio o rendimiento funcionen en un visor físico.

### Artefactos y publicación

La compilación y las pruebas funcionan incluso si no se permite distribuir
el juego. Conforme a `AGENTS.md` y [el inventario de licencias](../assets/licenses/README.md),
no se suben paquetes ni manifiestos hasta que el equipo resuelva y documente
los derechos pendientes. Después de esa revisión, el administrador puede
habilitar la variable de repositorio `ESCAPETHEUAB_ASSETS_CLEARED=true`.
Los pull requests nunca suben paquetes del juego. La publicación a Pages,
además, solo se permite desde `master` con `workflow_dispatch` y
`publish: true`, y requiere configurar el entorno protegido `release`
con revisores y permisos de Pages. No se publica automáticamente.

El empaquetado usa un build Release y deja el resultado, con su `.sha256`, en `build/dist/`:

| Plataforma | Orden | Archivo |
|---|---|---|
| Windows x64 | `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\package-windows-release.ps1` | `.zip` |
| Linux | `bash package-linux-release.sh` | `.tar.gz` |
| macOS | `bash package-macos-release.sh` | `.zip` |

Sin opciones reutilizan el build existente; `-Build` (Windows) o `--build` (Linux y macOS) compilan antes.
El nombre incluye versión, commit (`-dirty` si hay cambios sin confirmar) y fecha. El paquete lleva el
ejecutable, los assets sin ficheros de trabajo, un lanzador y `LEEME.txt`; en Release no existe el editor (F6).
Windows añade el runtime de Visual C++; macOS no está firmado ni notarizado; Linux usa las bibliotecas
compartidas y el controlador OpenGL del sistema. Son paquetes locales con un aviso de bloqueo de
distribución mientras queden licencias pendientes.

## Comprobación de actualizaciones

- Manifiesto (`manifest.json`, esquema 1) con canales `stable` y `experimental`, hash SHA-256 y tamaño de cada paquete: `python tools/release_manifest.py --channel experimental --version <v> --commit <sha> --artifact quest-arm64=<apk> --out manifest.json`.
- Lógica compartida y probada (`src/app/update/UpdateCheck.h`, `UpdateCheckTests`): lectura del manifiesto, comparación de versiones (una prerrelease es anterior a su versión final), compatibilidad mínima, elección del paquete por plataforma y verificación de integridad. Un fallo o la ausencia de red nunca impiden jugar.
- **Pendiente:** el transporte HTTPS (descarga del manifiesto) y el aviso en pantalla. En Quest no puede haber actualización silenciosa: el usuario confirma la instalación y Android exige la misma firma y el mismo `applicationId` para conservar los datos.
