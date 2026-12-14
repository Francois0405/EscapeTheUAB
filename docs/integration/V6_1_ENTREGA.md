# V6.1: integración sobre el mapa vigente

Base: `6cfd6c2`. La escena calibrada, el protocolo LAN (v4), los ids y las claves JSON no cambian.

## Cambios de comportamiento

- **Servidores.** Ocho racks por id en `src/rendering/ServerActivity.h` y en
  `tools/hirity_infection/config.json`. Los datos derivados de la infección V9 están regenerados con la misma
  semilla, colores y línea de tiempo. Se ajustaron las densidades: la geometría nueva no admitía las antiguas.
- **Puerta de la escoba** (`puerta_acceso_laboratorio`). Cerrada hasta recoger la tarjeta verde del puzle 2.
  La condición se deduce del código existente (la tarjeta no abría ninguna puerta): **falta que el autor del
  puzle la confirme**. Regla en `src/gameplay/inventory/KeyInventory.h`.
- **Misiones.** Solo se muestra la actual y las completadas, en escritorio y en el panel de muñeca. El puzle 2
  (mezcla y tarjeta) tiene ahora sus dos misiones.
- **Móvil, piezas y puzle 2.** Aviso persistente hasta recoger el móvil, luz de ayuda de piezas más amplia e
  intensa, y los avisos de la mezcla dicen de dónde sale la receta.
- **Menú multijugador.** El panel usa texto y botones a la escala de la caja cinematográfica.

## Quest

- Panel de tutorial con el diagrama de los dos mandos (`src/vr/QuestControlsPanel.h`). Es el fallback: los
  modelos oficiales (`XR_FB_render_model`, ni su detección opcional) no están integrados. Se oculta al completar
  el lanzamiento; el último paso queda en una línea del HUD.
- Reloj en el HUD hasta que el de muñeca se haya visto al menos medio segundo.
- Cabeza o mano al otro lado de una pared: fundido y sin interacción ni teletransporte
  (`src/vr/HeadWallGuard.h`).
- «Jugar» tras una derrota reinicia la partida sin cerrar la aplicación.
- «Releer notas» en el menú de pausa; `A` pasa a la siguiente.

## Pendiente

- Prueba física en Quest 3 de todo lo anterior. La APK se compila y se verifica, pero no se ha instalado.
- Modelos Touch Plus oficiales o 3D.
- Paridad de las luminarias entre Quest y escritorio.
- Condición de victoria (equipo).
- `origin/esp` sin integrar: coincide en `MainLoop.cpp` e `InteractionRuntime.cpp`.

## V6.3 (correcciones tras las pruebas)

- **Zumbido de servidores.** Una sola voz para los ocho racks (ya era así). Niveles a −12 dB
  (`src/audio/ServerRoomMix.h`): junto a los racks 0,42 → 0,105; puerta abierta 0,16 → 0,04; puerta cerrada
  0,026 → 0,0065. Dentro de la sala ya no es plano: sube desde la puerta (0,04) hasta los racks. Alcance
  exterior de 3 m a 4,5 m. Sin cambios en el volumen general ni en el deslizador. **Sin escuchar por una persona.**
- **Puzle 1.** En la mesa del profesor del aula (`mesa_control_sur`), girado 180° hacia los alumnos. Solo se
  mueven tablero, llave y 15 piezas en la escena. El tablero sobresale unos 11,5 cm por delante y por detrás.
  Las piezas escondidas no se mueven. `lab_v2_puzzle_light` sigue como luz de sala.
  El objetivo de escritorio que decía «puzle del laboratorio» ahora dice «puzle de la mesa del profesor».
- **Cartel SERVER.** La luminaria de esa puerta (ambas caras) y su luz suben 0,53 m
  (`src/rendering/AccentSurfaces.h`). Las demás puertas no tienen cartel y no cambian.
- Todos los jugadores de una partida necesitan la misma versión: la posición del tablero viene de la escena.

## Aula: logo UAB dañado

- El cuadro grande de la pared este se sustituye por las siglas UAB en 3D, con desconchones, una grieta en la
  A, una esquina rota y la B algo caída, más grietas y yeso visto en la pared. Sin física.
- La foto de las columnas (referencia del puzle 1) es ahora un portarretratos de 0,44 m en la mesa del profesor.
- Mesa: 1,54 × 0,82 → 1,60 × 1,10 m, misma altura. Tablero, llave y piezas se desplazan 3 cm y 14 cm.
- Retirado el cartel `viu_la_uab_cartel`, que quedaba oculto detrás del cuadro.
- Rótulo averiado: las siglas emiten su propio verde, con un halo en la pared (un quad aditivo, sin luz Phong)
  y bajadas suaves e irregulares en un ciclo de 17 s; nunca bajan del 40 % (`SignId` en
  `src/rendering/ServerActivity.h`, `src/rendering/SignGlow.h`). En la ruta nativa de Quest la emisión usa el
  mínimo proporcional a la textura de las pistas impresas, para no borrar el deterioro.
- Sin probar en Quest.
