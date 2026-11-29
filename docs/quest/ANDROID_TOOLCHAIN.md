# Entorno Android local para Quest

## Estado

- Destino aislado: `build/android-toolchain/` (ignorado por Git). No modifica PATH/JAVA_HOME globales ni las herramientas compartidas.
- Eclipse Temurin JDK 17.0.21.1+2 x64 descargado de la API oficial Adoptium y extraído en `build/android-toolchain/jdk/jdk-17.0.21.1+2`.
- ZIP oficial: `OpenJDK17U-jdk_x64_windows_hotspot_17.0.21.1_2.zip`, SHA-256 esperado y observado `eafba0944f777abdc74d5aad16049c9b5a1275b6ce99e2939ba9f7f3e6f08c87`. `java -version` confirma 17.0.21.1+2.
- JDK 25 no fue modificado. Gradle wrapper 8.7 permanece fijado por SHA en `android/gradle/wrapper/gradle-wrapper.properties`.
- La app fija `compileSdk=34`, `buildToolsVersion=34.0.0`, CMake 3.25.1 y `ndkVersion=27.3.13750724`; app `minSdk=32`, target 34 y ABI `arm64-v8a`.
- Android SDK todavía no instalado. La página oficial de Android requiere aceptación de sus términos antes de descargar Command-line Tools y usar el SDK. No acepté esos términos en nombre de Carlos.

## Intervención humana requerida — licencia Android SDK

Carlos debe abrir la [página oficial Android Studio/Command-line Tools](https://developer.android.com/studio#command-tools), revisar los términos SDK bajo “Terms and Conditions” y marcar “I have read and agree” personalmente si está autorizado para aceptar la licencia para el uso previsto. Descargue Windows Command-line Tools y guarde el ZIP oficial como:

```text
build/android-toolchain/downloads/commandlinetools-win-15859902_latest.zip
```

El SHA-256 publicado en la página de Android para ese ZIP es `90ae805d20434428bffcb699c290860f19bb5f66a67e6b330067e3de801fb04a`. Luego, desde una PowerShell interactiva en la raíz del checkout, ejecute:

```powershell
pwsh -NoProfile -File .\tools\quest-android-environment.ps1 -InstallSdkPackages
```

El script revisa el JDK aislado, prepara variables solo en el proceso, lista paquetes y abre `sdkmanager --licenses` interactivamente. Carlos revisa y acepta las licencias aplicables en ese prompt. Solo después instalará estos componentes oficiales: `platform-tools`, `platforms;android-34`, `build-tools;34.0.0`, `ndk;27.3.13750724` y `cmake;3.25.1`. No automatiza respuestas de aceptación.

## Compilación cuando el SDK esté preparado

En la misma PowerShell, define las variables de compilación para esta sesión y conserva la instalación vcpkg existente de Visual Studio:

```powershell
$tc = (Resolve-Path .\build\android-toolchain).Path
$env:JAVA_HOME = (Get-ChildItem "$tc\jdk" -Directory | Select-Object -First 1).FullName
$env:ANDROID_HOME = "$tc\android-sdk"
$env:ANDROID_SDK_ROOT = $env:ANDROID_HOME
$env:VCPKG_ROOT = 'D:\Visual Studio\VC\vcpkg'
$env:GRADLE_USER_HOME = "$tc\gradle-home"
$env:PATH = "$env:JAVA_HOME\bin;$env:ANDROID_HOME\platform-tools;$env:PATH"
java -version
adb version
python .\tools\quest.py --no-install
```

El resultado esperado está en `android/app/build/outputs/apk/local/debug/app-local-debug.apk`. No pasar a ADB hasta tener el APK. La ejecución Gradle es la prueba que resolverá vcpkg `arm64-android`, ENet y el Prefab AAR Khronos; versiones y hashes se registrarán con sus salidas reales.

## Fuentes oficiales

- [Adoptium Temurin releases](https://adoptium.net/temurin/releases/?arch=x64&os=windows&package=jdk&version=17) y [verificación de archivos](https://adoptium.net/installation/archives/).
- [Android Studio command-line tools](https://developer.android.com/studio#command-tools), página de descarga y licencia SDK.
- [Android NDK downloads](https://developer.android.com/ndk/downloads/), [SDK tools](https://developer.android.com/tools/releases/cmdline-tools) y [Build Tools](https://developer.android.com/tools/releases/build-tools).
- AGP 8.6.1 y Gradle 8.7 ya están fijados por el proyecto; no instalar Android Studio ni modificar el Gradle del usuario.
