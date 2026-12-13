# Guion de grabación de Hirity

Carpeta base: `assets/audio/hirity/dialogue/`. Todas las frases nuevas están pendientes de grabación y escucha. Las secuencias indican variantes visuales locales; 10 es normal.

Descubrimiento, agarre, lanzamiento y recuperación del seguimiento están conectados. Las indicaciones de puerta, agarre y puzle se activan al mirar el objetivo correspondiente; la finalización del tutorial y el puzle resuelto se activan con acciones confirmadas. Los demás eventos necesitan integración antes de activarse automáticamente.

Copiar cada archivo Ogg Vorbis a su carpeta bajo `assets/audio/hirity/dialogue/`. La aplicación Windows ejecutada desde un directorio de compilación usa la copia de `bin/assets`; al compilar de nuevo, CMake sincroniza los archivos añadidos. No es necesario modificar C++. La previsualización por ID en F1 usa el catálogo y activa audio, subtítulo y secuencia facial; para ello los recursos faciales locales deben estar habilitados según `docs/HIRITY_INTEGRACION.md`.

| ID | Frase exacta | Archivo de destino | Contexto / evento | Emoción | Interpretación | Secuencia facial | Prioridad |
|---|---|---|---|---|---|---|---|
| `intro.wakeup` | ¡Eh! ¿Estás despierto? Pensaba que te habías quedado dormido otra vez. | `intro/wakeup.ogg` | `intro.wakeup` | talking | Cercano, preocupado | 0.0 s: 10/12; final 10 | Alta |
| `intro.phone` | Creo que ese móvil es tuyo. ¿Por qué no lo coges? | `intro/phone.ogg` | `intro.phone` | talking | Curioso | 0.0 s: 10/12; final 10 | Alta |
| `intro.escape` | Bueno, creo que tenemos un pequeño problema. No podemos salir de aquí. | `intro/escape.ogg` | `intro.escape` | sad | Inquieto | 0.0 s: 11; final 10 | Alta |
| `tutorial.door` | Prueba a abrir esa puerta. A ver si tenemos suerte. | `tutorial/door.ogg` | `tutorial.door` | talking | Animando | 0.0 s: 10/12; final 10 | Alta |
| `tutorial.grab` | Puedes coger algunas cosas. Intenta no romper nada... especialmente a mí. | `tutorial/grab.ogg` | `tutorial.grab` | happy | Bromista | 0.0 s: 10/12; final 10 | Alta |
| `tutorial.throw` | También puedes lanzar objetos. Pero no hacía falta que lo probaras conmigo. | `tutorial/throw.ogg` | `tutorial.throw` | angry | Reproche cómico | 0.0 s: 0/2/3; final 10 | Alta |
| `tutorial.locked` | Está cerrada. Excelente. Empezamos bien. | `tutorial/locked.ogg` | `tutorial.locked` | bored | Sarcástico | 0.0 s: 9; final 10 | Alta |
| `tutorial.puzzle` | Mmm... Parece que tendremos que resolver esto. | `tutorial/puzzle.ogg` | `tutorial.puzzle` | focused | Pensativo | 0.0 s: 2; final 10 | Alta |
| `tutorial.complete` | ¡Perfecto! Ya sabes lo suficiente como para sobrevivir. Creo. | `tutorial/complete.ogg` | `tutorial.complete` | happy | Entusiasta, inseguro | 0.0 s: 10/12; final 10 | Alta |
| `ambient.academic_01` | ¿Seguro que estudias informática? | `ambient/academic_01.ogg` | `ambient.academic_01` | happy | Bromista | 0.0 s: 10/12; final 10 | Baja |
| `ambient.academic_02` | Esto no estaba en el plan docente. | `ambient/academic_02.ogg` | `ambient.academic_02` | bored | Seco | 0.0 s: 9; final 10 | Baja |
| `ambient.academic_03` | Como esto entre en el examen, estamos perdidos. | `ambient/academic_03.ogg` | `ambient.academic_03` | scared | Nervioso | 0.0 s: 1; 1.5 s: 0; final 10 | Baja |
| `ambient.academic_04` | ¿Has probado a apagarlo y volverlo a encender? | `ambient/academic_04.ogg` | `ambient.academic_04` | happy | Bromista | 0.0 s: 10/12; final 10 | Baja |
| `ambient.academic_05` | Tranquilo, tengo experiencia. He visto tres tutoriales. | `ambient/academic_05.ogg` | `ambient.academic_05` | happy | Con falsa confianza | 0.0 s: 10/12; final 10 | Baja |
| `ambient.academic_06` | ¿Esto cuenta como asistencia a clase? | `ambient/academic_06.ogg` | `ambient.academic_06` | bored | Sarcástico | 0.0 s: 9; final 10 | Baja |
| `interaction.grab` | ¡Hola! ¿Me llevas de excursión? | `interaction/grab.ogg` | `interaction.grab` | happy | Sorprendido y alegre | 0.0 s: 10/12; final 10 | Media |
| `interaction.held` | ¿Me puedes dejar en el suelo? Tengo cosas que hacer. | `interaction/held.ogg` | `interaction.held` | bored | Impaciente | 0.0 s: 9; final 10 | Media |
| `interaction.throw` | ¡YO NO SOY UNA PELOTA! | `interaction/throw.ogg` | `interaction.throw` | angry | Protesta fuerte | 0.0 s: 0/2/3; final 10 | Media |
| `interaction.impact` | ¡Esto lo voy a denunciar al coordinador! | `interaction/impact.ogg` | `interaction.impact` | pain | Dolor y protesta | 0.0 s: 1; 1.5 s: 0; final 10 | Media |
| `interaction.recovery` | Estoy bien. Mi dignidad no, pero yo sí. | `interaction/recovery.ogg` | `interaction.recovery` | sad | Recuperándose | 0.0 s: 11; final 10 | Media |
| `interaction.release` | Gracias. Por fin alguien con educación. | `interaction/release.ogg` | `interaction.release` | happy | Aliviado | 0.0 s: 10/12; final 10 | Media |
| `search.wait` | ¡Oye, que tengo las piernas cortas! | `search/wait.ogg` | `search.wait` | talking | Llamando sin gritar | 0.0 s: 10/12; final 10 | Baja |
| `search.follow` | Un momento, que voy. | `search/follow.ogg` | `search.follow` | talking | Apresurado | 0.0 s: 10/12; final 10 | Baja |
| `search.lost` | ¿Te has perdido tú o me he perdido yo? | `search/lost.ogg` | `search.lost` | scared | Inquieto | 0.0 s: 1; 1.5 s: 0; final 10 | Baja |
| `progress.puzzle_complete` | ¡Chupi fantástico! No tenía ninguna duda. Bueno, alguna sí. | `progress/puzzle_complete.ogg` | `progress.puzzle_complete` | happy | Celebración tímida | 0.0 s: 10/12; final 10 | Media |
| `progress.key` | ¡Una llave! Eso sí que es progreso. | `progress/key.ogg` | `progress.key` | happy | Animado | 0.0 s: 10/12; final 10 | Media |
| `puzzle3.code_found` | Ya tenemos el código. Introdúcelo en el dispositivo del laboratorio, el que parece un microondas, en la mesa de muestras. | `puzzle3/code_found.ogg` | `puzzle3.code_found` | focused | Decidido | 0.0 s: 2; final 10 | Alta |
| `puzzle3.solved` | Código aceptado. Buen trabajo. Sigue adelante: aún queda mucha universidad por recorrer. | `puzzle3/solved.ogg` | `puzzle3.solved` | happy | Aliviado | 0.0 s: 10/12; final 10 | Alta |
| `progress.lab` | Este sitio no me da ninguna confianza. | `progress/lab.ogg` | `progress.lab` | scared | Susurrado, inquieto | 0.0 s: 1; 1.5 s: 0; final 10 | Media |
| `progress.maze` | Genial. Justo lo que nos faltaba. | `progress/maze.ogg` | `progress.maze` | bored | Sarcástico | 0.0 s: 9; final 10 | Media |
| `progress.escape` | ¡Somos libres! Bueno, hasta el próximo parcial. | `progress/escape.ogg` | `progress.escape` | happy | Aliviado | 0.0 s: 10/12; final 10 | Media |
| `ambient.terror_uneasy` | Este sitio no me da ninguna confianza... | `ambient/terror_uneasy.ogg` | `ambient.terror_uneasy` | scared | Inquietante, contenido | 0.0 s: 1; 1.5 s: 0; final 10 | Baja |
| `ambient.terror_not_here` | No deberías estar aquí. | `ambient/terror_not_here.ogg` | `ambient.terror_not_here` | disturbing | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | Baja |
| `ambient.terror_alone` | ¿Seguro que estás solo? | `ambient/terror_alone.ogg` | `ambient.terror_alone` | disturbing | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | Baja |
| `ambient.terror_heard` | ¿Has escuchado eso? | `ambient/terror_heard.ogg` | `ambient.terror_heard` | scared | Inquietante, contenido | 0.0 s: 1; 1.5 s: 0; final 10 | Baja |
| `ambient.terror_behind` | No mires detrás de ti. Es broma... creo. | `ambient/terror_behind.ogg` | `ambient.terror_behind` | disturbing | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | Baja |
| `ambient.terror_nothing` | Tranquilo. Aquí no ha pasado nada. Todavía. | `ambient/terror_nothing.ogg` | `ambient.terror_nothing` | disturbing | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | Baja |
| `ambient.terror_escape` | Yo sé cómo salir... pero no sé si deberías hacerlo. | `ambient/terror_escape.ogg` | `ambient.terror_escape` | disturbing | Inquietante, contenido | 0.0 s: 10; 1.2 s: 6/7; 3.0 s: 10; final 10 | Baja |
| `ambient.terror_together` | No tengas miedo. Yo estoy contigo. | `ambient/terror_together.ogg` | `ambient.terror_together` | talking | Inquietante, contenido | 0.0 s: 10/12; final 10 | Baja |
