# Mapa semántico provisional de las 64 voces de Hiro

Fuente: WAV originales de `assets/audio/hirity/AudiosNuevosHirity/` y primera/segunda hipótesis de Faster Whisper medium (CPU/int8). La agrupación 01–64 es la propuesta narrativa de Carlos; no prueba que cada clip pertenezca a ese evento. Ninguna toma nueva está verificada por escucha humana.

El juego solo activa automáticamente las filas marcadas **activa**. Las 41–43 forman la cinemática de terror (ver «Cinemática 41–43»). La ruta OGG y hashes de cada conversión constan en `build/hirity-audio-analysis/conversion-manifest.json`. Las tomas 50–56 sustituyen las antiguas bajo sus IDs; 57 queda pendiente de confirmación auditiva. Los OGG antiguos sustituidos y las bromas heehee/rickroll se retiraron del runtime. Los WAV originales permanecen en Git y fuera del APK.

| WAV | Bloque | Literal automático | ID | Evento / condición | Prioridad | Cara | Estado |
|---|---|---|---|---|---:|---|---|
| audioHirity-01.wav | Introducción/tutorial | Hey, it's me, it's hee-dee-dee, ask me anything. | hiro.joke.01 | Silencio de diálogo; host elige ID, clientes lo reciben | 5 | happy | activa; escucha pendiente |
| audioHirity-02.wav | Introducción/tutorial | ¡Hey! ¡Por fin te has despertado! | intro.awake_new | Inicio de introducción desktop por anfitrión; una vez por partida | 40 | talking | activa; escucha pendiente |
| audioHirity-03.wav | Introducción/tutorial | ¿Qué haces todavía sentado? ¡Levántate! | intro.stand_up | OGG catalogado sin disparador; condicionado a evento real y revisión | 40 | talking | preparada, desactivada |
| audioHirity-04.wav | Introducción/tutorial | Deberías recoger tu móvil, creo que lo vas a necesitar. | intro.phone | Fin de cinemática; móvil pendiente | 40 | talking | activa; escucha pendiente |
| audioHirity-05.wav | Introducción/tutorial | Venga va, recoge el móvil. | intro.phone_reminder2 | Solo offline: 8 s esperando el móvil; cancelar al recoger | 41 | talking | activa; escucha pendiente |
| audioHirity-06.wav | Introducción/tutorial | ¡He dicho que recojas el móvil! | intro.phone_reminder3 | Solo offline: 12 s más esperando el móvil; cancelar al recoger | 42 | angry | activa; escucha pendiente |
| audioHirity-07.wav | Introducción/tutorial | Está un poquito oscuro aquí, ¿no crees? | intro.flashlight_generic | Solo offline: móvil recogido; sin nombrar botones | 45 | talking | activa; escucha pendiente |
| audioHirity-08.wav | Introducción/tutorial | Si quieres puedes encender la linterna para ver mejor. Hácelo con la tecla F. | hiro.keyboard.08 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | talking | preparada, desactivada |
| audioHirity-09.wav | Introducción/tutorial | Si mantienes pulsado la tecla E, puedes lanzarlos. | hiro.keyboard.09 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | talking | preparada, desactivada |
| audioHirity-10.wav | Introducción/tutorial | ¡Vamos! ¡Tenemos muchas cosas que hacer! | tutorial.complete | Tutorial completado; evento existente compartido | 40 | happy | activa; escucha pendiente |
| audioHirity-11.wav | Exploración/terror | ¿No te parece extraño que no haya nadie? | hiro.ambient.11 | Silencio de diálogo; host elige ID, clientes lo reciben | 8 | talking | activa; escucha pendiente |
| audioHirity-12.wav | Exploración/terror | ¡Qué silencio! | hiro.ambient.12 | Silencio de diálogo; host elige ID, clientes lo reciben | 8 | talking | activa; escucha pendiente |
| audioHirity-13.wav | Exploración/terror | 핫소리도 했어? | — | Audio corto ambiguo; primera hipótesis en coreano | — | — | pendiente |
| audioHirity-14.wav | Exploración/terror | Creo que deberíamos seguir buscando. | hiro.ambient.14 | Silencio de diálogo; host elige ID, clientes lo reciben | 8 | talking | activa; escucha pendiente |
| audioHirity-15.wav | Exploración/terror | ¿Estás seguro de que quieres entrar ahí? | hiro.ambient.15 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | talking | preparada, desactivada |
| audioHirity-16.wav | Exploración/terror | No recuerdo que esta puerta estuviera cerrada. | hiro.ambient.16 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | talking | preparada, desactivada |
| audioHirity-17.wav | Exploración/terror | A veces, las cosas no son lo que parecen. | hiro.ambient.17 | Silencio de diálogo; host elige ID, clientes lo reciben | 8 | talking | activa; escucha pendiente |
| audioHirity-18.wav | Exploración/terror | No mires detrás de ti. | hiro.ambient.18 | Silencio de diálogo; host elige ID, clientes lo reciben | 8 | disturbing | activa; escucha pendiente |
| audioHirity-19.wav | Exploración/terror | Me encanta este sitio. Podría quedarme aquí para siempre. | hiro.terror.19 | OGG catalogado sin disparador; condicionado a evento real y revisión | 18 | disturbing | preparada, desactivada |
| audioHirity-20.wav | Exploración/terror | Y sí, tú también te quedarás aquí para siempre. | hiro.terror.20 | OGG catalogado sin disparador; condicionado a evento real y revisión | 18 | disturbing | preparada, desactivada |
| audioHirity-21.wav | Interacción física | ¡Hola otra vez! | interaction.grab | Agarre validado de Hirity; cooldown existente | 20 | happy | activa; escucha pendiente |
| audioHirity-22.wav | Interacción física | ¡Qué bien se está aquí arriba! | hiro.interaction.22 | OGG catalogado sin disparador; condicionado a evento real y revisión | 15 | happy | preparada, desactivada |
| audioHirity-23.wav | Interacción física | ¿A dónde me llevas? | hiro.interaction.23 | OGG catalogado sin disparador; condicionado a evento real y revisión | 15 | talking | preparada, desactivada |
| audioHirity-24.wav | Interacción física | ¡No me tires! | interaction.throw | Lanzamiento validado de Hirity; cooldown existente | 20 | angry | activa; escucha pendiente |
| audioHirity-25.wav | Interacción física | Whee! | hiro.interaction.25 | OGG catalogado sin disparador; condicionado a evento real y revisión | 15 | happy | preparada, desactivada |
| audioHirity-26.wav | Interacción física | ¿Pero tú qué haces? | hiro.interaction.26 | OGG catalogado sin disparador; condicionado a evento real y revisión | 18 | angry | preparada, desactivada |
| audioHirity-27.wav | Interacción física | Eso no ha tenido ninguna gracia | hiro.interaction.27 | OGG catalogado sin disparador; condicionado a evento real y revisión | 18 | angry | preparada, desactivada |
| audioHirity-28.wav | Interacción física | Te estoy empezando a coger un poquito de manía. | hiro.interaction.28 | OGG catalogado sin disparador; condicionado a evento real y revisión | 18 | angry | preparada, desactivada |
| audioHirity-29.wav | Seguimiento/búsqueda | ¡Espérame! | hiro.search.29 | OGG catalogado sin disparador; condicionado a evento real y revisión | 12 | talking | preparada, desactivada |
| audioHirity-30.wav | Seguimiento/búsqueda | No me dejes aquí solo | search.lost | Hirity descubierto y separado más de 60 s | 10 | scared | activa; escucha pendiente |
| audioHirity-31.wav | Seguimiento/búsqueda | ¿Me estás ignorando? | hiro.search.31 | OGG catalogado sin disparador; condicionado a evento real y revisión | 12 | sad | preparada, desactivada |
| audioHirity-32.wav | Seguimiento/búsqueda | No puedes esconderte de miiii | hiro.search.32 | OGG catalogado sin disparador; condicionado a evento real y revisión | 12 | disturbing | preparada, desactivada |
| audioHirity-33.wav | Seguimiento/búsqueda | ¡Te he encontrado! | search.follow | Reencuentro tras separación | 10 | talking | activa; escucha pendiente |
| audioHirity-34.wav | Pistas/puzles | quizás ese cuadro tenga algo que ver | hiro.hint.34 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | focused | preparada, desactivada |
| audioHirity-35.wav | Pistas/puzles | Creo que ese no es el orden correcto. | hiro.hint.35 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | focused | preparada, desactivada |
| audioHirity-36.wav | Pistas/puzles | ¡Eso es! ¡Lo has conseguido! | progress.puzzle_complete | Resolución del puzle aceptada por el host | 30 | happy | activa; escucha pendiente |
| audioHirity-37.wav | Pistas/puzles | Menudo desastre, ¿no deberíamos limpiarlo? | hiro.hint.37 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | focused | preparada, desactivada |
| audioHirity-38.wav | Pistas/puzles | ¿Y si intentas golpear esa lámpara? | hiro.hint.38 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | focused | preparada, desactivada |
| audioHirity-39.wav | Pistas/puzles | Parece que ya tienes todo lo necesario para salir. | hiro.hint.39 | OGG catalogado sin disparador; condicionado a evento real y revisión | 25 | talking | preparada, desactivada |
| audioHirity-40.wav | Terror/cambio | ¿Pero de verdad quieres salir? | hiro.terror.40 | Silencio de diálogo; host elige ID, clientes lo reciben | 12 | disturbing | activa; escucha pendiente |
| audioHirity-41.wav | Terror/cambio | Hey, if anything that is! (2.ª hipótesis: «¡Hey! ¡Felicidades!») | terror.sequence_41 | Cinemática: fase 1 | 25 | happy | activa; escucha pendiente |
| audioHirity-42.wav | Terror/cambio | Pero, ¿de verdad crees que vas a salir de aquí? | terror.sequence_42 | OGG catalogado sin disparador; condicionado a evento real y revisión | 30 | disturbing | preparada, desactivada |
| audioHirity-43.wav | Terror/cambio | ¡Bueno, sigamos jugando! | terror.sequence_43 | OGG catalogado sin disparador; condicionado a evento real y revisión | 30 | disturbing | preparada, desactivada |
| audioHirity-44.wav | Terror/cambio | ¿De verdad crees que alguien va a venir a buscarte? | hiro.terror.44 | Silencio de diálogo; host elige ID, clientes lo reciben | 12 | disturbing | activa; escucha pendiente |
| audioHirity-45.wav | Efecto/reacción | キッスー | hiro.reaction.45 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | talking | preparada, desactivada |
| audioHirity-46.wav | Efecto/reacción | Ah | hiro.reaction.46 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | talking | preparada, desactivada |
| audioHirity-47.wav | Efecto/reacción | Ugh. | hiro.reaction.47 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | pain | preparada, desactivada |
| audioHirity-48.wav | Efecto/reacción | Ugh. | hiro.reaction.48 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | pain | preparada, desactivada |
| audioHirity-49.wav | Efecto/reacción | Wahoo! | hiro.reaction.49 | OGG catalogado sin disparador; condicionado a evento real y revisión | 8 | happy | preparada, desactivada |
| audioHirity-50.wav | Efecto/reacción | ¡Anotop! ¡AP! | appear.voice | Reemplazo de toma anterior bajo ID estable | 10 | talking | activa; escucha pendiente |
| audioHirity-51.wav | Nueva toma de voz anterior | ¡Hola! Soy Hiriti, tu asistente personal. | story.hello | Reemplazo de toma anterior bajo ID estable | 30 | talking | activa; escucha pendiente |
| audioHirity-52.wav | Nueva toma de voz anterior | ¿Sabías que si pulsas la tecla E puedes agarrarme? ¡Pruébalo! | story.grab_me | Reemplazo de toma anterior bajo ID estable; solo teclado | 30 | talking | activa; escucha pendiente |
| audioHirity-53.wav | Nueva toma de voz anterior | ¡Lo has hecho chupi fantástico! | story.well_done | Reemplazo de toma anterior bajo ID estable | 30 | happy | activa; escucha pendiente |
| audioHirity-54.wav | Nueva toma de voz anterior | ¡Hey! ¿Dónde estás? | search.where | Reemplazo de toma anterior bajo ID estable | 20 | scared | activa; escucha pendiente |
| audioHirity-55.wav | Nueva toma de voz anterior | ven aquí | search.come | Reemplazo de toma anterior bajo ID estable | 20 | talking | activa; escucha pendiente |
| audioHirity-56.wav | Especial sin identificar | Ow! | damage.short | Reemplazo de toma anterior bajo ID estable | 10 | pain | activa; escucha pendiente |
| audioHirity-57.wav | Especial sin identificar | Agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, ag | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-58.wav | Especial sin identificar | Thanks for watching! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-59.wav | Especial sin identificar |  | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-60.wav | Especial sin identificar |  | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-61.wav | Especial sin identificar | Excuse me, sir | hiro.joke.61 | Silencio de diálogo; host elige ID, clientes lo reciben | 5 | happy | activa; escucha pendiente |
| audioHirity-62.wav | Especial sin identificar | シャ、シャパタ、シャパタタシャ、シャパタ、シャパタタFeel good! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-63.wav | Especial sin identificar | Thanks for watching please subscribe and hit that like button..... | hiro.joke.63 | Silencio de diálogo; host elige ID, clientes lo reciben | 5 | happy | activa; escucha pendiente |
| audioHirity-64.wav | Especial sin identificar | They call me Lord Hiriri, master of humanity I say Lord Hiriri, call me master, master | hiro.song.64 | Silencio de diálogo; host elige ID, clientes lo reciben | 5 | happy | activa; escucha pendiente |

