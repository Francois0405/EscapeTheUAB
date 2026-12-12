# Entorno Android local para Quest

## Arranque multiplataforma sin exports manuales

Con Python 3 y las herramientas ya instaladas, el launcher común localiza el SDK,
JDK y vcpkg en cada equipo, solo para el proceso de build. No modifica
`~/.zshrc`, el registro de Windows, `PATH` global ni `android/local.properties`.

- macOS: `bash run-quest.sh --doctor` y luego `bash run-quest.sh`.
- Windows PowerShell: `pwsh -NoProfile -File .\run-quest.ps1 -Doctor` y luego
  `pwsh -NoProfile -File .\run-quest.ps1`.
- Solo compilar: `--no-install` en macOS, `-NoInstall` en Windows.
- Solo instalar el APK existente: `--install-only` / `-InstallOnly`.

Orden del SDK: `ANDROID_HOME` / `ANDROID_SDK_ROOT`, raíz personalizada
`ESCAPETHEUAB_QUEST_TOOLCHAIN_ROOT/android-sdk`, `sdk.dir` de
`android/local.properties`, ubicaciones habituales del usuario
(`~/Library/Android/sdk` en macOS, `%LOCALAPPDATA%/Android/Sdk` en Windows),
raíz persistente predeterminada QuestNative y `build/android-toolchain/android-sdk`.
Si un SDK automático está incompleto se busca otro completo; una configuración
explícita incompatible o ausente se diagnostica sin sobreescribirla. Se conserva
el NDK 27.3.13750724 fijado por el proyecto. El JDK se busca en JAVA_HOME, el
sistema macOS, instalaciones existentes y cachés Gradle, y PATH; vcpkg se busca
en VCPKG_ROOT, el checkout, el HOME, PATH y Visual Studio mediante vswhere.
No se instalan herramientas ni se aceptan licencias automáticamente. En una
máquina nueva, primero debe instalarse el toolchain fijado. Para ubicaciones
no convencionales se puede definir la raíz explícita o sdk.dir local (no versionar
rutas personales). Las instalaciones en Quest conservan la selección de ADB,
verificación del APK y build previo a instalar.

## Último APK candidato conservado (2026-12-01)

- Código fuente: commit `ed0ead3adb8eaaec72c842ad05f0c3d40392cd2d`. Artefacto `build/quest-artifacts/app-local-debug-ed0ead3-srgb-color-textures.apk`, version `0.1.0-dev`/code 1, ABI `arm64-v8a`, 45,631,562 bytes, SHA-256 `95f90158b9e07d36a82234ac6491140151f52de896afe3dc8d5cd4049bb054b3`.
- Gradle `:app:assembleLocalDebug` compiló C++ ARM64; el empaquetador incluyó 146 archivos (36,476,389 bytes), bundle SHA-256 `159c1f82b94ea7a4c81be6614131ffda5b5bb1c75916d2e7191be0274b20e971`. PNG/OBJ diffuse y GLB base color ahora se suben como `GL_SRGB8_ALPHA8`.
- Sidecar `app-local-debug-ed0ead3-srgb-color-textures.apk.json`: `sourceWorkingTreeDirty=false` al empaquetar y hashes de entrada, transforms, manos y `QuestSceneRenderer.cpp`. Firma v2 verificada; manifest/package confirman NativeActivity, `org.escapetheuab.game.local`, hand tracking opcional y ABI arm64-v8a.
- Platform Tools 37.0.3 existe en `U:\Android\EscapeTheUAB\QuestNative\android-sdk\platform-tools`; la última comprobación ADB mostró cero dispositivos. Este artefacto no se instaló ni ejecutó físicamente.
- Los dos tests del empaquetador Quest pasan y el proyecto VS tiene 103 fuentes sincronizadas. Windows Debug/Release y CTest 26/26 pasaron para el código desktop sin cambios; no se repitieron después de esta modificación Android-only. Ver [VALIDATION.md](VALIDATION.md).

