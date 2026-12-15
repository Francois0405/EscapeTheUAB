# V7.5 — informe

Rama `feat/vr-immersive-interface` (solo local; sin push ni merge). Punto de recuperación previo: etiqueta `v7.5-pre-6b2c5f3`.

## Estado de verificación (honesto)

- **Compilado**: Quest ARM64 (APK) con todos los commits. Windows Release: ver el apartado de ejecutables.
- **Probado automáticamente antes del cambio de prioridades**: CTest Debug 68/69 y Python 126/126 en el commit del laberinto y
  el vaso; los tests de caja fuerte, vaso y secuencia final se ejecutaron en Debug y pasaron.
- **Error pendiente, no ocultado**: `RunResultScreenTests.exe` abortó (`abort() has been called`, ventana de Visual C++) tras
  alargar la victoria (`EndingDuration` pasa de 3,8 s a 4,6 s de secuencia + 3,8 s de amanecer). Causa **no investigada**;
  hipótesis: el test asume la duración de 3,8 s. No se ha tocado el test. Por orden del equipo no se han vuelto a ejecutar suites.
- Tras el último ajuste de flechas (solo intersecciones, ≥ 7 m) **no se han ejecutado** `NavigationTests` (se cambió el número
  esperado de carteles a 2..8 y no está comprobado). El plano de flechas de abajo es el anterior a ese ajuste.
- **Nada está validado a mano**; la validación física en PC y Quest la hace el equipo.

## Commits (locales)

1. `b8f2d39` laberinto ampliado + flechas solo dentro del laberinto con la orientación real de la textura.
2. `540faf9` código en el diario, alineación de la caja abierta, vaso como objeto de misión.
3. `006fb6f` flechas solo en intersecciones reales (≥ 3 salidas) y separadas ≥ 7 m.
4. `432706d` secuencia final (agua en los servidores) antes del amanecer.
5. `af22a5b` Hirity verde eléctrico (commit separado).

## Laberinto y flechas

- Interior regenerado como laberinto de rejilla (pasillo ≈ 1,4 m; despeje 0,57 m de la entrada al nicho de la caja fuerte).
  Antes, el 29,7 % del área transitable tenía pasillo < 1,20 m. Caja fuerte, mesa y agua no se tocan.
- Causa de las flechas mal orientadas: el PNG dibuja la punta hacia arriba y la UV la deja en −Y local; el modelo suponía +X.
- Dos rutas: ida (puerta → caja fuerte) y regreso (caja fuerte → salida), elegidas por `vasoGuardado()` (replicado).
- Evidencia: `tools/maze_report.py` genera planos (`build/maze-report/`, no versionado).

## Caja fuerte, código y vaso

- El código se anota en el diario existente al limpiar la mancha (`Notes.h`, compuesto con `CodeLock::kSolution`); visible en PC,
  DualShock 4 y Quest; oculto antes; se replica por el estado «limpio», así que un jugador tardío lo recibe.
- `SafeVariantAlignment.h`: al cargar la escena la caja abierta copia la pose de la cerrada y el vaso la acompaña si seguía dentro.
  **Tu movimiento manual de la caja a la mesa no estaba guardado en esta máquina**: guarda con F6 desde esta versión (una instancia
  antigua sobrescribiría el laberinto nuevo). No hay animación de puerta (la puerta forma parte del mismo OBJ): cambio directo.
- Vaso: al cogerlo se guarda (flag 0x20 del snapshot del puzle 3; el host manda), manos libres, no se puede perder ni duplicar.
  Se saca y usa de forma contextual apuntando a un rack (alcance, línea de visión y progresión validados por el host; misma
  validación de victoria V7.3). Decisión: sacar+usar es **una** interacción, no hay vaso físico en la mano en el paso final.

## Secuencia final y Hirity

- 4,6 s desde la validación: sonido (original sintetizado, `final_short_circuit.wav`), cara de susto de Hirity, racks apagándose
  uno a uno y retroceso de la corrupción; después el amanecer existente. El reloj se detiene en la validación. Una sola vez,
  se reinicia con la partida, sin repetirse para quien se une tarde. La cámara de Quest no se mueve.
- **Salpicadura visual no implementada** (solo el sonido). 
- Hirity verde: la auditoría no encontró ningún efecto azul previo; el azul es el `Kd` del modelo y el tinte de corrupción es
  verde→lila (intactos). Se añade un multiplicador temporal verde (#34CE68 / #9BFFB0) con intensidad suave y chispas discretas.
  **No implementados**: arcos/rayos procedurales y halo; es solo color del cuerpo.

## Ejecutables

- APK: `build/quest-artifacts/app-local-debug-V7_5-af22a5b.apk` (74 085 773 bytes),
  SHA-256 `c1e82412c88898bb60096c277da59d133ba68b7319b737dcb568ff9eb808c90f`.
- Windows Release: `build/windows-release/bin/EntornVGI.exe` (ver estado en la respuesta).

## Lista física

PC y Quest: código oculto antes/visible después; flechas solo en intersecciones; ancho de pasillos; caja abierta sobre la mesa con
el vaso dentro; coger el vaso → «Vaso de agua obtenido»; volver por el laberinto con la ruta de salida; usar el vaso en un rack;
secuencia y victoria única; reinicio; LAN con host/cliente y unión tardía; escoba V7.4 intacta.
