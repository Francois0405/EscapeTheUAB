# Integración del commit `1db0026` de Hiro (audios, música y sonidos)

Fecha: 2026-12-14. Merge de `origin/audiosHirity` sobre `integration/presentation-prep` (`09172f6`), sin commit,
push ni merge a `master`. El protocolo sigue en la versión 4 y el puzle 1 de Jiafu no cambia.

## Catálogo y voces

El catálogo de Hiro parte de una revisión anterior, así que no se ha copiado: se han aplicado campo a campo solo
sus cambios sobre las líneas cuyo audio se adopta.

| Línea | Decisión |
|---|---|
| `damage.long` | Toma 57 con el texto confirmado por Carlos (ver abajo) |
| `interaction.held`, `interaction.recovery`, `intro.escape`, `puzzle3.code_found`, `tutorial.door`, `tutorial.grab`, `tutorial.throw`, `tutorial.locked`, `tutorial.puzzle` | Antes no tenían grabación; ahora usan la de Hiro, con su texto, duración y `verified` |
| `progress.key` | Antes no tenía grabación; ahora usa la de Hiro. Sigue en `verified: false` porque él no la marcó |
| `intro.phone` | Se conserva la nuestra: misma frase y duración, otra codificación |
| `interaction.grab`, `interaction.throw`, `search.follow`, `search.lost` | Se conserva nuestra toma. Las suyas son **frases distintas** y quedan fuera (ver abajo) |
| `progress.puzzle_complete`, `tutorial.complete` | Siguen usando `success_36.ogg` y `lets_go.ogg`. Sus `puzzle_complete.ogg` y `tutorial/complete.ogg` quedan en el árbol sin usar |
| `intro.wakeup` | No se añade `wakeup.ogg`: es la misma frase que `intro.awake_new`. La entrada del catálogo no se toca |
| `tutorial/academic_01.ogg` | Ninguna línea apunta a esa ruta (el catálogo espera `ambient/academic_01.ogg`). Pendiente de que Carlos la escuche |
| `damagehirity.ogg` | Sigue eliminado |

Salvo 13, 41, 45 y 57, los `verified: true` adoptados son los que Hiro marcó en su catálogo; en esta integración
nadie ha vuelto a escuchar esos audios. No se ha transcrito ninguna grabación.

### Voces de Hiro que quedan fuera, para decidir

Están en `1db0026`, en la misma ruta que nuestra toma, y él las marcó como verificadas:

| Ruta en `dialogue/` | Frase suya | Frase nuestra |
|---|---|---|
| `interaction/grab.ogg` | «¡Hola! ¿Me llevas de excursión?» | «¡Hola otra vez!» |
| `interaction/throw.ogg` | «¡YO NO SOY UNA PELOTA!» | «¡No me tires!» |
| `search/follow.ogg` | «Un momento, que voy.» | «¡Te he encontrado!» |
| `search/lost.ogg` | «¿Te has perdido tú o me he perdido yo?» | «No me dejes aquí solo.» |

`puzzle3.code_found` cambia de «…introdúcelo en el dispositivo del laboratorio…» a «Hmm... Un código... Me
pregunto dónde podría ir.», así que la voz ya no dice dónde introducir el código.

## Decisiones tras la escucha manual de Carlos

| Toma | Integración |
|---|---|
| 13 «¿Has oído eso?» | `ambient.terror_heard` (no tenía audio ni disparador), en los comentarios de silencio; verificada |
| 41 «¡Hey! ¡Felicidades!» | Subtítulo de la cinemática verificado |
| 45 «Hee hee» | Vuelve al papel del antiguo `heehee`: alterna con «Anotop» en la reaparición; verificada |
| 57 | Sustituye a `damage.long` (misma ruta `damegehiritylong.ogg`, en lugar del archivo de `1db0026`); verificada |
| 58 tres golpes | `fx.knock`: efecto espacial desde una mesa a media distancia del anfitrión, solo tras la revelación |
| 59 | Descartada: ni se convierte ni se empaqueta |
| 60 silbidos | `fx.whistle`: efecto espacial desde la posición de Hirity |
| 62 canto | `hiro.song.62` en las canciones aleatorias, con `"gain": 0.35` |
| 63 | Descartada: fuera del director, del catálogo y del APK |

- **Ajustar el volumen del canto:** clave `gain` de `hiro.song.62` en `assets/subtitles/hirity.json` (se lee al
  arrancar; no hace falta recompilar el código, sí copiar los recursos o rehacer el APK).
- **Efectos:** no pasan por la voz de Hirity, así que no mueven la cara, no generan subtítulo de diálogo ni
  suenan en el altavoz del DualShock 4. Tienen subtítulo de accesibilidad.