## Decisiones de integración

- 04–06 forman recordatorios espaciados. Recoger el móvil cancela los pendientes. En red solo se emite 04, porque la introducción y el móvil son locales a cada jugador; 05–06 quedan limitados a offline.
- 07 es genérica y se reproduce tras recoger el móvil offline. 08, 09 y 52 dicen teclas de escritorio y no se activan en DS4 ni Quest. No se fabricó una edición cortada: eliminar la referencia al botón exigiría revisar audio y cortes.
- 21, 24, 30 y 33 usan eventos ya implementados, prioridades/cooldowns y expresiones del catálogo común. El host conserva la autoridad de la interacción y publica el ID aceptado; los clientes usan la misma ruta OGG y subtítulo.
- 34–39 requieren comprobar mecánicas y salida real. En particular 38 no se usa como instrucción de puzle y 39 no se reproduce antes de existir escape.
- 41–43 están preparadas en ese orden narrativo. Falta un acontecimiento de terror aprobado que active la secuencia una sola vez; 44 queda reservado.
- Las tomas nuevas, especialmente 45–50 y 56–64, requieren escucha. Las hipótesis de otros idiomas, texto repetitivo o vacío pueden ser efectos o alucinaciones del ASR. 50 y 56 tienen destino aprobado; 57–60 siguen sin sustitución ni evento.
- El modelo local large-v3 no pudo cargarse con la memoria comprometida y VRAM disponibles. No se repitió todo el lote ni se descargó nada. Si se reintenta solo el subconjunto dudoso, usar otro directorio/checkpoint: `progress.json` no distingue modelo.

