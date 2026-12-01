# Guion de grabación de Hirity

Carpeta base: `assets/audio/hirity/dialogue/`. Copiar cada OGG a la ruta indicada. Todas las frases están pendientes de grabación y escucha. La asignación facial es provisional.

El catálogo está preparado; descubrimiento, agarre y lanzamiento están conectados. Las demás frases requieren conectar sus eventos al juego antes de poder activarse automáticamente. Copiar los OGG de las frases conectadas permite reproducirlos sin cambiar código.

| ID | Frase exacta | Archivo de destino | Interpretación | Expresión | Prioridad |
|---|---|---|---|---|---|
| `intro.wakeup` | ¡Eh! ¿Estás despierto? Pensaba que te habías quedado dormido otra vez. | `intro/wakeup.ogg` | Cercano, preocupado | talking | Alta |
| `intro.phone` | Creo que ese móvil es tuyo. ¿Por qué no lo coges? | `intro/phone.ogg` | Curioso | talking | Alta |
| `intro.escape` | Bueno, creo que tenemos un pequeño problema. No podemos salir de aquí. | `intro/escape.ogg` | Inquieto | sad | Alta |
| `tutorial.door` | Prueba a abrir esa puerta. A ver si tenemos suerte. | `tutorial/door.ogg` | Animando | talking | Alta |
| `tutorial.grab` | Puedes coger algunas cosas. Intenta no romper nada... especialmente a mí. | `tutorial/grab.ogg` | Bromista | happy | Alta |
| `tutorial.throw` | También puedes lanzar objetos. Pero no hacía falta que lo probaras conmigo. | `tutorial/throw.ogg` | Reproche cómico | angry | Alta |
| `tutorial.locked` | Está cerrada. Excelente. Empezamos bien. | `tutorial/locked.ogg` | Sarcástico | bored | Alta |
| `tutorial.puzzle` | Mmm... Parece que tendremos que resolver esto. | `tutorial/puzzle.ogg` | Pensativo | focused | Alta |
| `tutorial.complete` | ¡Perfecto! Ya sabes lo suficiente como para sobrevivir. Creo. | `tutorial/complete.ogg` | Entusiasta, inseguro | happy | Alta |
| `ambient.academic_01` | ¿Seguro que estudias informática? | `ambient/academic_01.ogg` | Bromista | happy | Baja |
| `ambient.academic_02` | Esto no estaba en el plan docente. | `ambient/academic_02.ogg` | Seco | bored | Baja |
| `ambient.academic_03` | Como esto entre en el examen, estamos perdidos. | `ambient/academic_03.ogg` | Nervioso | scared | Baja |
| `ambient.academic_04` | ¿Has probado a apagarlo y volverlo a encender? | `ambient/academic_04.ogg` | Bromista | happy | Baja |
| `ambient.academic_05` | Tranquilo, tengo experiencia. He visto tres tutoriales. | `ambient/academic_05.ogg` | Con falsa confianza | happy | Baja |
| `ambient.academic_06` | ¿Esto cuenta como asistencia a clase? | `ambient/academic_06.ogg` | Sarcástico | bored | Baja |
| `interaction.grab` | ¡Hola! ¿Me llevas de excursión? | `interaction/grab.ogg` | Sorprendido y alegre | happy | Media |
| `interaction.held` | ¿Me puedes dejar en el suelo? Tengo cosas que hacer. | `interaction/held.ogg` | Impaciente | bored | Media |
| `interaction.throw` | ¡YO NO SOY UNA PELOTA! | `interaction/throw.ogg` | Protesta fuerte | angry | Media |
| `interaction.impact` | ¡Esto lo voy a denunciar al coordinador! | `interaction/impact.ogg` | Dolor y protesta | pain | Media |
| `interaction.recovery` | Estoy bien. Mi dignidad no, pero yo sí. | `interaction/recovery.ogg` | Recuperándose | sad | Media |
| `interaction.release` | Gracias. Por fin alguien con educación. | `interaction/release.ogg` | Aliviado | happy | Media |
| `search.wait` | ¡Oye, que tengo las piernas cortas! | `search/wait.ogg` | Llamando sin gritar | talking | Baja |
| `search.follow` | Un momento, que voy. | `search/follow.ogg` | Apresurado | talking | Baja |
| `search.lost` | ¿Te has perdido tú o me he perdido yo? | `search/lost.ogg` | Inquieto | scared | Baja |
| `progress.puzzle_complete` | ¡Chupi fantástico! No tenía ninguna duda. Bueno, alguna sí. | `progress/puzzle_complete.ogg` | Celebración tímida | happy | Media |
| `progress.key` | ¡Una llave! Eso sí que es progreso. | `progress/key.ogg` | Animado | happy | Media |
| `progress.lab` | Este sitio no me da ninguna confianza. | `progress/lab.ogg` | Susurrado, inquieto | scared | Media |
| `progress.maze` | Genial. Justo lo que nos faltaba. | `progress/maze.ogg` | Sarcástico | bored | Media |
| `progress.escape` | ¡Somos libres! Bueno, hasta el próximo parcial. | `progress/escape.ogg` | Aliviado | happy | Media |
