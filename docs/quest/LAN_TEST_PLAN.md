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
- Si el anfitrión y la Quest tienen versiones de protocolo distintas, la conexión debe rechazarse con mensaje claro (protocolo v2 compartido).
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