## Comprobaciones pendientes

Escuchar las tomas activas frente a sus subtítulos antes de marcar `verified: true`; probar intro rápida/lenta, pausa, reinicio, DS4 y Quest, y la réplica de IDs en LAN. La segunda hipótesis de 41 no confirma por sí sola el contenido audible.

## Validación histórica del checkpoint `4c8f823` (no describe los cambios nuevos)

- `ffprobe` reconoce los 12 OGG como Vorbis; sus duraciones coinciden con los WAV originales y sus SHA-256 coinciden con `conversion-manifest.json`. El catálogo tiene 59 IDs y 59 rutas únicas. Los tiempos de subtítulo de respaldo se ajustaron a las duraciones medidas; los 12 textos continúan con `verified: false`.
- `AudioPlaybackTests` e `IntroSequenceTests` recién compilados pasan en Debug y Release (2/2 por configuración). El primero carga el catálogo real y comprueba que las 12 entradas resuelven a archivos OGG. Los 14 tests Python del empaquetador pasan, incluido el caso que excluye el WAV de archivo y conserva el OGG de runtime.
- El ejecutable Windows Debug compila con CMake/MSBuild. Android ARM64 `:app:assembleLocalDebug` terminó con Gradle 8.7 offline y cachés existentes; `verify_apk` pasa. El APK contiene los 12 OGG, el catálogo exacto de esta revisión y la biblioteca ARM64, sin ninguno de los 64 WAV originales. Bundle: 343 recursos, SHA-256 `34df8639138ba93b9bf811bde49fb46cf958441aa220336878e9fca4dd756aff`. APK: 45.930.859 bytes, SHA-256 `045E7BFCB8F5284323A53817DDC021A62DF7B2785C1A967E341414D266DAE8D7`.
- No se ha instalado el APK ni se ha probado la reproducción en Quest o una partida LAN real. Las voces y subtítulos requieren escucha humana antes de aprobarse.




