# Mapa semántico provisional de las 64 voces de Hiro

Fuente: WAV originales de `assets/audio/hirity/AudiosNuevosHirity/` y primera/segunda hipótesis de Faster Whisper medium (CPU/int8). La agrupación 01–64 es la propuesta narrativa de Carlos; no prueba que cada clip pertenezca a ese evento. Ninguna toma nueva está verificada por escucha humana.

El juego solo activa automáticamente las filas marcadas **activa**. Las 41–43 están convertidas y catalogadas, pero sin evento automático. La ruta OGG y hashes de cada conversión constan en `build/hirity-audio-analysis/conversion-manifest.json`. Las antiguas tomas aprobadas 51–55 permanecen intactas.

| WAV | Bloque | Literal automático | ID | Evento / condición | Prioridad | Cara | Estado |
|---|---|---|---|---|---:|---|---|
| audioHirity-01.wav | Introducción/tutorial | Hey, it's me, it's hee-dee-dee, ask me anything. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-02.wav | Introducción/tutorial | ¡Hey! ¡Por fin te has despertado! | intro.awake_new | Inicio de introducción desktop por anfitrión; una vez por partida | 40 | 10/12 | activa; escucha pendiente |
| audioHirity-03.wav | Introducción/tutorial | ¿Qué haces todavía sentado? ¡Levántate! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-04.wav | Introducción/tutorial | Deberías recoger tu móvil, creo que lo vas a necesitar. | intro.phone | Fin de cinemática; móvil pendiente | 40 | 10/12 | activa; escucha pendiente |
| audioHirity-05.wav | Introducción/tutorial | Venga va, recoge el móvil. | intro.phone_reminder2 | Solo offline: 8 s esperando el móvil; cancelar al recoger | 41 | 10/12 | activa; escucha pendiente |
| audioHirity-06.wav | Introducción/tutorial | ¡He dicho que recojas el móvil! | intro.phone_reminder3 | Solo offline: 12 s más esperando el móvil; cancelar al recoger | 42 | 0/2/3 | activa; escucha pendiente |
| audioHirity-07.wav | Introducción/tutorial | Está un poquito oscuro aquí, ¿no crees? | intro.flashlight_generic | Solo offline: móvil recogido; sin nombrar botones | 45 | 10/12 | activa; escucha pendiente |
| audioHirity-08.wav | Introducción/tutorial | Si quieres puedes encender la linterna para ver mejor. Hácelo con la tecla F. | — | Tutorial de linterna: dice tecla F; requiere variante por dispositivo | — | — | pendiente |
| audioHirity-09.wav | Introducción/tutorial | Si mantienes pulsado la tecla E, puedes lanzarlos. | — | Tutorial de lanzamiento: dice tecla E; requiere variante por dispositivo | — | — | pendiente |
| audioHirity-10.wav | Introducción/tutorial | ¡Vamos! ¡Tenemos muchas cosas que hacer! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-11.wav | Exploración/terror | ¿No te parece extraño que no haya nadie? | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-12.wav | Exploración/terror | ¡Qué silencio! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-13.wav | Exploración/terror | 핫소리도 했어? | — | Audio corto ambiguo; primera hipótesis en coreano | — | — | pendiente |
| audioHirity-14.wav | Exploración/terror | Creo que deberíamos seguir buscando. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-15.wav | Exploración/terror | ¿Estás seguro de que quieres entrar ahí? | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-16.wav | Exploración/terror | No recuerdo que esta puerta estuviera cerrada. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-17.wav | Exploración/terror | A veces, las cosas no son lo que parecen. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-18.wav | Exploración/terror | No mires detrás de ti. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-19.wav | Exploración/terror | Me encanta este sitio. Podría quedarme aquí para siempre. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-20.wav | Exploración/terror | Y sí, tú también te quedarás aquí para siempre. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-21.wav | Interacción física | ¡Hola otra vez! | interaction.grab | Agarre validado de Hirity; cooldown existente | 20 | 10/12 | activa; escucha pendiente |
| audioHirity-22.wav | Interacción física | ¡Qué bien se está aquí arriba! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-23.wav | Interacción física | ¿A dónde me llevas? | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-24.wav | Interacción física | ¡No me tires! | interaction.throw | Lanzamiento validado de Hirity; cooldown existente | 20 | 0/2/3 | activa; escucha pendiente |
| audioHirity-25.wav | Interacción física | Whee! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-26.wav | Interacción física | ¿Pero tú qué haces? | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-27.wav | Interacción física | Eso no ha tenido ninguna gracia | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-28.wav | Interacción física | Te estoy empezando a coger un poquito de manía. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-29.wav | Seguimiento/búsqueda | ¡Espérame! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-30.wav | Seguimiento/búsqueda | No me dejes aquí solo | search.lost | Hirity descubierto y separado más de 60 s | 10 | 1→0 | activa; escucha pendiente |
| audioHirity-31.wav | Seguimiento/búsqueda | ¿Me estás ignorando? | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-32.wav | Seguimiento/búsqueda | No puedes esconderte de miiii | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-33.wav | Seguimiento/búsqueda | ¡Te he encontrado! | search.follow | Reencuentro tras separación | 10 | 10/12 | activa; escucha pendiente |
| audioHirity-34.wav | Pistas/puzles | quizás ese cuadro tenga algo que ver | — | Pista de cuadro: confirmar objeto y evento de puzle | — | 2 | pendiente |
| audioHirity-35.wav | Pistas/puzles | Creo que ese no es el orden correcto. | — | Orden incorrecto: confirmar rechazo real del puzle | — | 9 | pendiente |
| audioHirity-36.wav | Pistas/puzles | ¡Eso es! ¡Lo has conseguido! | — | Acierto: enlazar solo a resolución autoritativa confirmada | — | 10/12 | pendiente |
| audioHirity-37.wav | Pistas/puzles | Menudo desastre, ¿no deberíamos limpiarlo? | — | Mancha del puzle 3: confirmar momento de pista | — | 2 | pendiente |
| audioHirity-38.wav | Pistas/puzles | ¿Y si intentas golpear esa lámpara? | — | Golpear lámpara: mecánica no confirmada; desactivado | — | 2 | pendiente |
| audioHirity-39.wav | Pistas/puzles | Parece que ya tienes todo lo necesario para salir. | — | Salida: desactivado hasta condición real de escape | — | 10/12 | pendiente |
| audioHirity-40.wav | Terror/cambio | ¿Pero de verdad quieres salir? | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-41.wav | Terror/cambio | Hey, if anything that is! (2.ª hipótesis: «¡Hey! ¡Felicidades!») | terror.sequence_41 | Preparado; iniciar solo con acontecimiento de terror aprobado | 25 | 10/12 | preparada, desactivada |
| audioHirity-42.wav | Terror/cambio | Pero, ¿de verdad crees que vas a salir de aquí? | terror.sequence_42 | Preparado; segundo paso tras 41, sin autoactivación | 30 | 6/7 | preparada, desactivada |
| audioHirity-43.wav | Terror/cambio | ¡Bueno, sigamos jugando! | terror.sequence_43 | Preparado; tercer paso tras 42, sin autoactivación | 30 | 6/7 | preparada, desactivada |
| audioHirity-44.wav | Terror/cambio | ¿De verdad crees que alguien va a venir a buscarte? | — | Reservado para otro momento de tensión aprobado | — | 6/7 | pendiente |
| audioHirity-45.wav | Efecto/reacción | キッスー | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-46.wav | Efecto/reacción | Ah | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-47.wav | Efecto/reacción | Ugh. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-48.wav | Efecto/reacción | Ugh. | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-49.wav | Efecto/reacción | Wahoo! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-50.wav | Efecto/reacción | ¡Anotop! ¡AP! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-51.wav | Nueva toma de voz anterior | ¡Hola! Soy Hiriti, tu asistente personal. | story.hello | Comparar con la toma aprobada antes de sustituir | — | — | toma anterior conservada |
| audioHirity-52.wav | Nueva toma de voz anterior | ¿Sabías que si pulsas la tecla E puedes agarrarme? ¡Pruébalo! | story.grab_me (toma anterior) | Nueva toma dice tecla E; conservar voz aprobada | — | — | pendiente |
| audioHirity-53.wav | Nueva toma de voz anterior | ¡Lo has hecho chupi fantástico! | story.well_done | Comparar con la toma aprobada antes de sustituir | — | — | toma anterior conservada |
| audioHirity-54.wav | Nueva toma de voz anterior | ¡Hey! ¿Dónde estás? | search.where | Comparar con la toma aprobada antes de sustituir | — | — | toma anterior conservada |
| audioHirity-55.wav | Nueva toma de voz anterior | ven aquí | search.come | Comparar con la toma aprobada antes de sustituir | — | — | toma anterior conservada |
| audioHirity-56.wav | Especial sin identificar | Ow! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-57.wav | Especial sin identificar | Agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, agua, ag | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-58.wav | Especial sin identificar | Thanks for watching! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-59.wav | Especial sin identificar |  | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-60.wav | Especial sin identificar |  | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-61.wav | Especial sin identificar | Excuse me, sir | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-62.wav | Especial sin identificar | シャ、シャパタ、シャパタタシャ、シャパタ、シャパタタFeel good! | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-63.wav | Especial sin identificar | Thanks for watching please subscribe and hit that like button..... | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |
| audioHirity-64.wav | Especial sin identificar | They call me Lord Hiriri, master of humanity I say Lord Hiriri, call me master, master | — | Sin disparador aprobado; revisar contexto y escucha | — | — | pendiente |

