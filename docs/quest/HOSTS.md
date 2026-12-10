# Ejecución y recolección de evidencia por host

Estado actualizado (2026-12-01): Carlos probó físicamente el candidato sRGB y reportó manos correctas, tirones visibles y texturas ausentes en mesas y pizarra. Después se corrigió el recorte de espacios en referencias OBJ `mtllib` y se compiló/instaló otro APK ARM64 en la Quest autorizada. Candidato actual `build/quest-artifacts/app-local-debug-mtl-whitespace-fix.apk`, `0.1.0-dev`/versionCode 1, 45,633,514 bytes, SHA-256 `b0a3c3bfc54b2cf70ea54b7d4e5684d3fca151190f44fe6f2701f8bae05c2f04`; firma v2 válida y copia extraída del visor idéntica. La build enlazó renderer ARM64 y empaquetó 146 recursos. La nueva instalación inició la NativeActivity; logcat observó inicialización OpenXR/swapchain y escena, pero no una transición `READY` en esa consulta. La corrección de mesas y el defecto de pizarra aún requieren revisión visual; locomoción, colisiones, objetos, puerta y puzzle siguen sin resultado manual. Ver [VALIDATION.md](VALIDATION.md). Toolchain/cachés Android y vcpkg persisten fuera del worktree; `build/`, `android/app/build` y `.cxx` son locales.

Estas instrucciones no habilitan cambios de cuentas, red o dispositivos. No instales herramientas como parte de una prueba. No cambies rutas, interfaces, IP, DNS, gateway, MTU, firewall ni adaptadores. Para la primera partida usa una LAN Wi-Fi convencional autorizada; ADB USB sirve para instalar/depurar y no prueba ENet.

## Windows local disponible

Registro histórico del 2026-11-29: Windows Debug y Release compilaron con el launcher; CTest dio 21/25 en ambas, con fallos `SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests` y `RetroTests`. En esta base, Debug y Release compilaron desde directorios cortos exclusivos del worktree; CTest pasó 26/26 en ambos y el generador VS quedó sincronizado. El C1083 se evitó acortando el árbol completo de build de vcpkg, no cambiando el código ni sus tests. Para no volver al directorio profundo predeterminado, el launcher admite `-BuildDirectory <ruta>` o `ESCAPETHEUAB_WINDOWS_BUILD_DIR` como raíz común (añade `windows-debug`/`windows-release`). Ver [VALIDATION.md](VALIDATION.md).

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
2. Desde la raíz del repositorio, confirma el APK y su hash. Usa el serial exacto confirmado por `adb devices -l` (sustituye `<serial>`):

   APK preservado actual: `build/quest-artifacts/app-local-debug-mtl-whitespace-fix.apk`, version `0.1.0-dev` (versionCode 1), SHA-256 `b0a3c3bfc54b2cf70ea54b7d4e5684d3fca151190f44fe6f2701f8bae05c2f04` (45,633,514 bytes). Manifest `org.escapetheuab.game.local`, NativeActivity, ABI `arm64-v8a`; firma de desarrollo v2 verificada. Fuente: HEAD `bcb69baa5935f46aba134171b95c7c0ef7394bae` más el cambio local de parser en `QuestSceneRenderer.cpp`. Confirma hash y firma justo antes de instalar.

   ```bash
   APK=build/quest-artifacts/app-local-debug-mtl-whitespace-fix.apk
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

### Checklist manual breve para el APK actual

- [ ] Arranca sin PC streaming; verificar ambos ojos, seguimiento de cabeza y pausa/reanudación.
- [ ] Revisar suelo, paredes, texturas y luces; informar zonas lavadas, parpadeos o materiales ausentes. Reporte actual: tirones; mesas/pizarra sin textura en APK anterior; el nuevo fix `mtllib` queda pendiente de volver a comprobar.
- [ ] Moverse con joystick izquierdo: hacia delante relativo al yaw de la cabeza, lateral, diagonal normalizada y sin subir/bajar al mirar.
- [ ] Girar a saltos de 30° con joystick derecho; anotar mareo, repetición involuntaria o pérdida de orientación.
- [ ] Caminar contra una pared y confirmar que Bullet impide atravesarla.
- [ ] Apuntar/usar trigger y grip: agarrar, soltar y lanzar un objeto; probar una puerta y el puzle disponible.
- [ ] Con un objeto sostenido, apuntar el frasco al Glassware y el Glassware a la televisión vintage; usar el grip derecho para verter/validar (al soltarlo si ese grip sostiene el objeto). Confirmar que no lo lanza. Si no aparece la acción, leer y anotar durante los siguientes 8 s la línea de diagnóstico `Q held=... hit=... action=... puzzle=... TV=...` que aparece en el HUD; no hace falta usar ADB.
- [x] Manos visibles: Carlos confirma que se ven bien en la versión anterior. Escala/orientación/dedos y comportamiento tras el nuevo APK quedan sin validar por separado.
- [ ] Confirmar que trigger y grip responden gradualmente a su umbral, y que perder foco/reanudar no produce liberaciones o lanzamientos falsos.
- [ ] Jugar 10 minutos: anotar cuelgues, pérdida de tracking, errores visuales, calor o caída de rendimiento.
- [ ] Al terminar, recoger logcat `EntornVGI_quest`, `OpenXR` y `AndroidRuntime`; registrar SHA del APK instalado y resultado de cada casilla.

El APK contiene el contexto y runtime compartidos de ENet, pero la app aún no ofrece UI para configurar/iniciar la conexión. La prueba Mac–Quest/Windows–Quest no se puede realizar con el flujo actual; no se debe confundir conexión ADB USB con conectividad de juego. El permiso de manos permite que el runtime ofrezca datos al renderer, pero requiere comprobarlo en el visor.

**Evidencia histórica del spike inicial:** el APK `bffde80c...` se compiló, pero en ese intento ADB no encontró dispositivo y una segunda sesión quedó `unauthorized`; esa fila describe únicamente aquel APK. El código evolucionó después: la sesión del 2026-11-30 registró OpenXR, dos vistas y la escena cargada en Quest, y se documenta en [VALIDATION.md](VALIDATION.md). Ninguno de esos resultados valida el HEAD/merge actual; para la comprobación de hoy, manda el estado de sesión al inicio de este documento. No se guarda serial ni se restablecen claves/configuración del visor.

## Informe mínimo a devolver

Incluye SHA de checkout, fecha, comandos, herramienta/versión, códigos de salida, SHA/versión del APK si aplica, OS/runtime, pasos observados, resultado de cada ojo/control/lifecycle y resultado LAN. No adjuntes logs completos ni capturas con identidad o secretos. Marca por separado compilado, tests automáticos, ejecución real, visual/interactivo y partida humana.
