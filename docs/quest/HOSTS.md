# Ejecución y recolección de evidencia por host

Estado de esta sesión (2026-12-01): ADB 37.0.1 (incluido con scrcpy 5.0.1); `adb devices -l` mostró cero dispositivos. El APK del HEAD actual no existe y el build Android se detuvo porque falta el JDK17 aislado requerido; tampoco está el SDK/NDK local esperado. No se instaló ni arrancó nada en las gafas. La evidencia física del 2026-11-30 que sigue abajo corresponde a APKs anteriores.

Estas instrucciones no habilitan cambios de cuentas, red o dispositivos. No instales herramientas como parte de una prueba. No cambies rutas, interfaces, IP, DNS, gateway, MTU, firewall ni adaptadores. Para la primera partida usa una LAN Wi-Fi convencional autorizada; ADB USB sirve para instalar/depurar y no prueba ENet.

## Windows local disponible

Registro histórico del 2026-11-29: Windows Debug y Release compilaron con el launcher; CTest dio 21/25 en ambas, con fallos `SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests` y `RetroTests`. El generador VS `--check` pasó. Esto no valida el merge actual. En la sesión 2026-12-01 Debug/Release quedaron bloqueados durante configuración de vcpkg; ver [VALIDATION.md](VALIDATION.md).

## MacBook M1 Pro — ejecutar por una persona con acceso

Desde la raíz de un checkout de la misma SHA, antes de probar registra `git rev-parse HEAD` y `git status -sb`. Si falta una herramienta, detén esa parte y registra el bloqueo; no la instales en esta tarea.

### Identidad y compilación

```bash
uname -m
sw_vers
cmake --version
ninja --version
xcode-select -p
./run-macos.sh --no-run
ctest --test-dir build/macos-debug --output-on-failure
./run-macos.sh --release
ctest --test-dir build/macos-release --output-on-failure
file build/macos-release/bin/EntornVGI
otool -L build/macos-release/bin/EntornVGI
```

`uname -m` debe indicar `arm64`. Registra cada código de salida por separado. `--no-run` solo prueba configuración/compilación; Release/CTest no prueban interacción manual ni ENet LAN.

### Proceso host de escritorio

El juego actual acepta `--host --port 7777 --name MacHost` y `--connect HOST:PUERTO --name MacClient` según `docs/MULTIJUGADOR_LAN.md`. En el Mac, inicia el host y anota el resultado en pantalla/log; no asumas que el APK Android ya admite estos argumentos.

```bash
./build/macos-release/bin/EntornVGI --host --port 7777 --name MacHost
```

Para control desktop temporal en el segundo equipo se puede probar `--connect <IPv4-LAN-del-Mac>:7777`; sustituye el marcador solo en la consola, no almacenes la IP en este documento. Esta prueba no valida Quest. No edites firewall/red por cuenta propia: si el host no acepta la conexión, recopila solo mensajes y solicita al administrador la vía autorizada.

## Meta Quest 3 — solo después de habilitación del propietario

Precondición: Carlos/propietario habilita Developer Mode y depuración ADB en el visor prestado. Nunca uses una cuenta/token GitHub personal en el dispositivo. No uses `adb -d`, `uninstall`, root ni comandos de reconfiguración del sistema.

1. Conecta ADB por USB y registra `adb devices -l`. Si está `unauthorized` o no aparece, detente; no reintentes cambiando red ni política.
2. Desde `android/`, confirma el APK y su hash. Usa el serial exacto confirmado por `adb devices -l` (sustituye `<serial>`):

   El APK preparado es `app/build/outputs/apk/local/debug/app-local-debug.apk`, SHA-256 `bffde80c1012669e9c7c2981b5d92bc85057f31c590c3988e6f47681db5be189`. Comprueba el hash de nuevo antes de instalar.

   ```bash
   APK=app/build/outputs/apk/local/debug/app-local-debug.apk
   test -f "$APK" && sha256sum "$APK"
   adb -s <serial> install -r "$APK"
   ```

   En PowerShell usa `Get-FileHash -Algorithm SHA256 <ruta-apk>` y la misma orden `adb -s <serial> install -r <ruta-apk>`. No instales en un dispositivo ambiguo.
3. El manifest del spike declara package `org.escapetheuab.game.local` y activity `android.app.NativeActivity`; lanza y recoge el log:

   ```bash
   adb -s <serial> shell am start -n org.escapetheuab.game.local/android.app.NativeActivity
   adb -s <serial> logcat -d -s EntornVGI_quest:V AndroidRuntime:E
   ```

   El sistema debe resolver la NativeActivity al `libEntornVGI_quest.so` declarado en el manifest. Si el package/activity o el nombre de biblioteca cambian al inspeccionar el APK, usa los valores del artefacto y anótalos.
4. Confirma arranque autónomo en el visor (sin PC streaming, Internet, Parallels, TeamViewer ni OXRSys), imagen binocular distinta por ojo, seguimiento estable, controles realmente enlazados y pausa/reanuda. Registra runtime, OS, build y limitaciones.
5. Recoge únicamente lo necesario: `adb -s <serial> logcat -d -s OpenXR:* AndroidRuntime:E`. Sanea números de serie, tokens, SSID/IP y datos personales antes de compartir.
6. ADB por USB solo demuestra instalación/logging. Conecta Mac y Quest a la misma LAN Wi-Fi convencional autorizada y prueba ENet desde la app real. No declares conexión por haber visto el visor en `adb devices`.

**Evidencia histórica del spike inicial:** el APK `bffde80c...` se compiló, pero en ese intento ADB no encontró dispositivo y una segunda sesión quedó `unauthorized`; esa fila describe únicamente aquel APK. El código evolucionó después: la sesión del 2026-11-30 registró OpenXR, dos vistas y la escena cargada en Quest, y se documenta en [VALIDATION.md](VALIDATION.md). Ninguno de esos resultados valida el HEAD/merge actual; para la comprobación de hoy, manda el estado de sesión al inicio de este documento. No se guarda serial ni se restablecen claves/configuración del visor.

## Informe mínimo a devolver

Incluye SHA de checkout, fecha, comandos, herramienta/versión, códigos de salida, SHA/versión del APK si aplica, OS/runtime, pasos observados, resultado de cada ojo/control/lifecycle y resultado LAN. No adjuntes logs completos ni capturas con identidad o secretos. Marca por separado compilado, tests automáticos, ejecución real, visual/interactivo y partida humana.
