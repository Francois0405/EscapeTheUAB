# Evaluación del perfil `ps1` (1024 donde es seguro)

Estado: **medición objetiva, sin aprobación visual**. El perfil por defecto sigue siendo `conservative`; el propietario
decide si pasa a `ps1`. Todo es del cliente: no toca Bullet, ENet ni la autoridad del host.

## Perfiles

| Perfil | Densidad de referencia | Objetivos | Tope | Carga aceptada | Para qué |
|---|---:|---|---:|---|---|
| `conservative` (defecto, aprobado) | 512 px/m | 256, 512, 1024 | 2048 | solo confirmada (`si`) | 4096 a 2048 (pared, techo, suelo) y poco más |
| `ps1` (opcional, sin aprobar) | 192 px/m | 128, 256, 512, 1024 | 1024 | `si` y `posible` | aspecto PSX Classic: 360 p internos, filtro nearest |
| `off` | n/a | n/a | n/a | n/a | no reduce nada; devuelve la copia de ejecución a los originales |

Por qué 192 px/m en `ps1`: con 360 p internos y 60 grados de FOV vertical la pantalla muestra 312 px/m a 1 m,
156 px/m a 2 m y 78 px/m a 4 m (480 p: 416, 208 y 104). 192 px/m corresponde a ~1,6 m a 360 p. Más cerca, el texel
es mayor que un píxel de pantalla y con `nearestTextures` se ve en bloques (es el aspecto PS1 buscado, pero hay que
mirarlo). El FOV de 60 grados es el de `src/app/ui/UiFrame.cpp`; el de la cámara de juego **no se verificó**.

## Números (estimación RGBA8 + mips, sin medir en GPU; los totales solo cuentan carga confirmada)

| Perfil | Reducidas (escena principal / confirmadas) | VRAM escena principal antes -> después | Disco escena principal antes -> después |
|---|---|---|---|
| `conservative` | 4 / 5 | 484,5 -> 348,5 MB (-136,0) | 40,3 -> 27,0 MB |
| `ps1` | 12 / 13 (+4 `posible` no contadas) | 484,5 -> 249,5 MB (-235,0) | 40,3 -> 20,6 MB |

Las 4 texturas `posible` (OBJ sin instancia en escena, tamaño visible desconocido, solo se aplica el tope 1024) son
`suelo_laboratorio.jpg` (4096 a 1024), `metal_walkway010_color.png`, `pineTree_albedo.tga.png` y `Safe_BaseColor.png`
(2048 a 1024). Si se cargaran, `suelo_laboratorio.jpg` por sí sola ahorraría ~84 MB de VRAM estimada.

## Medidas de calidad (ps1 frente a conservative, que es la referencia de 2048)

Generadas con `python -I tools/texture_compare.py` a `build/texture-compare/metrics.md` (carpeta ignorada por el
control de versiones; se regenera en ~30 s). PSNR/SSIM sobre luminancia con el 1024 ampliado a 2048 (bicúbica);
`HF ratio` = energía de alta frecuencia (media del laplaciano) conservada.

| Textura | conservative | ps1 | PSNR (dB) | SSIM | HF ratio | texel px/m (cons / ps1) |
|---|---|---|---:|---:|---:|---|
| `arquitectura/pared.jpg` | 2048 | 1024 | 43,2 | 0,971 | 0,49 | 146 / 73 |
| `arquitectura/techo.jpg` | 2048 | 1024 | 37,4 | 0,893 | 0,37 | 146 / 73 |
| `arquitectura/suelo.jpg` | 2048 | 1024 | 29,9 | 0,844 | 0,38 | 146 / 73 |
| `arquitectura/suelo_laboratorio.jpg` | 4096 (sin reducir) | 1024 | 30,7 | 0,690 | 0,16 | n/d |
| `scifi/T_Trim_01/02/03` | 2048 | 1024 | 32,9 / 33,5 / 56,0 | 0,955 / 0,962 / 0,997 | 0,50 / 0,45 / 0,55 | n/d, 635 / 318, 406 / 203 |
| `materials/dark_brick_wall_diff_1k` | 512 | 256 | 29,2 | 0,871 | 0,43 | 512 / 256 |
| `materials/brick_wall_08`, `white_plaster_02` (diff y nor) | 1024 | 512 | 25,5 a 35,4 | 0,72 a 0,86 | 0,24 a 0,30 | 270-540 / 213-269 |

Lectura: pared/techo/suelo (14 m por unidad UV en el peor caso) quedan en 73 px/m con 1024, por debajo de los 78 px/m
de pantalla a 4 m y de los 156 px/m a 2 m: a partir de ~4 m el 1024 ya no pierde nada frente a la pantalla a 360 p, pero
de cerca (1-2 m) el texel se ve más grande que un píxel. Con 2048 (146 px/m) casi iguala la pantalla a 2 m. El suelo y
el techo pierden más detalle (SSIM 0,84 / 0,89) que la pared (0,97). PSNR/SSIM de mapas de normales (luminancia de un
vector codificado) son indicativos, no perceptuales.

## Qué debe mirar el propietario (solo una persona puede aprobarlo)

Paneles en `build/texture-compare/` (original | conservative | ps1, vista completa arriba y dos recortes de 256 px del
original ampliados con nearest abajo):

1. `models__escape_pack__arquitectura__pared.jpg_compare.png`, `..._techo.jpg_compare.png`, `..._suelo.jpg_compare.png`:
   los tres de riesgo alto. Decidir si 1024 es aceptable a 1-2 m de distancia, con el preset PSX Classic en el juego.
2. `..._suelo_laboratorio.jpg_compare.png` (solo si esa textura llega a cargarse).
3. `models__escape_pack__scifi__textures__T_Trim_0{1,2,3}_*_compare.png` (molduras, 2048 a 1024; la 01 sin tamaño visible conocido).
4. `textures__materials__dark_brick_wall_*`, `brick_wall_08_*`, `white_plaster_02_*`: ladrillo y yeso, incluidos los mapas
   de normales (1024 a 512 o 256).
5. `..._industrial_floor.png_compare.png`, `metal_walkway010_color`, `pineTree_albedo`, `Safe_BaseColor` (de las `posible`).

Después, en el juego (no hecho aquí): capturas con `ENTORNVGI_RETRO_CAPTURE` en `conservative` frente a `ps1`.
