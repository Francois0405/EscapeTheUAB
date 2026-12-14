# Procedencia y derechos de los assets

## Imagen del DualShock 4 (`ui/ds4_front.png`)

Fotografía del mando en vista cenital, usada en la guía de controles del menú de pausa y de opciones.

| Campo | Valor |
|---|---|
| Origen | Wikimedia Commons, [`Sony DualShock 4 wireless controller for PlayStation 4 (black) - top view.jpg`](https://commons.wikimedia.org/wiki/File:Sony_DualShock_4_wireless_controller_for_PlayStation_4_(black)_-_top_view.jpg) |
| Autoría | ITEagle Europe - Sebastiaan Broekhoven |
| Licencia | CC BY-SA 4.0 ([texto](https://creativecommons.org/licenses/by-sa/4.0/)); la atribución es obligatoria |
| Cambios | Recorte del fondo (máscara con GrabCut, canal alfa suavizado), recorte al contorno y reducción a 1400 px de ancho. Sin retoque del color. Hecho el 2026-12-11 |
| Obra derivada | `ds4_front.png` hereda CC BY-SA 4.0 (compartir igual). El código del juego no se ve afectado; si se redistribuye la imagen sola, debe hacerse bajo la misma licencia |
| SHA-256 original (3000×3000) | `a19b82f12054b1942d1c24d0412c5d36111c2fcbf44a8fff094ed94b70045d6c` |
| SHA-256 `ds4_front.png` | `741c17ebf07dcbf9e67aa5a73ba63009d4b50a6c3b3f58d9a7373dfff02ba772` |
| Atribución en el juego | Pantalla de Créditos |

Candidatas descartadas: `DualShock 4.jpg` (Evan-Amos, dominio público) está tomada en perspectiva, no en vista frontal. DualShock 4 es una marca de Sony Interactive Entertainment; la imagen solo ilustra el mando compatible. Esto es un registro de procedencia, no un dictamen legal.

## Hirity: Verity More Faces

Las variantes en `assets/models/hirity/` son conversiones de **Verity More Faces**, de **Verity ANIMATES** ([@IDK-KWI](https://sketchfab.com/IDK-KWI)). Carlos confirmó el 2 de diciembre de 2026 que verificó la licencia y que permite incorporar y distribuir el modelo con EscapeTheUAB. La denominación exacta de la licencia y el enlace específico al modelo no se han proporcionado; no se atribuye aquí una licencia concreta.

Revisado el 2026-11-26. Esto es un registro de evidencias, no un dictamen legal.

## Verificados: mismo contenido que el publicado por el origen

Comparados byte a byte (MD5) con el fichero que descarga hoy el publicador.

| Fichero en `assets/models/escape_pack/arquitectura/` | Origen | Licencia declarada por el publicador |
|---|---|---|
| `suelo.jpg` | Poly Haven `concrete_floor_painted`, Diffuse 4K | CC0, <https://polyhaven.com/license> |
| `pared.jpg` | Poly Haven `blue_metal_plate`, Diffuse 4K | CC0 |
| `techo.jpg` | Poly Haven `ceiling_interior`, Diffuse 4K | CC0 |
| `suelo_laboratorio.jpg` | Poly Haven `metal_grate_rusty`, Diffuse 4K | CC0 |
| `metal_walkway010_color.png` | ambientCG `MetalWalkway010_2K-PNG_Color.png` | CC0 1.0, <https://docs.ambientcg.com/license/> |

## Puzzle 3: mancha de sangre

Descargada el 2026-12-10 de OpenGameArt: [Blood Splatter](https://opengameart.org/content/blood-splatter), de ExileGL, licencia **CC0** (indicada en la página del recurso). No se incorpora ningún recurso de otro videojuego.

| Uso | Archivo | SHA-256 |
|---|---|---|
| Original descargado (`blood_0.png`, 1600×1200, no se versiona) | n/a | `2f625d3ce46c723c54f3a78a94cd54aef808ef2480b470dd70bf7b6fdbb42c14` |
| Mancha del puzzle 3 (recorte central 800×800 a 512×512, bordes difuminados con máscara radial y charco central añadido; modificado) | `assets/textures/puzzle3/blood_stain.png` | `c25c277b95f921e168bab8e8588050ce27324f2c299bbc9ab6344dba112f8d46` |

## Materiales de escenario añadidos

Descargados el 2026-12-03 de las páginas oficiales indicadas. Poly Haven publica sus recursos bajo CC0; ambientCG publica sus recursos bajo CC0 1.0. Los mapas `NormalGL` del ladrillo, yeso y techo están activos. Se conservan mapas normales ambientCG y maple como recursos de referencia, pero los MTL y el GLB actuales solo consumen color; no se ha añadido soporte normal nuevo a esos formatos. Las texturas de superficies extensas son 1K (1024×1024); los albedos de mobiliario se reducen a 512×512 con `sips`.

| Recurso y uso | Archivos | SHA-256 |
|---|---|---|
| Poly Haven [Brick Wall 08](https://polyhaven.com/a/brick_wall_08), paredes principales | `brick_wall_08_diff_1k.jpg`; `brick_wall_08_nor_gl_1k.jpg` | `e20bb6a284e612c4b3fd67e501fb1578705de3559872434e98be832c42671b85`; `d35e7be27c840ba20d68d10276a5954190ec5a3b2d8c8fd6672a6f7c6386e1df` |
| Poly Haven [Dark Brick Wall](https://polyhaven.com/a/dark_brick_wall), laberinto | `dark_brick_wall_diff_1k.jpg`; `dark_brick_wall_nor_gl_1k.jpg` | `5ec2718d497fadae9492d0b6977a1de3f0867c9ccbf65a835f9bbe48d632a228`; `89b4b43655f87ca41734021986ff6261b41e624108eeb17ac24ea67593cb5858` |
| Poly Haven [Plywood](https://polyhaven.com/a/plywood), mesas Kenney | `plywood_diff_1k.jpg` (fuente); `plywood_diff_512.jpg` (usado) | `800905650fc6cab2fe7c77c41851f8ea89669f1287ad5ce67c48f435654c0af8`; `a3877670472ac12db7e5977acca43191eb8bde3ca3fb02e3adddee55ebf7650e` |
| Poly Haven [Wood Table Worn](https://polyhaven.com/a/wood_table_worn), tableros de bancos genéricos del laboratorio | `wood_table_worn_diff_1k.jpg` (fuente); `wood_table_worn_diff_512.jpg` (usado) | `092ab3465a6a24b24d092ea86865f332c3bd239b8eb2fd664b70357082031a3f`; `d9e1a4d1d26231fe805aa6ea8c28daa0234d6d5b99c6630dd9ebea2d831eff82` |
| ambientCG [PaintedMetal014](https://ambientcg.com/view?id=PaintedMetal014), hoja y marco de puertas GLB | `PaintedMetal014_1K-JPG_Color.jpg`; `PaintedMetal014_1K-JPG_NormalGL.jpg` | `6c1ef230f57713d88ebd078301d04862319e661fe496d24e00e26992c95be3eb`; `9879e2ac22ed27df053a577a7c89ec079c007b9f39f87c7a193853155686b258` |
| ambientCG [Metal050C](https://ambientcg.com/view?id=Metal050C), patas de mesa, tiradores y caras metálicas seleccionadas de bancos/armarios | `Metal050C_1K-JPG_Color.jpg` (fuente/puerta); `Metal050C_512_Color.jpg` (usado en muebles); `Metal050C_1K-JPG_NormalGL.jpg` (archivado) | `6f5bd1993f5d8f2183921f5775c64f6ef16f9aa728d235dc4f3fb99780d9cf77`; `14db7f150bbcfaf8f770ee13a44a07ab5514ec4350c88f5222e187c8116c957e`; `7b104c449eb733382792dbd69fdad066e6a80e20c66c1d78b1407478d7cd35ed` |
| Poly Haven [White Plaster 02](https://polyhaven.com/a/white_plaster_02), paños perimetrales del aula inicial | `white_plaster_02_diff_1k.jpg`; `white_plaster_02_nor_gl_1k.jpg` | `a1ebbe091bd1ae93d2abd5de8d69f9003a8d0ee6532bcf9a87c2492c97051f23`; `eb572ca3630d5bfde72e2601b1f02412da23ca005cd19384dced8690be4cb783` |
| ambientCG [OfficeCeiling001](https://ambientcg.com/view?id=OfficeCeiling001), techo de placas acústicas | `OfficeCeiling001_1K-JPG_Color.jpg`; `OfficeCeiling001_1K-JPG_NormalGL.jpg` | `1a34c9db312a12c49365875630136e421d77e729f275ef93529ad20c0b336208`; `d9d337c9bf76b844c8e5f7839cac1dcc2b2f6eccec4cc1efe36d43f9e239b70c` |
| Poly Haven [White Maple Veneer](https://polyhaven.com/a/white_maple_veneer), mobiliario y hojas de puertas | `white_maple_veneer_diff_1k.jpg`; `white_maple_veneer_diff_512.jpg` (usado); `white_maple_veneer_nor_gl_1k.jpg` (archivado) | `0cdcb6d726ca7e6039ab0eeb2b1828a0ef188b43c2370972cf6eebeaff76aaa0`; `5421242e124c1013987d35e6737ce1d8a02a62d6426cc3acc0f27048dfa0907e`; `fb63ac49ab9a8f1e650a7886e570bfb46a1970d73b9a943c29015f3f111078fc` |
| ambientCG [Metal030](https://ambientcg.com/view?id=Metal030), acabado pintado de marcos industriales del GLB | `Metal030_1K-JPG_Color.jpg`; `Metal030_1K-JPG_NormalGL.jpg` (archivado) | `f909ca1206b256d73d84023393ae5b45e308fb60fb904afb54942ddd1a9f1f46`; `5b805d1b20afd0bf0d0d8e380f738caa8b42bcfbf25b739c457226cd7e82576f` |
| ambientCG [Metal050A](https://ambientcg.com/view?id=Metal050A), marcos de ventana, manillas y piezas metálicas | `Metal050A_1K-JPG_Color.jpg`; `Metal050A_512_Color.jpg` (usado); `Metal050A_1K-JPG_NormalGL.jpg` (archivado) | `1cc4a35b2d577a8d62713d4c3b1bd0206d0cb751fb4c97afd5abc3b2ac58c01b`; `d011ada078897f90fe55b3c8f35e17873d9a4665142b490ed20a70d7bffdea91`; `86dbdc9e09876f9284f64660267bc2a44d8220636fe4e3ecbd3e6109a4b2f278` |

Páginas de licencia: [Poly Haven](https://polyhaven.com/license) y [ambientCG](https://docs.ambientcg.com/license/). Esta procedencia cubre únicamente los mapas listados; no resuelve los derechos previamente desconocidos de los modelos de `models/escape_pack/lab/` ni de `animations/*.glb`.

## Origen documentado en el repositorio, sin comparación de ficheros

La licencia es la que muestra la página del publicador; **no se ha comprobado que cada fichero salga de ese paquete**.

| Assets | Evidencia del origen | Licencia en la página del publicador |
|---|---|---|
| Linterna y llave | `3dexter_horror_player_item_pack.txt` (3Dexter3D, aportado por el equipo) | CC0 1.0, <https://3dexter.itch.io/retrohorrorkit> |
| `escape_pack/kenney/` | Cada fichero dice "Created by Kenney (www.kenney.nl)". Los nombres corresponden a su mobiliario (se supone Furniture Kit) | CC0, <https://kenney.nl/assets/furniture-kit> |
| `escape_pack/scifi/` | `tools/instalar_assets_laboratorio_escapeuab.py` los extrae de "Modular SciFi MegaKit[Standard].zip" de Quaternius | CC0, <https://quaternius.com/packs/modularscifimegakit.html> |

## Recursos originales del laboratorio

Los seis OBJ y el MTL de `models/escape_pack/lab_original/` se han creado expresamente
para EscapeTheUAB en esta revisión: banco modular, bandeja de reactivos, placa
calefactora, analizador digital, kit de protección y gradilla de muestras.
Son geometrías originales generadas proceduralmente con colores de material,
sin mallas ni texturas extraídas de otros juegos.

## Acabados originales de puertas

`animations/Puerta_laboratorio_original.glb`, `Puerta_pasillo_original.glb` y
`Puerta_servicio_original.glb` reutilizan exclusivamente la geometría, los
nodos y la animación del rig de puertas aportado por el equipo
(`Puerta_Lab.glb`). Las tres texturas de cada variante son originales,
sintetizadas por `tools/generate_original_doors.py`; no se reutilizan
imágenes de la puerta base ni recursos procedentes de otros videojuegos.
La atribución y derechos del rig de origen siguen siendo los del equipo
(ver entrada de animaciones más abajo).

## Derechos de distribución desconocidos

Sin autor, origen o licencia comprobables. **No publicar ni distribuir sin resolverlos.** No se les atribuye nada.

| Assets | Lo único que se sabe |
|---|---|
| Antiguos `audio/hirity/appear/rickroll.ogg` y `anotopat.ogg` | Retirados del árbol de trabajo de la integración de Hiro; su procedencia histórica consta abajo y en Git |
| Resto de `audio/hirity/` | Sin autor en los metadatos. Preguntar al equipo quién los grabó |
| `audio/hirity/AudiosNuevosHirity/` y sus OGG de `dialogue/` | 64 tomas WAV aportadas por Hiro para el proyecto; los OGG son conversiones de esas tomas. El archivo WAV se conserva en Git y se excluye del APK |
| `audio/music/loop-01..03.ogg` | Aportados por Hiro (commit `1db0026`) como música inicial, de bucle y final. Sin autor, origen ni licencia anotados |
| `audio/sfx/knock_table_58.ogg`, `audio/sfx/whistle_60.ogg`, `audio/hirity/damage/damegehiritylong.ogg` | Conversiones de las tomas 58, 60 y 57 de Hiro; mismo origen que las demás tomas, sin autoría ni licencia anotadas |
| `audio/sfx/door open level fix.wav`, `door close level fix.wav`, `clink eq actually fix maybe.wav`, `clonk eq fix.wav` | Aportados por Hiro (commit `1db0026`) para puertas y recogida de recipientes. Sin autor, origen ni licencia anotados |
| `models/escape_pack/lab/` (67 ficheros) | Los OBJ llevan la cabecera de la biblioteca `trimesh`, que no indica autor |
| `models/escape_pack/extended/` y `models/escape_pack/variants/` | Los 79 registros `origen.json` presentes en el checkpoint `284cf8c` identificaban su procedencia como una exportación de CHERNOZEM. El commit `b5b8de6` eliminó esos registros; no consta licencia de redistribución ni una atribución de autor comprobada. No se añaden nuevos recursos de este origen en la revisión de transformaciones. |
| `models/escape_pack/arquitectura/industrial_*.png` | Entraron en los commits de assets del equipo, sin fuente anotada |
| `models/Marc/` y resto de `models/` (incluidos Hiriti, Phone, puzles, `imatges/`, `.blend`) | Aportados por miembros del equipo o por la base de la asignatura, sin declaración de autoría |
| `animations/*.glb` | Exportados con Blender; el fichero no declara autor ni licencia |
| `textures/` (skybox, fondo del menú), `ui/hand.png` | Sin fuente anotada (`ui/ds4_front.png` tiene su sección propia arriba) |
| `archive/legacy/vgi-samples/` (no se distribuye con el juego) | Modelos y texturas de la base VGI, de terceros |

## `rickroll.ogg`

La integración de las tomas de Hiro retira este archivo del runtime y del APK. Las notas siguientes documentan el archivo histórico, no una autorización de distribución.

- Añadido por Francois0405 en `d2e55e8` (2026-11-24); antes existió como `rickroll.opus` desde `d594df3`.
- 2,1 s, Vorbis estéreo 48 kHz. Metadato: "Trimmed by HappyScribe · https://www.happyscribe.com", es decir, un
  recorte hecho con una herramienta en línea. Ningún metadato identifica la obra ni su licencia.
- El nombre alude al meme "rickroll", asociado a la canción comercial *Never Gonna Give You Up* de Rick Astley.
  **El contenido no se ha escuchado ni identificado**; si es esa grabación, no hay derecho a distribuirla.
- El juego lo usa: Hirity elige al azar cualquier `.ogg` de `appear/`. No se ha cambiado. Recomendación: que el
  equipo lo escuche y, antes de publicar, lo sustituya o lo borre (basta quitar el fichero; el código no lo nombra).

## Fuente y foto del inventario (mensajes de puerta y llave)

Añadido el 2026-12-11. Solo se usan en los textos flotantes, los mensajes de esquina y el inventario; el resto del juego conserva la fuente de ImGui.

| Recurso | Origen | Licencia |
|---|---|---|
| `assets/fonts/PixelifySans.ttf` | **Pixelify Sans** (Stefie Justprince), <https://github.com/google/fonts/tree/main/ofl/pixelifysans>, fichero `PixelifySans[wght].ttf` renombrado; SHA-256 `9ba86cd010a4de309d263ceff8e8044092c9db7efda869620cb9ff1c4389e8a5`. Cubre tildes, `ñ`, `¡` y `¿`. | SIL Open Font License 1.1; texto en `assets/fonts/PixelifySans-OFL.txt` (copyright: The Pixelify Sans Project Authors, <https://github.com/eifetx/Pixelify-Sans>). La licencia no declara nombre reservado. |
| `assets/ui/key_topdown.png` | Render cenital generado por `tools/generate_key_icon.py` a partir de `models/items/3dexter/key.obj` y `key.png` (3Dexter3D). | CC0 1.0 (igual que el modelo, ver arriba). |

Pixel Operator (CC0), la primera opción, no se pudo descargar: su web responde con un desafío de Cloudflare y no se ha evitado. No se usa ninguna fuente de otros videojuegos.

## Logo UAB del aula (`models/uab_logo_danado.*`, `textures/logo/uab_logo_desgastado.png`)

Generado con `tools/uab_logo/generate.py` a partir de `tools/uab_logo/uab_logo.obj`, el modelo 3D de las siglas
que aportó Carlos el 14 de diciembre de 2026 (junto a un `uab_original.svg`). Las roturas y la textura son
propias. Las siglas y el logotipo son marca de la Universitat Autònoma de Barcelona; no se ha comprobado el
permiso de uso ni de distribución. Esto es un registro de procedencia, no una licencia.

## Cápsula del espécimen (`models/capsula_especimen.*`)

Geometría propia generada con `tools/specimen_capsule/generate.py`, sin texturas ni recursos externos. El
espécimen que contiene es `models/Marc/troll2.obj`, ya presente en el repositorio; su procedencia no queda
registrada aquí.