## Registro de compilación en commit `c7e1dcbbe2f13e256d9e5b64527769108632a566`

Este registro conserva la evidencia de esa compilación. Los candidatos posteriores de `3e76c5074c41d967e851d66a1614108fcdf143f4` y `ed0ead3adb8eaaec72c842ad05f0c3d40392cd2d` están descritos arriba y tienen artefactos/hashes distintos.

- Toolchain persistente instalado fuera de cualquier worktree, en una raíz local elegida al invocar `-ToolchainRoot`. SDK, NDK, CMake, Platform Tools y Command-line Tools viven bajo `android-sdk/`; cachés compartidas en `caches/gradle`, `caches/vcpkg-downloads` y `caches/vcpkg-binaries`. `android/app/build` y `android/app/.cxx` siguen siendo específicos del worktree.
- JDK 17.0.20+8 reutilizado desde la caché existente de Gradle. Sin cambios globales a PATH, JAVA_HOME ni configuración del sistema.
- Command-line Tools oficial, ZIP SHA-256 `90ae805d20434428bffcb699c290860f19bb5f66a67e6b330067e3de801fb04a`; SDK Platform Tools 37.0.3, platform 34, Build Tools 34.0.0, NDK 27.3.13750724 y CMake 3.30.5 instalados. Carlos autorizó las licencias necesarias mostradas durante la instalación.
- `:app:assembleLocalDebug` PASS; compiló `QuestEntry.cpp`, locomoción/interacciones, renderer GLES, empaquetador de escena y el renderer GLES de manos articuladas por extensiones OpenXR.
- APK actual: `android/app/build/outputs/apk/local/debug/app-local-debug.apk`, versionCode `1`, versionName `0.1.0-dev`, 44,213,130 bytes; SHA-256 `393219255065203520d7e38283bcfcc1e35fa8c2da9b9c46545c1eff39ed4f63`.
- Manifest `org.escapetheuab.game.local`, NativeActivity, minSdk 32, targetSdk 34, ABI `arm64-v8a`; `apksigner verify` PASS con esquema v2 y certificado Android Debug. Incluye `libEntornVGI_quest.so` y `libopenxr_loader.so`; el enlace Android usa Bullet ARM64, ENet estático y OpenXR loader; el empaquetador incluyó 146 archivos (36,476,389 bytes) de la escena calibrada actual.
- `apksigner verify --verbose` PASS (firma v2, un firmante); `aapt dump badging` confirmó package `org.escapetheuab.game.local`, NativeActivity, minSdk 32, targetSdk 34 e `arm64-v8a`. El SHA corresponde al APK actual. ADB Platform Tools 37.0.3 lista cero dispositivos; no se instaló ni ejecutó este APK.
- APK construido inmediatamente antes del commit `c7e1dcbbe2f13e256d9e5b64527769108632a566`; todas las fuentes Android del APK son iguales a las de ese commit. Solo se modificó documentación después del build. Windows Debug/Release y CTest 26/26 en ambos se ejecutaron en esta sesión.

## Alcance de la evidencia histórica

Los datos siguientes documentan la instalación y el APK que existieron en el worktree en 2026-11-29. En el preflight del 2026-12-01 `build/android-toolchain/` y ese APK no estaban presentes en este checkout; entonces aún faltaba reconstruir el entorno. Los datos no identifican el APK actual de arriba.

## Estado