- **Cooldowns:** 90 s entre canciones, bromas, risas y efectos; golpes cada 7 min como mínimo y silbidos cada
  5 min; los efectos exigen 12 s sin frases y el tutorial completado, y no suenan durante la cinemática. Canciones
  10 min por canción, bromas 5 min, risa 3 min. Los valores de los efectos están en `AmbientEffects.h`.
- **LAN:** decide el anfitrión y replica `fx.knock.<hash del id de la mesa>` o `fx.whistle` por el canal de diálogos
  existente. El formato del mensaje no cambia y el protocolo sigue en la versión 4; anfitrión y clientes deben
  compilarse de la misma revisión.

## Encadenado de diálogos

- Una sola voz de despertar por partida: el descubrimiento de Hirity lanza `intro.awake_new`, que es `once` y es
  la misma que usa la introducción de escritorio.
- `intro.phone` espera a que acabe la frase en curso (antes, saltar la cámara podía cortarla).
- La frase en cola se descarta al recoger el móvil, al reiniciar y al empezar la cinemática 41–43.
- En LAN el cliente sigue pidiendo `intro.phone` al host, como antes.
- Quest no tiene móvil que recoger, así que no encadena `intro.phone`.

## Cambio de ritmo en la cinemática 41–43

`progress.key` no tenía audio y ahora dura 3,1 s. La cinemática espera a que acabe la frase en curso, así que en
escritorio y Quest empieza unos 3 s más tarde, después de «¡Una llave! Eso sí que es progreso.». Falta comprobar
a mano que el ritmo convence.

## Música, sonidos y Quest

- Música inicial, bucle y final en escritorio y Quest. La pausa conserva la fase y la posición; una partida nueva
  vuelve a la inicial; la final sigue sonando en la pantalla de resultado.
- Las pistas duran unos 4 min 24 s (inicial y bucle) y 4 min 36 s (final).
- Sonidos de puertas nuevos a través de `editor_mix.json`; se conservan los de cerradura.
- Sonido al recoger frascos y vaso en escritorio y Quest, con variación de tono. Un cliente LAN lo oye al pulsar,
  antes de que el host confirme el agarre.
- El empaquetador de Quest incluye todos los canales del mezclador.

## Problemas del commit original corregidos

Los puntos 1, 2, 4 y 5 salen de leer el código; no se ha ejecutado su rama.

1. La introducción musical volvía a empezar tras cada pausa.
2. Al reasignar música quedaban cargadas las pistas anteriores, con prioridad sobre la nueva.
3. Tras el merge, la prueba del bucle único fallaba con el `editor_mix.json` del proyecto.
4. La frase encadenada no se cancelaba nunca, el cliente LAN perdía la del móvil y `intro.wakeup` se forzaba
   aunque ya hubiera sonado el despertar.
5. Quest no avanzaba las fases musicales, no lanzaba la final y no tenía sonido de recogida. El empaquetador no
   incluía `loop-01` ni `loop-03` (la inicial y la final).

## Verificación

| Comprobación | Resultado |
|---|---|
| Build Windows Debug y Release | Correctos |
| CTest Debug y Release | 62/62 |
| Pruebas Python | 100/101; `test_lab_navigation.test_player_routes` ya fallaba antes |
| APK `localDebug` | Compilado y `verify_apk` correcto; 66 067 941 bytes, SHA-256 `4144f00474b4a64ce70215b956c8568b8c6a740b2500b37548d61a2ef2c59ca5` |

Pruebas nuevas o ampliadas: `HirityDialogueTests`, `AudioPlaybackTests` (pausa, final y reinicio de la música) y
`test_package_quest_assets`.

`HirityDialogueTests` no se ha compilado en Linux ni macOS.

`tools/check_hirity_recordings.py` sigue fallando, igual que antes del merge, porque
`GUION_GRABACION_HIRITY.md` no refleja el audio actual de `tutorial.complete`.

## Pendiente

- Comprobar a mano el nivel de los golpes (la toma original es muy baja), la distancia a la que se oyen los
  efectos, el volumen del canto y que la risa al reaparecer no canse.
- Validación manual: escucha de las voces, mezcla y volumen de la música y de las puertas, fases musicales en una
  partida completa (incluido el posible hueco entre la inicial y el bucle, y la final de 4 min 36 s en la
  pantalla de resultado), inicio de la cinemática, Quest 3 y LAN entre dos equipos. El APK no se ha instalado.
- La música final sigue sonando si se vuelve al menú sin empezar otra partida.
- Autoría y licencia de la música y los sonidos nuevos sin anotar (ver `assets/licenses/README.md`).
