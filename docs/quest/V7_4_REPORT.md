# V7.4 — Puzle 3 offline en Quest (limpieza de sangre con la escoba)

Rama `feat/vr-immersive-interface`, partiendo de `8859017` (V7.3). Código: `6f7da45` y `b9a23d8`; merge de `origin/master` (audios) `15c81cd`. Sin push ni merge a `master`.

## Causa raíz (confirmada en código)
`UpdateNetworkBroomPuzzle()` en `QuestEntry.cpp` hacía `if (!networkGame_.IsHosting()) return;` antes de `observarEscoba()`,
`UpdateBroomCleaning()` y del disparo de `puzzle3.code_found`. `IsHosting()` es false con `NetworkPhase::Offline`
(`NetGame.h`), así que en Quest individual la limpieza nunca se ejecutaba y tampoco el diálogo asociado.
Además, aun siendo host, el delta de limpieza exigía `!menuBlocking_`, de modo que un visitante que barría se detenía
si el host abría su menú.

## Corrección
- `PlanBroomUpdate()` (`InteractionRuntime`) decide por rol: offline y host avanzan el gameplay; solo el host procesa
  propietario remoto, solicitudes de código y publicación de estado; el cliente solo aplica snapshots.
- La mano local solo cuenta con entrada activa (se sustituye `fpsInputActive` en una copia del contexto); la escoba de un
  visitante sigue limpiando con el menú del host abierto mientras la sesión compartida está activa. Pausa/menú offline,
  partida terminada y deltas inválidos no avanzan.
- No se tocan `kCleanSeconds`, `kBristleHeight`, el agarre vertical de `PhysicsScene`, posiciones ni modelos.
- Diagnóstico opt-in: `BroomPuzzleObj::evaluarContacto()` devuelve punta de cerdas, posición local respecto a la mancha,
  distancia vertical y motivo de rechazo (`not-held`, `bristles-out-of-height`, `bristles-outside-stain`…).

## Pruebas
- `BroomPuzzleTests`: plan por rol (offline, host, host con menú, cliente, pausa, fin, delta inválido) y evento de
  finalización una sola vez; se conservan las de agarre vertical, progreso gradual, llave, caja fuerte y vaso.
- `QuestV74BroomTests` (contrato de código, ejecutable sin visor): falla con el `QuestEntry.cpp` de V7.3 (3 fallos +
  2 errores, comprobado) y pasa con el corregido.
- Windows Debug y Release compilan; CTest Debug 69/69 y Release 69/69; Python `unittest discover` 126/126;
  `quest.py --self-test` y `generate_vs_project.py --check` (137 fuentes) correctos; ARM64 compila.
- No ejecutado: sesión real offline/host/cliente ni reconexión/reinicio sobre el visor (cubiertos por tests
  anteriores de V7.3 a nivel de lógica; el flujo de `QuestEntry` solo está verificado por contrato de código).

## Audios de Hirity
- `puzzle3.code_found` y `puzzle3.solved` existen, son OGG válidos y están en el APK byte a byte. Con el flujo offline
  corregido `code_found` vuelve a ser alcanzable (solo si Hirity ya fue descubierto, regla existente).
- El catálogo `assets/subtitles/hirity.json` referencia 19 `.ogg` inexistentes, ninguno disparado por código fuente
  (grep sin coincidencias): `intro/wakeup`, `ambient/academic_01..06`, `interaction/impact`, `interaction/release`,
  `search/wait`, `progress/lab`, `progress/maze`, `progress/escape`, `ambient/terror_uneasy`, `terror_not_here`,
  `terror_alone`, `terror_behind`, `terror_nothing`, `terror_escape`, `terror_together`. No existen con otros nombres
  en `origin/master` ni `origin/audiosHirity` (solo `terror_heard` e `intro/escape`, ya presentes). **Pendiente de grabar
  solo si el equipo quiere activar esas líneas**; no se han generado voces ni sustituido diálogos.
- **Integrado**: `origin/master` en `90ee500` (incluye `6b48a4c`, `131df48` y «Me faltaba una carpeta xd») se fusionó en
  `15c81cd` sin conflictos; solo cambian archivos `.ogg` (grabaciones de los compañeros, sin modificar) y se borra
  `dialogue/tutorial/academic_01.ogg`, sin referencias activas (el catálogo solo cita `ambient/academic_01.ogg`, que no existía).
  `audiosHirity` coincide con `6b48a4c`; `master` ya la supera.
- Catálogo (96 entradas) frente a archivos: `hiro.hint.37` → `progress/clean_37.ogg` existe y es OGG válido, pero la entrada no
  tiene `event` y ningún código la dispara por id (comportamiento previo; no se ha cambiado). `puzzle3.code_found` y
  `puzzle3.solved` existen y son OGG válidos.
- Siguen faltando 20 archivos referenciados: `progress.lab` y `progress.maze` **siguen sin
  grabación**; tampoco `progress.escape`, `intro.wakeup`, `interaction.impact/release`, `search.wait` ni `ambient.terror_*`
  (uneasy, not_here, alone, behind, nothing, escape, together). Ninguno se dispara desde el código fuente.
- APK: los 76 `.ogg` de Hirity del paquete coinciden byte a byte con la fuente (sin versiones cacheadas antiguas).

## Diagnóstico ADB
```
adb shell setprop debug.escapetheuab.broom 1
adb logcat -s EntornVGI_quest | findstr /C:"[broom]"
adb shell setprop debug.escapetheuab.broom 0
```
Líneas `[broom]` cada 2 s (0,5 s mientras se limpia) con modo, delta, agarre, propietario, centro/punta de cerdas, posición
local en la mancha, dz, contacto, motivo, progreso y evento de finalización. Desactivado por defecto; la propiedad se
consulta como máximo una vez por segundo.

## APK
`build/quest-artifacts/app-local-debug-V7_4-15c81cd.apk`, 74.069.434 bytes, SHA-256
`C3F8961E0012B45B6A102F2E926A1FD839723D83E7E3ECFAC48A2F9334E5DA29`, commit incrustado `15c81cd`, `localDebug` ARM64.
Tras el merge: CTest Debug 69/69 y Release 69/69, Python 126/126, `generate_vs_project.py --check` correcto.
No se usó ADB ni se instaló. (Esta APK sustituye a la de `b9a23d8`.)

## Checklist física (pendiente)
1. Partida individual: coger la escoba, comprobar que queda vertical y que las cerdas tocan el suelo.
2. Barrer sobre la mancha ≈7 s acumulados: la sangre se desvanece y el código aparece; con Hirity descubierto suena `puzzle3.code_found`.
3. Interrumpir y retomar: el progreso se conserva; con el menú abierto no avanza offline.
4. Introducir el código, abrir la caja fuerte, coger el vaso y ganar en los servidores.
5. Anfitrión + cliente: el cliente barre con el menú del anfitrión abierto; el cliente ve el progreso replicado.
6. Reiniciar y repetir. Si falla, adjuntar la salida `[broom]`.
Hasta que Carlos confirme la limpieza en el visor, el problema no se considera resuelto físicamente.