## Decisiones de integración

- 04–06 forman recordatorios espaciados. Recoger el móvil cancela los pendientes. En red solo se emite 04, porque la introducción y el móvil son locales a cada jugador; 05–06 quedan limitados a offline.
- 07 es genérica y se reproduce tras recoger el móvil offline. 08, 09 y 52 dicen teclas de escritorio y no se activan en DS4 ni Quest. No se fabricó una edición cortada: eliminar la referencia al botón exigiría revisar audio y cortes.
- 21, 24, 30 y 33 usan eventos ya implementados, prioridades/cooldowns y expresiones del catálogo común. El host conserva la autoridad de la interacción y publica el ID aceptado; los clientes usan la misma ruta OGG y subtítulo.
- 34–39 requieren comprobar mecánicas y salida real. En particular 38 no se usa como instrucción de puzle y 39 no se reproduce antes de existir escape.
- 41–43 están preparadas en ese orden narrativo. Falta un acontecimiento de terror aprobado que active la secuencia una sola vez; 44 queda reservado.
- 45–50 y 56–64 requieren escucha. Las hipótesis de otros idiomas, texto repetitivo o vacío pueden ser efectos o alucinaciones del ASR; no se asigna un ID definitivo.
- El modelo local large-v3 no pudo cargarse con la memoria comprometida y VRAM disponibles. No se repitió todo el lote ni se descargó nada. Si se reintenta solo el subconjunto dudoso, usar otro directorio/checkpoint: `progress.json` no distingue modelo.

