# Compilar EscapeTheUAB (Windows, macOS y Meta Quest)

Una orden por plataforma. Todas reutilizan los lanzadores existentes y no instalan herramientas ni publican nada.

| Plataforma | Orden | Resultado |
|---|---|---|
| Windows x64 | `python tools/build.py windows [--release] [--test]` | `build/windows-<config>/bin/EntornVGI.exe` |
| macOS arm64 | `python tools/build.py macos [--release] [--test]` | `build/macos-<config>/bin/EntornVGI` |
| Meta Quest 3 (APK arm64) | `python tools/build.py quest [--test]` | `build/dist/EscapeTheUAB-quest-<version>-<commit>.apk` |
| Versión | `python tools/build.py version` | `<versionName> <commit>` |

`--test` ejecuta CTest (Windows/macOS) o los tests del empaquetador de assets (Quest). Los lanzadores originales siguen funcionando (`run-windows.cmd`, `run-macos.sh`, `run-quest.ps1`).

Para desarrollo Quest usa `run-quest.cmd` en Windows o `./run-quest.sh` en macOS/Linux. Ambos aceptan `--build-only`, `--install-only`, `--no-launch`, `--device SERIAL` y `--clean`; también se conservan los nombres anteriores `--no-install`, `--no-run` y `--serial`. Sin dispositivo conectado, la compilación deja el APK preparado. Con varios dispositivos indica el serial explícitamente; si aparece `unauthorized`, acepta la depuración en el visor. La instalación usa `adb install -r`, conserva datos si la firma es compatible y no desinstala ante errores.

Define `JAVA_HOME`, `ANDROID_HOME` (o `ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT` apuntando al directorio que contiene `android-sdk`) y `VCPKG_ROOT` con instalaciones existentes. No se instalan toolchains. Gradle regenera los recursos desde `assets/` en cada build; el lanzador verifica el índice y los hashes del APK frente a los archivos actuales y comprueba la biblioteca ARM64. Las caras de licencia pendiente solo se incluyen mediante `--local-hirity-faces DIR`; ese APK es exclusivamente para pruebas locales y no debe distribuirse.

En Windows el lanzador también busca un JDK 17 existente en la caché de Gradle cuando no se ha definido `JAVA_HOME`. Con `ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT`, reutiliza las cachés `caches/gradle`, `caches/vcpkg-downloads` y `caches/vcpkg-binaries` si existen, y configura el NDK para vcpkg en el proceso. Los valores explícitos del entorno tienen prioridad. Para las compilaciones Windows, las variables `VCPKG_DOWNLOADS` y `VCPKG_DEFAULT_BINARY_CACHE` pueden apuntar a esas mismas cachés existentes cuando el acceso a la caché predeterminada esté restringido.

## Requisitos

- Windows: Visual Studio 2022+/MSVC, CMake, Ninja y `VCPKG_ROOT` (ver `README.md`).
- macOS: `cmake`, `ninja` y vcpkg (`VCPKG_ROOT`).
- Quest: JDK 17, Android SDK/NDK/CMake fijados en [quest/ANDROID_TOOLCHAIN.md](quest/ANDROID_TOOLCHAIN.md) y `VCPKG_ROOT`. En Windows se usa `tools/quest-android-environment.ps1` (toolchain persistente fuera del worktree: no se descarga dos veces). El código nativo de Android se compila siempre en Release (`-O3`); la firma del APK local es de depuración y conserva `org.escapetheuab.game.local`.

## Versión y procedencia

La versión del juego vive en un solo sitio: `gameVersionName` en `android/app/build.gradle`. Se propaga al APK (`versionName`), al pie del menú VR (`ENTORNVGI_VERSION` + commit) y a `tools/release_manifest.py`.

## Integración continua

`.github/workflows/build.yml` compila las tres plataformas, ejecuta las pruebas y guarda **artefactos del workflow** (nombre con versión y commit). Se lanza con cambios en `master`, en ramas `experimental/**` (canal de prueba de APK), en pull requests y a mano. **No publica nada por sí solo**: el trabajo `publish` solo se ejecuta con `workflow_dispatch` + `publish: true` y tras la aprobación del entorno protegido `release`. El workflow no está activado mientras no se suba a GitHub.

## Comprobación de actualizaciones

- Manifiesto (`manifest.json`, esquema 1) con canales `stable` y `experimental`, hash SHA-256 y tamaño de cada paquete: `python tools/release_manifest.py --channel experimental --version <v> --commit <sha> --artifact quest-arm64=<apk> --out manifest.json`.
- Lógica compartida y probada (`src/app/update/UpdateCheck.h`, `UpdateCheckTests`): lectura del manifiesto, comparación de versiones (una prerrelease es anterior a su versión final), compatibilidad mínima, elección del paquete por plataforma y verificación de integridad. Un fallo o la ausencia de red nunca impiden jugar.
- **Pendiente:** el transporte HTTPS (descarga del manifiesto) y el aviso en pantalla. En Quest no puede haber actualización silenciosa: el usuario confirma la instalación y Android exige la misma firma y el mismo `applicationId` para conservar los datos.
