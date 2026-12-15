# V7.2 — Informe de ejecución

Rama `feat/vr-immersive-interface`, commit de código `ac56145` (sin push, sin integrar en master).
Punto de control previo: tag local `v7.2-pre-merge-checkpoint` = `00674de`.

## Estado por tarea

Leyenda: **V** corregido y validado automáticamente · **Y** ya funcionaba · **P** implementado, pendiente de prueba física · **B** bloqueado · **N/A**.

| # | Tarea | Estado | Notas |
|---|-------|--------|-------|
| 1 | Auditoría Git | V | Árbol limpio, `HEAD == origin` = `00674de`. |
| 2 | Integrar master | V | `merge --no-ff origin/master`, 10 commits, **sin conflictos**. |
| 3 | Arreglos de compañeros | V | Ver sección siguiente. |
| 4 | Reinicio | P | `MENU PRINCIPAL` ahora llama a `RestartRun()` (antes conservaba partida y sesión LAN). Estado de origen virtual, sprint, avisos y puzzles reiniciado. |
| 5 | Bloqueo de movimiento multijugador | P | Causa **hipotética, no reproducida**: un cliente LAN con reloj ya en marcha omitía la colocación de la cabeza y quedaba dentro de una pared. Ahora se coloca una vez por partida (`spawnPlaced_`). |
| 6 | Puzzle 3 en Quest | P | Causa: Quest dibujaba mancha y código como OBJ opacos sin `runtimeTint` (nunca se desvanecía y había z-fighting). Ahora usa el pase de calcomanía. Avisos de limpieza/código. |
| 7 | Puzzle 2 | P | Contador de seis colores (estado autoritativo, sin objetivos), háptico por dosis, aviso de acierto/fallo, resalte de tarjeta/televisor, indicación de dirección. La tarjeta no se movió. |
| 8 | Tarima | V (física P) | Collider de `obj_table` bajado de ~0.145 m a ~0.085 m, dentro del escalón de 0.10 m. Malla y escalón global intactos. |
| 9 | Comodidad del laberinto | P | Normal map ×0.45 y anisotropía 8× en `laberinto_sala3_pared*`. |
| 10 | Volumen servidor | P | `FanTrim` 0.5 → 0.178 (−9 dB; −15 dB en total). Test de rango y del crescendo. Compartido PC/Quest. |
| 11 | Panel de misión de la muñeca derecha | P | Panel fijado a la mano, paralelo al dorso, a 9.5 cm. Causa: era un billboard hacia la cabeza a 4.5 cm. Test de barrido 0–90°. |
| 12 | Sprint L3 | P | Pulsar el joystick izquierdo, ×1.45, rampa 0.25 s. `VrSprintTests`. |
| 13 | Colisiones de manos | Y + P | `HandBeyondWall` ya impedía interactuar a través de paredes; ahora además se oculta la mano tras la pared. |
| 14 | Tutorial/accesibilidad | V | Textos de movimiento, panel de controles, nota de la flor. |
| 15 | Progresión/victoria/derrota/multijugador | **Parcial** | Ver limitaciones. |
| 16 | Regresiones/builds | V | Ver resultados. |

Reloj de muñeca izquierdo, `HeadWallGuard`, `QuestWatchRenderer`: **sin cambios** (comprobado por `QuestV72ContractTests` contra el tag).
Los seis OBJ optimizados: sin cambios respecto a `00674de` (hash git idéntico) y el APK contiene los mismos bytes que el disco.

## Commits de compañeros incorporados (master)

b3b8e6a, e6f5bb2, 88b9139, fc994c4, 91f4970, d098683, 689d6b5, 7b8733a, d3eab39, 654fe22 — victoria con agua en los servidores, `water.obj`, nota de la flor narrativa, textos "escáner", orden de campos de `BloodDecalDraw`, scripts de empaquetado, ediciones de escena (F6). Los cambios de escena de F6 no se sobrescribieron.

## Resultados

- Windows Debug y Release: compilan.
- CTest Debug y Release: todos pasan **salvo `SceneLoaderTests`** (2 aserciones).
- Python (`unittest discover`), `tools/quest.py --self-test`, `generate_vs_project.py --check`: OK.
- Android ARM64 (`run-quest.ps1 -NoInstall -NoRun`): BUILD SUCCESSFUL, "Verified APK assets and ARM64 library". No se contactó ADB.

### Fallo preexistente de `SceneLoaderTests` (no causado por V7.2)

Los datos de escena de master (ediciones F6 de compañeros) contradicen sus tests: `obj_Glassware` está en y=0.30 mientras la tarjeta verde sigue en y=−0.509, y `frasco_muestras_sur` pasó a estático. No se tocaron ni la escena protegida ni el test para ocultarlo. Requiere decisión del equipo (actualizar el test o la escena).

## APK

- Ruta: `android/app/build/outputs/apk/local/debug/app-local-debug.apk`
- Tamaño: 74 055 442 bytes
- SHA-256: `F3465674ABBD5DA44D4FC940B2A5B22AF810D9E618EB07C45B2833E2B96B9566`
- Código fuente: `ac56145` (el informe se añade en un commit posterior de solo documentación).
- Bundle de recursos: 410 archivos, SHA-256 `ab5eac5a…99d799`, escena `aula_informatica_calibrada.json`.
- Contiene `blood_stain.png`, `puzzle3_code.png` y los seis OBJ optimizados.

## Limitaciones y no verificado

- **Victoria de master (agua en los servidores)** solo funciona sin conexión; el contexto de interacción de Quest no conecta `onValidatedEscape` y en red no está activa. Queda sin cambiar para no alterar reglas; requiere decisión.
- Nada se probó con visor: no hay validación física de reinicio ×5, multijugador LAN, FPS en el visor ni comodidad.
- Ruta de PC: sin cambios de código salvo textos compartidos, `ServerRoomMix.h` y el collider de la tarima.

## Lista de pruebas físicas para Carlos

1. Reiniciar 5 veces desde MENU PRINCIPAL (y volver a entrar en LAN): sin lag acumulado ni estado viejo.
2. Cliente LAN que entra tarde / reconecta: ¿se mueve y ve bien?
3. Subir a la tarima caminando y por teletransporte.
4. Laberinto: comodidad visual, sin parpadeo en paredes.
5. Volumen del servidor a oído (PC y Quest).
6. Puzzle 2: contador, háptico, aviso, resalte de la tarjeta, aviso de fallo.
7. Puzzle 3 completo (VR y multijugador): mancha se desvanece, código legible.
8. Panel derecho a 0/15/30/45/60/90° y con el brazo bajado.
9. Sprint con L3 (activar/soltar, menús, sin tracking).
10. Manos junto a paredes.
11. Tutorial y página de controles.
12. Victoria y derrota; decidir sobre la victoria con agua en Quest.
