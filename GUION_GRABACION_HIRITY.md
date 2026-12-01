# Guion de grabación de Hirity

Carpeta base: `assets/audio/hirity/dialogue/`. Todas las frases nuevas están pendientes de grabación y escucha. Las secuencias indican variantes visuales locales; 10 es normal.

Descubrimiento, agarre, lanzamiento y recuperación del seguimiento están conectados. Las indicaciones de puerta, agarre y puzle se activan al mirar el objetivo correspondiente; la finalización del tutorial y el puzle resuelto se activan con acciones confirmadas. Los demás eventos necesitan integración antes de activarse automáticamente.

Copiar cada archivo Ogg Vorbis a su carpeta bajo `assets/audio/hirity/dialogue/`. La aplicación Windows ejecutada desde un directorio de compilación usa la copia de `bin/assets`; al compilar de nuevo, CMake sincroniza los archivos añadidos. No es necesario modificar C++. La previsualización por ID en F1 usa el catálogo y activa audio, subtítulo y secuencia facial; para ello los recursos faciales locales deben estar habilitados según `docs/HIRITY_INTEGRACION.md`.

| ID | Frase exacta | Archivo de destino | Interpretación | Secuencia facial | Evento | Prioridad |
|---|---|---|---|---|---|---|
| `intro.wakeup` | ¡Eh! ¿Estás despierto? Pensaba que te habías quedado dormido otra vez. | `intro/wakeup.ogg` | Cercano, preocupado | 0.0 s: 10/12; final 10 | `intro.wakeup` | Alta |
| `intro.phone` | Creo que ese móvil es tuyo. ¿Por qué no lo coges? | `intro/phone.ogg` | Curioso | 0.0 s: 10/12; final 10 | `intro.phone` | Alta |
| `intro.escape` | Bueno, creo que tenemos un pequeño problema. No podemos salir de aquí. | `intro/escape.ogg` | Inquieto | 0.0 s: 11; final 10 | `intro.escape` | Alta |
| `tutorial.door` | Prueba a abrir esa puerta. A ver si tenemos suerte. | `tutorial/door.ogg` | Animando | 0.0 s: 10/12; final 10 | `tutorial.door` | Alta |
| `tutorial.grab` | Puedes coger algunas cosas. Intenta no romper nada... especialmente a mí. | `tutorial/grab.ogg` | Bromista | 0.0 s: 10/12; final 10 | `tutorial.grab` | Alta |
| `tutorial.throw` | También puedes lanzar objetos. Pero no hacía falta que lo probaras conmigo. | `tutorial/throw.ogg` | Reproche cómico | 0.0 s: 0/2/3; final 10 | `tutorial.throw` | Alta |
| `tutorial.locked` | Está cerrada. Excelente. Empezamos bien. | `tutorial/locked.ogg` | Sarcástico | 0.0 s: 9; final 10 | `tutorial.locked` | Alta |
| `tutorial.puzzle` | Mmm... Parece que tendremos que resolver esto. | `tutorial/puzzle.ogg` | Pensativo | 0.0 s: 2; final 10 | `tutorial.puzzle` | Alta |
| `tutorial.complete` | ¡Perfecto! Ya sabes lo suficiente como para sobrevivir. Creo. | `tutorial/complete.ogg` | Entusiasta, inseguro | 0.0 s: 10/12; final 10 | `tutorial.complete` | Alta |
| `ambient.academic_01` | ¿Seguro que estudias informática? | `ambient/academic_01.ogg` | Bromista | 0.0 s: 10/12; final 10 | `ambient.academic_01` | Baja |
| `ambient.academic_02` | Esto no estaba en el plan docente. | `ambient/academic_02.ogg` | Seco | 0.0 s: 9; final 10 | `ambient.academic_02` | Baja |
| `ambient.academic_03` | Como esto entre en el examen, estamos perdidos. | `ambient/academic_03.ogg` | Nervioso | 0.0 s: 1; 1.5 s: 0; final 10 | `ambient.academic_03` | Baja |
| `ambient.academic_04` | ¿Has probado a apagarlo y volverlo a encender? | `ambient/academic_04.ogg` | Bromista | 0.0 s: 10/12; final 10 | `ambient.academic_04` | Baja |
| `ambient.academic_05` | Tranquilo, tengo experiencia. He visto tres tutoriales. | `ambient/academic_05.ogg` | Con falsa confianza | 0.0 s: 10/12; final 10 | `ambient.academic_05` | Baja |
| `ambient.academic_06` | ¿Esto cuenta como asistencia a clase? | `ambient/academic_06.ogg` | Sarcástico | 0.0 s: 9; final 10 | `ambient.academic_06` | Baja |
| `interaction.grab` | ¡Hola! ¿Me llevas de excursión? | `interaction/grab.ogg` | Sorprendido y alegre | 0.0 s: 10/12; final 10 | `interaction.grab` | Media |
| `interaction.held` | ¿Me puedes dejar en el suelo? Tengo cosas que hacer. | `interaction/held.ogg` | Impaciente | 0.0 s: 9; final 10 | `interaction.held` | Media |
| `interaction.throw` | ¡YO NO SOY UNA PELOTA! | `interaction/throw.ogg` | Protesta fuerte | 0.0 s: 0/2/3; final 10 | `interaction.throw` | Media |
| `interaction.impact` | ¡Esto lo voy a denunciar al coordinador! | `interaction/impact.ogg` | Dolor y protesta | 0.0 s: 1; 1.5 s: 0; final 10 | `interaction.impact` | Media |
| `interaction.recovery` | Estoy bien. Mi dignidad no, pero yo sí. | `interaction/recovery.ogg` | Recuperándose | 0.0 s: 11; final 10 | `interaction.recovery` | Media |
| `interaction.release` | Gracias. Por fin alguien con educación. | `interaction/release.ogg` | Aliviado | 0.0 s: 10/12; final 10 | `interaction.release` | Media |
| `search.wait` | ¡Oye, que tengo las piernas cortas! | `search/wait.ogg` | Llamando sin gritar | 0.0 s: 10/12; final 10 | `search.wait` | Baja |
| `search.follow` | Un momento, que voy. | `search/follow.ogg` | Apresurado | 0.0 s: 10/12; final 10 | `search.follow` | Baja |
| `search.lost` | ¿Te has perdido tú o me he perdido yo? | `search/lost.ogg` | Inquieto | 0.0 s: 1; 1.5 s: 0; final 10 | `search.lost` | Baja |
| `progress.puzzle_complete` | ¡Chupi fantástico! No tenía ninguna duda. Bueno, alguna sí. | `progress/puzzle_complete.ogg` | Celebración tímida | 0.0 s: 10/12; final 10 | `progress.puzzle_complete` | Media |
| `progress.key` | ¡Una llave! Eso sí que es progreso. | `progress/key.ogg` | Animado | 0.0 s: 10/12; final 10 | `progress.key` | Media |
| `progress.lab` | Este sitio no me da ninguna confianza. | `progress/lab.ogg` | Susurrado, inquieto | 0.0 s: 1; 1.5 s: 0; final 10 | `progress.lab` | Media |
| `progress.maze` | Genial. Justo lo que nos faltaba. | `progress/maze.ogg` | Sarcástico | 0.0 s: 9; final 10 | `progress.maze` | Media |
| `progress.escape` | ¡Somos libres! Bueno, hasta el próximo parcial. | `progress/escape.ogg` | Aliviado | 0.0 s: 10/12; final 10 | `progress.escape` | Media |
| `ambient.terror_uneasy` | Este sitio no me da ninguna confianza... | `ambient/terror_uneasy.ogg` | Inquietante, contenido | 0.0 s: 1; 1.5 s: 0; final 10 | `ambient.terror_uneasy` | Baja |
| `ambient.terror_not_here` | No deberías estar aquí. | `ambient/terror_not_here.ogg` | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | `ambient.terror_not_here` | Baja |
| `ambient.terror_alone` | ¿Seguro que estás solo? | `ambient/terror_alone.ogg` | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | `ambient.terror_alone` | Baja |
| `ambient.terror_heard` | ¿Has escuchado eso? | `ambient/terror_heard.ogg` | Inquietante, contenido | 0.0 s: 1; 1.5 s: 0; final 10 | `ambient.terror_heard` | Baja |
| `ambient.terror_behind` | No mires detrás de ti. Es broma... creo. | `ambient/terror_behind.ogg` | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | `ambient.terror_behind` | Baja |
| `ambient.terror_nothing` | Tranquilo. Aquí no ha pasado nada. Todavía. | `ambient/terror_nothing.ogg` | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | `ambient.terror_nothing` | Baja |
| `ambient.terror_escape` | Yo sé cómo salir... pero no sé si deberías hacerlo. | `ambient/terror_escape.ogg` | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | `ambient.terror_escape` | Baja |
| `ambient.terror_together` | No tengas miedo. Yo estoy contigo. | `ambient/terror_together.ogg` | Inquietante, contenido | 0.0 s: 10/12; final 10 | `ambient.terror_together` | Baja |
