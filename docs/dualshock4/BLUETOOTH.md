# DualShock 4 por Bluetooth y DS4Windows

## Entorno medido (equipo de desarrollo, 2026-12-11)

| Elemento | Resultado |
| --- | --- |
| DS4Windows | 3.3.3 (instalación portable), perfil `Default`, proceso activo |
| Mando virtual | **DS4** (`OutputContDevice=DS4`), HID `054C:05C4`, no Xbox. Es hijo del bus `ROOT\SYSTEM` (ViGEm 1.21.442) |
| Mando físico | DualShock 4 V2 `054C:09CC` por Bluetooth (también hay un DualSense emparejado, no usado) |
| GLFW | Ve **dos** "Wireless Controller" (GUID `…c405…` virtual y `…cc09…` físico), ambos gamepad |
| HIDAPI | Ve ambos nodos; el físico entrega informes `0x11` rellenados a 547 bytes (428 de 428 con CRC válido); el virtual, informes USB `0x01` de 64 bytes |
| HidHide | Instalado, `cloak-off`, sin dispositivos ocultos ni aplicaciones en la lista blanca de juego: el juego ve físico y virtual |
| Steam | No estaba en ejecución |
| Audio BT | La DLL de 3.3.3 no contiene cadenas de "Controller speaker"/"DS4Windows Controller … Audio": **esta versión no transmite audio al altavoz por Bluetooth** |

No se instaló ni se cambió nada de DS4Windows, ViGEm ni HidHide.

## Reglas del juego (`DualShock4DeviceSelection.h`)

1. **Una sola fuente de entrada.** Con DS4Windows activo (mando virtual presente o proceso en ejecución) se usa el pad virtual y se descarta el físico; así se respetan los remapeos del usuario y no hay entradas duplicadas. Sin DS4Windows se usa el físico. No se asume que los ids virtuales coincidan con los del físico: lo virtual se detecta por ascendencia `ROOT\…` del nodo HID (CfgMgr), no por VID/PID.
2. **Un solo propietario de luz y vibración.**
   - Mando directo (USB o Bluetooth, sin DS4Windows): el juego escribe (USB: informe `0x05`; Bluetooth: informe `0x11`).
   - DS4Windows con DS4 virtual: el juego escribe un informe `0x05` mínimo al **DS4 virtual** y DS4Windows lo reenvía al físico. La luz solo se reenvía si el perfil tiene **Lightbar → Passthru** (el perfil `Default` actual usa `DS4Win` azul fijo, por lo que la luz del juego no se verá hasta cambiarlo; la vibración sí pasa).
   - DS4Windows activo sin DS4 virtual (emulación Xbox): el juego no escribe al físico (evita pisarse con DS4Windows).
   - Casilla "Luz directa (ignora DS4Windows)" en Opciones → Controles para forzar la escritura directa.
3. **Panel táctil.** Se combina (una sola flanco) el botón 13 del pad elegido en GLFW y la lectura HID de solo lectura del pad físico. Con el perfil actual (`TouchpadClickPassthru=False`) el DS4 virtual puede no reenviar el clic; la lectura del físico lo cubre. Si DS4Windows está en modo exclusivo/HidHide oculta el físico, activar `TouchpadClickPassthru` en el perfil (o mapear el botón táctil a un botón libre) o usar Tab en teclado. No se tocó ningún perfil.

## Protocolo Bluetooth (fuentes: `hid-playstation.c`, medición propia)

- Entrada `0x11`: 78 bytes (Windows la entrega rellena, 547). Bloque común desde el byte 3: sticks 3–6, botones 7–9, L2/R2 10–11. El clic del panel táctil es el bit `0x02` del byte 9. CRC32 little-endian en bytes 74–77, calculado con prefijo `0xA1` sobre los 74 primeros bytes.
- Entrada mínima `0x01` de 10 bytes: igual que USB (el clic táctil está en el byte 7).
- Salida `0x11`: 78 bytes; byte 1 `0xC0` (HID+CRC); flags en 3 (`0x03` = motores + luz); motores 6–7; RGB 8–10; CRC32 con prefijo `0xA2` sobre los 74 primeros bytes. Diferencias con USB `0x05`: ID, cabecera de 2 bytes, el payload común se desplaza +2, CRC obligatorio y **sin** volumen de altavoz (el campo de audio no se usa en Bluetooth).
- El CRC32 es el estándar (vector `123456789 → 0xCBF43926` en las pruebas).

## Audio

- USB: sin cambios (E0 + endpoint "Wireless Controller" mediante miniaudio, sin tocar la salida predeterminada).
- Bluetooth: solo si hay un endpoint virtual `DS4Windows Controller N Audio` (forks recientes de DS4Windows con "Audio output: Controller speaker"; documentación de [pav-osmolski](https://pav-osmolski.github.io/DS4Windows/docs/controller-audio/)). `ChooseEndpoint` lo prefiere al endpoint por cable y excluye micrófonos. En este equipo no existe, así que la voz sigue por el ordenador y controles, luz y vibración funcionan igual. Instalar el fork (hbashton/Pav-Osmolski) requiere autorización de la persona propietaria; no se ha hecho.
