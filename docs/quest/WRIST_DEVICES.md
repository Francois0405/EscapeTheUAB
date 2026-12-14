# Quest — interfaz inmersiva: reloj y misión en las muñecas

Solo Meta Quest. La interfaz de Windows y macOS no cambia.

## Qué se ve mientras se juega

Nada sigue a los ojos de forma permanente. Hora, tiempo restante, cordura y misión **no** se muestran en
pantalla, tampoco al bajar las manos o al perder el seguimiento.

| Se mantiene | Cuándo |
|---|---|
| Título, menú de pausa, lectura de notas | Cuando el jugador los abre |
| Tutorial inicial y diagrama de mandos | Hasta completarlo |
| «Gira/Vuelve» por pared o límite del pasillo | Aviso de seguridad VR |
| Entrada del código, destino de teletransporte, puerta cerrada | Mientras se usan |
| Ayuda de puzle al apuntar: puerta cerrada, pieza escondida, pieza junto al hueco, llave | Solo mientras se apunta (opción «Ayudas de interacción») |
| «Abrir/cerrar puerta» y «Grip: agarrar» | Solo hasta completar el tutorial |
| Verter/validar la mezcla | Con un frasco en la mano |
| Victoria y derrota | Final de partida |

El recordatorio genérico «Grip: soltar / Gatillo: lanzar» desaparece al completar el tutorial, y la línea que sigue al primer
lanzamiento dura 8 segundos.

## Reloj (muñeca izquierda)

Objeto 3D permanente sobre la muñeca: caja octogonal con bisel, pantalla hundida, tres botones laterales,
tornillos, arañazos, correa que rodea la muñeca y hebilla. Geometría original generada por código
(`src/vr/VrWatchModel.h`): **no hay assets ni texturas externos**.

| Dato | Valor |
|---|---|
| Vértices / triángulos | 2 106 / 702 (lista sin índices, sombreado plano) |
| Tamaño | 50,0 × 63,6 × 59,0 mm con la correa; caja 44 × 46 × 13 mm; pantalla 32 × 26 mm |
| Memoria de vértices | 84 240 bytes, cargados una vez en `GL_STATIC_DRAW` |
| Coste | 1 llamada de dibujo por ojo más el lienzo de la pantalla |

La pantalla muestra hora de la noche, tiempo restante (o «EXTRA»), los seis tramos y la cordura, desde el
reloj autoritativo de la partida. Se regenera solo cuando cambia algún valor. No emite luz a la escena; se
aviva al mirarla y con el aviso horario (sonido y vibración como antes).

- Sigue la articulación de muñeca (hand tracking) o el grip del mando izquierdo; nunca gira hacia la cámara.
- Sin pose seguida en ese frame no se dibuja. No se guarda ninguna pose anterior.
- Ajustes del anclaje para la prueba física: `kJointProximalOffset`, `kGripProximalOffset`, `kGripDorsalOffset`.

Vistas offline del mismo modelo y la misma pantalla (**no son capturas del visor**), generadas con
`VrWatchTests --dump` y `tools/quest_watch_preview.py`:

![Reloj](evidence/watch/watch_views.png)

## Misión (muñeca derecha)

Panel de 13 × 6 cm que solo existe mientras se gira el dorso de la muñeca derecha hacia los ojos (con mando
también: apuntar no lo abre). Muestra la misión actual, una instrucción, el progreso si se cuenta (piezas
escondidas) y la pista de química si se ha dado. No lista pasos futuros. «NUEVA» marca una misión sin leer.

Un cambio de misión ya no abre una placa delante de los ojos: suena, vibra el mando derecho y queda marcado.

## Consulta sin las muñecas

El menú de pausa muestra hora, tiempo, cordura, misión, instrucción y pista. No hay opción para recuperar el
HUD anterior.

## Subtítulos

Desactivados por defecto en Quest (subtítulos y descripción de sonidos); se activan en Accesibilidad y la
elección se conserva. Un `vr_menu_prefs.ini` anterior, sin la marca `immersive_ui`, no los reactiva. La voz,
los efectos y la reacción visual a la voz de Hirity no cambian.

Líneas del catálogo sin grabación, que con subtítulos desactivados no se oyen ni se leen: `intro.wakeup`,
`ambient.academic_01`–`06`, `ambient.terror_*` (siete), `interaction.impact`, `interaction.release`,
`search.wait` y `progress.lab/maze/escape`. Ninguna da una instrucción de puzle; las instrucciones están en la
misión, las notas y las ayudas.

## Validación física pendiente (Quest 3)

1. Posición, tamaño y alineación del reloj con manos y con mandos; que la correa no flote ni atraviese la mano.
2. Legibilidad de la pantalla a oscuras sin linterna, en ambos ojos, sin parpadeo entre pantalla y caja.
3. Girar la muñeca, girar y teletransportarse, recentrar, ocultar la mano, quitar y reponer el visor.
4. Abrir la misión a propósito y comprobar que no se abre al apuntar ni al bajar las manos.
5. Tutorial, pausa, victoria, derrota, reinicio y partida LAN.
