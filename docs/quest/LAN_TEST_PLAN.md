# Prueba real LAN PC–Quest (plan)

Estado: **preparada, sin ejecutar**. Ninguna prueba automática (ENet en bucle local, `NetJuegoTests`, `ENetLoopbackTests`) sustituye a una partida física entre dos dispositivos. Cada punto se marca como HARDWARE_PASS solo con evidencia (log + observación de quien prueba).

## Preparación

1. Mismo commit en todos los equipos (`python tools/build.py version`) y mismo contenido de `assets/` (el APK lleva el SHA-256 del paquete: `Quest asset bundle staged and SHA-256 verified: N files, <hash>` en logcat).
2. Misma red Wi-Fi/Ethernet (o Tailscale: ver `docs/VALIDACION_TAILSCALE.md`). El juego usa UDP, puerto por defecto 7777: permitirlo en el cortafuegos del anfitrión.
3. Anfitrión Windows/macOS: arrancar el juego → menú → Multijugador → Host. Anotar su IP (`ipconfig` / `ifconfig`).
4. Quest: abrir el menú (botón Menú izquierdo) → Multijugador → Conectar a una partida → teclear `IP:7777` → Conectar. El estado y los jugadores remotos se ven en la misma página; el log registra `Menu: connecting to …`.
5. Registro: `python tools/quest_perf_capture.py --adb <adb> --serial <serie> --seconds 600 --out build/perf/lan.log` en el equipo que tenga el visor conectado por USB, y el log del anfitrión.

## Secuencia de comprobaciones (en orden)

| # | Escenario | Qué debe ocurrir | Evidencia |
|---|---|---|---|
| 1 | Windows host, Quest cliente | Estado «Conectado»; el host ve un avatar y la Quest ve el del host | captura + log |
| 2 | Movimiento y cabeza/manos | Posición y orientación de cabeza coherentes; sin deslizamientos al girar con el joystick | observación |
| 3 | Puertas | Abrir desde la Quest: el host la ve abrirse (`InterceptDoor`, el host decide); abrir desde el host: la Quest la ve | observación + log `Door interaction` |
| 4 | Objetos | Agarrar/lanzar desde la Quest: el host ve el objeto moverse; el agarre del cliente es una solicitud al host (`RequestDynamicGrab`) | observación |
| 5 | Puzle | Mover una pieza del puzle deslizante desde un lado: el otro ve el mismo estado | observación |
| 6 | Hirity | Autoridad del host; la Quest lo ve moverse sin teletransportes constantes (log `Hiriti TELEPORT`) | log |
| 7 | Pausa local | Abrir el menú en la Quest con red activa: los demás siguen jugando, la comunicación no se corta (el log dice `online: local pause`) | observación + log |
| 8 | Teletransporte | Funciona en la Quest conectada y no atraviesa puertas cerradas | observación |
| 9 | Desconexión y reconexión | Desconectar desde el menú; reconectar; el juego no se cuelga | observación |
| 10 | macOS host | Repetir 1–9 (requiere un Mac) | — |
| 11 | Quest host | Menú → Multijugador → Crear partida; un PC se conecta | — |

## Riesgos conocidos a vigilar

- Quest como host no se ha ejercitado nunca; la autoridad física es de código compartido pero el rendimiento de Bullet + red en la Quest está sin medir.
- Si el anfitrión y la Quest tienen versiones de protocolo distintas, la conexión debe rechazarse con mensaje claro (protocolo v4 compartido; ambos deben actualizarse juntos).
- El teclado del menú solo permite dígitos, `.` y `:`; los nombres de host no están soportados (IPv4 literal).

## Añadido 2026-12-02 — laberinto nuevo y Hirity compartido (`integration/quest-hirity`)

Antes de la secuencia: instalar `app-local-debug-integration-quest-hirity.apk` (SHA-256 `10fde7f3…7b660d3`) y anotar en logcat `Quest asset bundle staged and SHA-256 verified` y el fingerprint `ET2-…` de la sesión; el host de escritorio escribe el suyo al aceptar la conexión. Deben coincidir; si el cliente es rechazado por escena, es un fallo de paridad de assets.