## Decisiones de cierre de esta tanda

- Las 41–43 siguen exclusivamente reservadas para la cinemática posterior; ningún disparador automático.
- 57: dos hipótesis de ASR incompatibles; se conserva la toma anterior hasta escuchar la nueva.
- 58–60: sin identificación fiable; no se asigna evento ni se empaquetan como OGG.
- 08, 09 y 52 contienen referencias a teclas. 52 se limita a teclado; 08 y 09 no se activan en mandos o Quest.
- 19–20, 22–29, 34–35 y 37–39 están convertidos y catalogados, pero no se emiten sin un evento real y la condición narrativa adecuada.
- No se usa silencio de movimiento: el director mide tiempo desde diálogos aceptados. Solo el host selecciona los comentarios.
- Las tomas 55 y 56 reciben +3 y +2 dB respectivamente, sin compresión; el resto mantiene dinámica original.

## Validación de esta revisión

- 64 WAV originales permanecen en Git. Hay 58 OGG Vorbis preparados, 94 IDs únicos y 94 rutas únicas en el catálogo. Las tomas 13, 57–60 y 62 no se convirtieron por identificación insuficiente; no se repitió Whisper.
- Las nuevas tomas 50–56 conservan los IDs aprobados y `verified: false`. La toma 57 permanece en el archivo antiguo `damage.long` hasta comparar su contenido mediante escucha. El audio 50 usa el ID `appear.voice` y la selección de aparición ya no enumera archivos arbitrarios de la carpeta.
- La toma 10 se asocia a `tutorial.complete` y la 36 a `progress.puzzle_complete`, eventos existentes. 08 y 09 quedan catalogadas sin disparador; 08, 09 y 52 se filtran fuera de mandos, partidas online y Quest por sus referencias a teclas. La versión online y Quest usan indicaciones genéricas. Las tomas 41–43 carecen de disparador automático.
- El director cuenta tiempo desde el último diálogo aceptado, no movimiento. Selecciona comentarios tras 45 s y permite canciones/bromas tras 75 s sin diálogo importante, una vez terminado el tutorial. Descarta la repetición inmediata. Solo el host elige IDs online y los clientes los reciben por la réplica existente.
- `AudioPlaybackTests` y `RetroTests` pasaron focalizados en Debug mediante MSBuild. Los 14 tests Python del empaquetador pasaron. El CTest completo de Debug registró 58/59 a la primera por `PermissionError` del test del generador en el director temporal del sandbox; ese test pasó al repetirlo con `ESCAPETHEUAB_TEST_TMPDIR` apuntando a un director aislado del workspace. No se modificaron permisos ni se desactivó el test.
- Ninja en `build/windows-debug` no llegó a lanzar `cl.exe` en este entorno; la compilación Windows comprobada usa `build/windows-vs-diagnostic` y MSBuild. No se atribuye el bloqueo a un error de fuente ni se da por validado el launcher habitual.
- Android ARM64 compiló con Gradle offline y cachés existentes. La comprobación de APK pasó: 380 recursos, 58 OGG nuevos con SHA-256 idéntico al archivo fuente, ningún WAV original ni ninguna de las nueve voces retiradas. Esto no es una escucha humana, una instalación ni una prueba LAN.