## Comprobaciones pendientes

Escuchar las tomas activas frente a sus subtítulos antes de marcar `verified: true`; probar intro rápida/lenta, pausa, reinicio, DS4 y Quest, y la réplica de IDs en LAN. La segunda hipótesis de 41 no confirma por sí sola el contenido audible.

## Validación automática de la integración

- `ffprobe` reconoce los 12 OGG como Vorbis; sus duraciones coinciden con los WAV originales y sus SHA-256 coinciden con `conversion-manifest.json`. El catálogo tiene 59 IDs y 59 rutas únicas. Los tiempos de subtítulo de respaldo se ajustaron a las duraciones medidas; los 12 textos continúan con `verified: false`.
- `AudioPlaybackTests` e `IntroSequenceTests` recién compilados pasan en Debug y Release (2/2 por configuración). El primero carga el catálogo real y comprueba que las 12 entradas resuelven a archivos OGG. Los 14 tests Python del empaquetador pasan, incluido el caso que excluye el WAV de archivo y conserva el OGG de runtime.
- El ejecutable Windows Debug compila con CMake/MSBuild. Android ARM64 `:app:assembleLocalDebug` terminó con Gradle 8.7 offline y cachés existentes; `verify_apk` pasa. El APK contiene los 12 OGG, el catálogo exacto de esta revisión y la biblioteca ARM64, sin ninguno de los 64 WAV originales. Bundle: 343 recursos, SHA-256 `34df8639138ba93b9bf811bde49fb46cf958441aa220336878e9fca4dd756aff`. APK: 45.930.859 bytes, SHA-256 `045E7BFCB8F5284323A53817DDC021A62DF7B2785C1A967E341414D266DAE8D7`.
- No se ha instalado el APK ni se ha probado la reproducción en Quest o una partida LAN real. Las voces y subtítulos requieren escucha humana antes de aprobarse.