Pruebas físicas concretas (requieren a una persona; ninguna está automatizada):
1. Windows host + Quest cliente en LAN directa: conectan sin rechazo de escena; cada uno ve al otro, su cabeza y sus manos.
2. Recorrer el laberinto nuevo en Quest: sin atravesar paredes, sin texturas ausentes, fluidez a 72 Hz (`quest_perf_capture.py`).
3. Abrir/cerrar una puerta desde cada lado; agarrar, lanzar y soltar un objeto; el host decide la propiedad.
4. Puzle y llaves: mover una pieza desde la Quest y verla en el PC.
5. Hirity: seguimiento sin teletransportes, subtítulos al descubrirlo, agarrarlo y lanzarlo desde la Quest, frases `tutorial.*`.
6. Pausa local con red activa, teletransporte y desconexión/reconexión desde la Quest.
7. Repetir 1–6 con macOS host (requiere Mac) y después con Tailscale.

## Sesión híbrida LAN + Tailscale y preparación del anfitrión (2026-12-02)

**Diseño (comprobado en código):** el anfitrión crea un único `enet_host_create` con `ENET_HOST_ANY` y UDP 7777 (`ENetTransport.cpp`), hasta 4 clientes (`maxPeers`). Escucha en todas las interfaces IPv4 a la vez, así que la Quest entra por la IP de LAN del PC y los jugadores remotos por la IP de Tailscale del PC, **en la misma sesión ENet**; el host retransmite las poses entre todos. La Quest no necesita Tailscale para jugar por LAN.

**Automatizado (PASS):** `ENetLoopbackTests` ahora incluye host + 2 clientes simultáneos con ENet real por loopback: peers distintos, el host recibe ambas poses, cada cliente ve la pose del otro, y un cliente puede salir y reconectar sin tirar al otro. No sustituye a una prueba entre dispositivos y no demuestra el cortafuegos ni Tailscale.

**Estado del anfitrión Windows (leído el 2026-12-02, sin cambios en el sistema):**
- IPv4 de LAN: `Ethernet 4` `192.168.0.14/24`, perfil de red **Public**. Hay además adaptadores virtuales (VMware, WSL/Hyper-V, Hamachi `25.x`); usar solo la IP de la LAN donde esté la Quest.
- Cortafuegos de Windows activo en los tres perfiles, entrada sin configurar y **sin regla para `EntornVGI`**; nada escuchaba aún en UDP 7777 (el juego no estaba en ejecución). En perfil Public, Windows bloquea la entrada hasta aceptar el aviso al primer arranque como host. Si se prefiere regla explícita (PowerShell **como administrador**, no aplicada por el agente): `New-NetFirewallRule -DisplayName "EntornVGI UDP 7777" -Direction Inbound -Protocol UDP -LocalPort 7777 -Program "<ruta a EntornVGI.exe>" -Profile Private,Public -Action Allow`. No abrir ni redirigir el puerto en el router.
- Tailscale 1.x instalado en `U:\TailScale`, pero **sin conexión** (estado `NoState`, sin IP asignada): iniciar sesión antes de la prueba híbrida y leer la IP con `tailscale ip -4`. Revisar las ACL de la tailnet para permitir `udp:7777` hacia el PC anfitrión desde los jugadores remotos.

**Tailscale en Quest 3 (investigación, no verificada en hardware):** Tailscale documenta Android 8+ en móviles, tabletas y Android TV; Quest no figura como plataforma soportada. Horizon OS está basado en Android y admite APK por sideload, pero no hay fuente que confirme que el modo VPN de la app Tailscale funcione allí. Existen builds en [F-Droid](https://f-droid.org/packages/com.tailscale.ipn/) y [APKMirror](https://www.apkmirror.com/apk/tailscale-inc/tailscale/), y una app no oficial, TailSocks, que ejecuta el demonio en modo userspace sin ocupar la ranura VPN de Android (es de terceros y el juego no la usaría: ENet necesita enrutado a nivel de sistema). Prueba propuesta, opcional y aparte del juego: sideload del APK oficial, iniciar sesión, comprobar si aparece el túnel y hacer `ping` a la IP de Tailscale del PC. No se incorpora como dependencia del juego; si no funciona, los jugadores remotos solo cuentan con PC y la Quest juega por LAN.

**Orden de la prueba física (Quest + PC):** 1) conexión y movimiento; 2) puertas, objetos, Hirity y puzle; 3) pausa local y reconexión; cada paso con logcat (`quest_perf_capture.py` o `adb logcat -s EntornVGI_quest`) y el log del host. Solo después, preparar macOS-Quest con los pasos de [HOSTS.md](HOSTS.md) (`./run-macos.sh --no-run`, CTest y `--host --port 7777`); el Mac también necesita permitir UDP 7777 entrante en su firewall.

**Bloqueo actual:** `adb devices -l` no lista ningún dispositivo; el APK integrado no se ha instalado y no hay fingerprints reales ni logs de partida.