- Destino aislado: `build/android-toolchain/` (ignorado por Git). No modifica PATH/JAVA_HOME globales ni las herramientas compartidas.
- Eclipse Temurin JDK 17.0.21.1+2 x64 descargado de la API oficial Adoptium y extraído en `build/android-toolchain/jdk/jdk-17.0.21.1+2`.
- ZIP oficial: `OpenJDK17U-jdk_x64_windows_hotspot_17.0.21.1_2.zip`, SHA-256 esperado y observado `eafba0944f777abdc74d5aad16049c9b5a1275b6ce99e2939ba9f7f3e6f08c87`. `java -version` confirma 17.0.21.1+2.
- JDK 25 no fue modificado. Gradle wrapper 8.7 permanece fijado por SHA en `android/gradle/wrapper/gradle-wrapper.properties`.
- La app fija `compileSdk=34`, `buildToolsVersion=34.0.0`, CMake 3.30.5 y `ndkVersion=27.3.13750724`; app `minSdk=32`, target 34 y ABI `arm64-v8a`.
- Carlos confirmó que descargó Command-line Tools y aceptó personalmente las ocho licencias SDK.
- `sdkmanager --list` no ofrece CMake 3.25.1. Se seleccionó CMake 3.30.5 estable, que satisface `cmake_minimum_required(VERSION 3.25)`.
- Instalados: Platform Tools 37.0.3, platform android-34, Build Tools 34.0.0, NDK 27.3.13750724 y CMake 3.30.5/Ninja 1.10.2. `sdkmanager --list_installed` y ejecución de cada binario confirmaron las versiones.

## APK generado y validación del paquete

- Build final: `pwsh -NoProfile -File .\tools\quest-android-environment.ps1 -BuildApk`, con `VCPKG_ROOT` de la instalación VS en el proceso. Gradle 8.7 completó `:app:assembleLocalDebug`, configure CMake y enlace ARM64.
- El script usa un `subst` DOS temporal para acortar el Gradle User Home; Ninja había rechazado el path profundo del prefab OpenXR por superar MAX_PATH. La unidad se elimina en `finally`; no se cambia el registro ni se habilitan rutas largas globales.
- APK: `android/app/build/outputs/apk/local/debug/app-local-debug.apk`, 2,515,003 bytes; SHA-256 `bffde80c1012669e9c7c2981b5d92bc85057f31c590c3988e6f47681db5be189`.
- `aapt dump badging`: package `org.escapetheuab.game.local`, min SDK 32, target SDK 34, NativeActivity y ABI `arm64-v8a`. Manifest fusionado declara INTERNET, GLES 3.0, headtracking, `com.oculus.supportedDevices=quest3`, categorías Khronos HMD/Meta VR y biblioteca `EntornVGI_quest`.
- El APK contiene `lib/arm64-v8a/libEntornVGI_quest.so` y `lib/arm64-v8a/libopenxr_loader.so`, ambas ELF64 AArch64. `libEntornVGI_quest.so` tiene `DT_NEEDED libopenxr_loader.so`, GLESv3, EGL y bibliotecas NDK Android/log. El link Ninja incluyó `libenet.a` del triplet arm64; el ELF previo al strip define `enet_initialize` y `enet_deinitialize`. El spike inicializa y libera ENet, sin abrir una sesión LAN.
- `apksigner verify --verbose --print-certs`: válido con certificado de desarrollo Android, esquema v2, un signer; SHA-256 del certificado `84699f434eda9b27e4a539405f82866e957e963ca2e6939d72d10e5b9ef7a6e2`. No es firma de distribución.
- Warning no fatal: AGP 8.6.1 solo reconoce SDK XML hasta v3 y Command-line Tools genera XML v4. El build terminó correctamente; reevaluar al actualizar AGP de forma coordinada.
- ADB 37.0.3 está instalado. `adb devices -l` listó cero dispositivos; no se instaló ni ejecutó el APK. G1 físico sigue pendiente.

## Licencia Android SDK — aceptación completada por Carlos

Carlos confirmó haber revisado/aceptado la licencia y descargado las Windows Command-line Tools. Se conservaron en:

```text
build/android-toolchain/downloads/commandlinetools-win-15859902_latest.zip
```

El SHA-256 oficial del ZIP es `90ae805d20434428bffcb699c290860f19bb5f66a67e6b330067e3de801fb04a`. `tools/quest-android-environment.ps1` verificó ese digest antes de extraerlo.