## Cinemática 41–43 (terror de Hirity)

- **Disparo:** una vez por partida, al recoger la llave del primer puzle (`llaveRecogida()` pasa de falso a verdadero en el anfitrión u offline; en Quest `Event::PuzzleKey`). No depende del tablero ni del número de movimientos, así que sigue valiendo al integrar las piezas escondidas de master. Si Hirity aún no está descubierto o hay un menú, queda pendiente; si suena otra frase, espera hasta 6 s a que termine.
- **Fases (`src/gameplay/hirity/HorrorSequence.h`, lógica portable):** 41 (1,59 s, cara alegre, orientación suave hacia Hirity) → 42 (5,62 s, zoom del FOV de 60° a ~49°, temblor ≤ 0,6°, viñeta, cara inquietante, ambiente atenuado, vibración progresiva) → 43 (1,77 s, recuperación suave). Cada fase sigue el cursor real del audio; la siguiente frase se lanza cuando la anterior ha terminado, sin cortar ninguna.
- **Escritorio:** la mirada y el temblor son un desplazamiento visual del punto mirado (como el temblor de cordura): `n`/`opvN`, física y controles no cambian y no se bloquea ningún control. El FOV y la viñeta se anulan en pausa, menús, editor, fin de partida y OpenXR.
- **DualShock 4:** `Kind::Horror` tiene prioridad mientras dura: vibración progresiva y barra morada; al terminar vuelven los efectos anteriores. La voz usa la salida de voz existente (altavoz del mando).
- **Quest:** sin cámara, posición, temblor ni FOV forzados. Solo expresiones, el audio de Hirity, una viñeta ≤ 0,30 que respeta el ajuste de confort, atenuación del ambiente y hápticos bilaterales suaves (≤ 0,27).
- **Multijugador:** el anfitrión autoriza y encadena; las tres frases se replican como diálogos existentes y cada cliente deriva de ellas sus fases y efectos. Las peticiones de clientes con ids `terror.sequence_*` se ignoran. Quien se conecta tarde no recibe frases pasadas, y el reloj autoritativo no se toca. Un cliente que no recibe la frase siguiente suelta los efectos a los 3 s.
- **Robustez:** `Abort()` (desconexión, partida perdida) y `Reset()` (nueva partida) devuelven todo a neutro. Durante la secuencia se bloquean canciones, comentarios ambientales, tos y pasos de Hirity y cualquier otra voz suya. La progresión cromática de la infección V9 no se modifica.
- **Pendiente de validar a mano:** escucha de 41–43, sensación de cámara en escritorio, DS4 físico, confort y hápticos en Quest 3 y partida LAN real.
