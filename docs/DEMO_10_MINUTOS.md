# Ensayo de EscapeTheUAB — objetivo 10 minutos

- Reto de 10 minutos visible arriba a la izquierda, separado de la cordura.
  Reloj nocturno 00:00 AM -> 06:00 AM (una hora cada 100 s reales); en escritorio individual termina en derrota. LAN/Quest conservan tiempo extra hasta integrar sus pantallas de resultado.
  Internamente se conserva el cronometro ascendente desde Jugar (incluye la intro)
  para registrar splits y tiempo final. No cuenta pausa, sin foco, editor,
  F1, F2 ni capturas automatizadas. Ver docs/FIN_DE_PARTIDA.md para el resultado y el modo developer.
  Quest nativo usa el mismo reloj desde gameplay disponible, sin contar menu ni perdida de foco.
- Cordura: 15 minutos de gameplay tras recoger el movil, ~33 % a los 10 minutos
  activos, latido progresivo, sin interferencia visual ni derrota a cero.
- Puzle 1: seis movimientos optimos (6, 7, 8, 12, 11, 15). Solo las fichas adyacentes
  al hueco pueden moverse. Al resolverlo en partida local, se retiran los 15 bloques
  y sus cuerpos de Bullet, manteniendo el marco, y aparece la llave existente de 3Dexter
  sobre el tablero. Se recoge con E/gatillo, sin sujetar ni lanzar. Una nueva partida
  restaura las piezas y oculta la llave. La recompensa local no modifica el protocolo LAN.
- F1 > Tutorial y cordura: tiempo actual y split de primera llave. El boton
  Finalizar cronometro de ensayo congela el tiempo sin fingir una victoria.
- Pendiente de integrar en la rama: puertas bloqueadas por llave/inventario,
  puzle 2, condicion real de escape y musica de 10 minutos. Llamar a finishGameplayRun()
  en el evento real de escape cuando este integrado (y runClock_.Finish() en Quest). No detener el reloj al completar
  el primer puzle: no equivale a escapar.
- Cronometro y cordura validados en logica pura; resolver y recoger llave requiere
  pruebas de integracion Bullet y comprobacion visual en macOS/Windows/Quest.

## Presupuesto orientativo, no medicion de una partida real
| Fase | Desde | Hasta |
|---|---:|---:|
| Despertar, movil y orientacion | 0:00 | 0:45 |
| Aula, pista y llegada al tablero | 0:45 | 2:00 |
| Puzle 1 + llave | 2:00 | 3:30 |
| Laboratorio / puzle 2 | 3:30 | 6:00 |
| Laberinto | 6:00 | 9:00 |
| Escape, desenlace, margen | 9:00 | 10:00 |

Una aproximacion 2D de los colliders estaticos del JSON, con radio de jugador de 25 cm y las puertas abiertas, encontro acceso desde el spawn a menos de 1,7 m del tablero (~33 m), la zona del laboratorio oeste (~50 m) y la entrada del laberinto (~38 m). No demuestra accesibilidad de todos los rincones ni de la salida definitiva.

No se puede certificar el tiempo completo sin terminar las mecanicas pendientes y
medir varias partidas de personas que no conozcan la solucion.