```powershell
pwsh -NoProfile -File .\tools\quest-android-environment.ps1 -InstallSdkPackages
```

Ese comando verifica licencias ya aceptadas e instala solo los paquetes ausentes; se ejecutó y completó. No responder automáticamente a licencias pendientes.

## Compilación cuando el SDK esté preparado

La forma reproducible de compilar usa la unidad temporal interna del script para evitar que Ninja supere `MAX_PATH` al leer el prefab profundo de OpenXR. Define solo el vcpkg ya instalado y deja que el script fije JDK/SDK/cache de esta sesión:

```powershell
# Define VCPKG_ROOT en esta sesión apuntando al checkout vcpkg ya instalado en este equipo.
pwsh -NoProfile -File .\tools\quest-android-environment.ps1 -BuildApk
```

El resultado esperado está en `android/app/build/outputs/apk/local/debug/app-local-debug.apk`. No pasar a ADB hasta tener el APK. La ejecución Gradle resuelve vcpkg `arm64-android`, ENet, Bullet y el Prefab AAR Khronos. El cliente ahora enlaza `PhysicsWorld`/`PhysicsScene` de Bullet para locomoción con colisiones; el cambio requiere una compilación ARM64 nueva. ENet aún solo se inicializa/libera y no abre una sesión de red.

## Configuración persistente por checkout

Cada compañero puede guardar rutas locales sin tocar variables globales ni añadirlas al repositorio en `android/quest.local.properties` (ignorado por Git):

```properties
sdk.dir=U:/Android/EscapeTheUAB/QuestNative/android-sdk
jdk.home=C:/Users/usuario/.gradle/jdks/temurin-17
vcpkg.root=D:/Visual Studio/VC/vcpkg
# Opcional: agrupa las cachés Gradle/vcpkg fuera del repositorio.
toolchain.root=U:/Android/EscapeTheUAB/QuestNative
```

Si no se fija `jdk.home`, el lanzador prefiere un JDK 17–21 ya instalado. Un `JAVA_HOME` global incompatible se sustituye solo en el proceso del launcher y Gradle; el usuario puede fijar `jdk.home` para este checkout. El SDK de `android/local.properties` y las variables explícitas válidas conservan prioridad.

Comandos equivalentes de los wrappers:

```powershell
.\run-quest.cmd --doctor
.\run-quest.cmd -Doctor
.\run-quest.cmd --build-only
.\run-quest.cmd --install-only --device SERIAL
.\run-quest.cmd --no-launch --device SERIAL
```

El lanzador intenta `adb install -r`, que conserva datos y preferencias. Si Android rechaza la firma, informa y no desinstala. Solo `--reinstall` habilita desinstalar tras ese conflicto; la opción advierte que borra los datos locales de la aplicación. La prueba física actual de Carlos confirma SDK en `U:\Android\EscapeTheUAB\QuestNative\android-sdk`, JDK 17 en su caché Gradle y vcpkg en `D:\Visual Studio\VC\vcpkg`.

## Fuentes oficiales

- [Adoptium Temurin releases](https://adoptium.net/temurin/releases/?arch=x64&os=windows&package=jdk&version=17) y [verificación de archivos](https://adoptium.net/installation/archives/).
- [Android Studio command-line tools](https://developer.android.com/studio#command-tools), página de descarga y licencia SDK.
- [Android NDK downloads](https://developer.android.com/ndk/downloads/), [SDK tools](https://developer.android.com/tools/releases/cmdline-tools) y [Build Tools](https://developer.android.com/tools/releases/build-tools).
- AGP 8.6.1 y Gradle 8.7 están fijados por el proyecto. El Android SDK Manager ofreció CMake 3.30.5 (estable), compatible con el mínimo de CMake 3.25 del root; no instalar Android Studio ni modificar el Gradle del usuario.
