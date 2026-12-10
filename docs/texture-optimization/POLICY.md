# Política de optimización de texturas

Fichero: `tools/texture_policy.json` (versión 2). Principio: **denegar por defecto**. Una textura solo se reduce si
está clasificada de forma positiva como segura; todo lo demás queda intacto y se lista con su motivo en
[manifest.json](manifest.json) (`decision`: `reduce`, `keep`, `protected`, `skipped`).

> **Perfiles (versión 2):** los valores de primer nivel del JSON son el perfil `conservative`; `profiles.ps1` y
> `profiles.off` sobrescriben claves (`reference_texel_density_px_per_m`, `targets`, `cap_target`,
> `accept_runtime_loaded`, `enabled`). Las cifras de más abajo describen `conservative`; `ps1` en
> [PS1_EVALUATION.md](PS1_EVALUATION.md). Rutas elegibles añadidas: `models/Marc/textures/pinetree_albedo.tga.png` y
> `safe_*.png`.

## Qué se carga realmente (base del inventario)

Se leyó el código, no se supuso:

| Origen | Cargador | Notas |
|---|---|---|
| `material.texture` / `normalTexture` en el JSON de escena | `materialTexture()` -> `loadIMA_SOIL` (escritorio), `LoadTexture` (Quest) | Resuelto relativo al JSON. |
| `map_Kd` de MTL | `AcquireObjTexture` (escritorio), `LoadTexture` (Quest) | **Solo `map_Kd`**. `map_Bump`, `map_Ks`... no los lee ningún cargador. |
| Imagen base de GLB | `SOIL_load_OGL_texture_from_memory` (escritorio), `LoadGlbTexture` (Quest) | Solo `baseColorTexture`. |
| `ui/hand.png`, skybox `textures/skybox/*.png` | rutas fijas en `src/` | Solo escritorio. |

Escritorio sube todo como RGBA8 con `glGenerateMipmap`, sin formato de color sRGB; Quest sube albedo como
`GL_SRGB8_ALPHA8`, normales como `GL_RGBA8`, y reduce a 2048 px el lado mayor (`kMaxTextureSize`, filtro de caja).
WebP no lo decodifica ninguno de los dos.

## Tamaño visible estimado (cuando se puede derivar)

- Con material de escena (`material` en el JSON) el shader de escritorio proyecta las UV en coordenadas de mundo con
  `tileSize` metros por baldosa (`phong_shdrML.vert`, `uWorldTiling`), también para el `map_Kd` del modelo. Quest solo
  lo hace si hay `texture` de escena. Se toma el peor caso de ambos.
- Sin material de escena se calcula, por triángulo con UV válidas, el mayor valor singular del jacobiano
  UV -> mundo (metros de mundo por unidad UV), con la escala de la instancia. Rotación no influye. Se acumula el máximo
  sobre todas las instancias de todas las escenas. Si menos de la mitad del área tiene UV válidas, o el modelo no se
  instancia en ninguna escena, o la imagen es de GLB, el tamaño es **desconocido**.
- Densidad de referencia: `reference_texel_density_px_per_m = 512`. Razón: a 1080p con 70° de FOV vertical hay unos
  770 px/m a 1 m de distancia; a 1,5 m son ~514 px/m. Por debajo de ese valor la textura se ve ampliada (borrosa)
  a distancias normales. Es una elección de ingeniería, no una medida de percepción; se puede cambiar en el JSON.
- Píxeles pedidos = ceil(metros por UV × 512). Objetivo = el menor de {256, 512, 1024} que lo cubra; si pide más de
  1024 se admite hasta `cap_target = 2048` (paridad con Quest). Nunca se amplía.

## Reglas, en orden (la primera que se cumple decide)

1. Imagen embebida en GLB: **protegida** (el contenedor no se reescribe en esta fase).
2. **Protegida por ruta:** `models/hirity/**` (rostros de Hirity), `models/imatges/**` (fotos, pistas, puzzles),
   `ui/**` y `fonde-menu.png`, `textures/skybox/**` (seis caras iguales; sin medida de visibilidad), `animations/**`.
3. **Protegida por nombre** (palabra completa en el nombre del fichero o su carpeta): document, paper, note, label,
   sign, cartel, poster, readme, text, logo, screen, monitor, keycard, card, plate, map, clue, pista, puzzle/puzle,
   pieza, cuadro, pizarra, tauler, board, phone, server, decal, hirity, face, uab... Falsos positivos posibles y
   aceptados (más protección, no menos).
4. Carga no confirmada en runtime: `skipped` (sin referencias, solo `map_Bump`..., `.webp`, u OBJ sin instancia en
   ninguna escena = "posible"). Se evalúa **después** de la protección, para que lo protegido se vea como protegido.
5. **Protegida por modo:** solo RGB, RGBA, L y LA (paleta `P`, 16 bits, etc. se dejan).
6. **Protegida por rol:** solo texturas con un único rol `albedo` o `normal`; roles mixtos o desconocidos se dejan.
7. **Protegida por ubicación:** solo `textures/materials/**` y `models/escape_pack/**` son elegibles. El resto
   (Marc, escoba, items, `models/*.png`) no se puede clasificar con seguridad.
8. Lado mayor < 512: no se considera.
9. Tamaño derivado: se reduce al objetivo calculado si es menor que el lado actual. Tamaño desconocido: solo el tope 2048.

`visual_risk` en el manifiesto: `alto` si el objetivo queda por debajo de los píxeles pedidos, `desconocido` si solo se
aplicó el tope por paridad con Quest, `bajo` en el resto.

## Cómo se remuestrea

- Mismo nombre, extensión y ruta relativa que el original (los JSON y MTL son contrato).
- Se conserva la relación de aspecto (`round(lado * objetivo / lado_mayor)`).
- Albedo: conversión sRGB -> luz lineal, Lanczos en coma flotante, vuelta a sRGB. Con alfa real, el color se
  premultiplica por el alfa antes de remuestrear y se divide después.
- Normales: los canales se pasan a [-1, 1], Lanczos, **renormalización del vector**, codificación a 8 bits.
- JPEG: calidad 95, submuestreo 4:4:4, huffman optimizado, sin progresivo. PNG: compresión 9. Sin metadatos
  (los cargadores no leen EXIF ni ICC; no se aplica orientación EXIF).
- Los JPEG se recomprimen: hay una pequeña pérdida de generación. Si se quiere evitarla, reducir solo PNG.
- No se reescribe nunca nada en `assets/`.

## Qué queda protegido hoy (87 entradas)

| Grupo | Nº | Motivo |
|---|---:|---|
| Imágenes embebidas en GLB | 12 | contenedor no reescrito |
| `models/hirity/**` | 14 | rostros |
| `models/imatges/**` | 23 | fotos / pistas / puzzles |
| `textures/skybox/**` (18), `ui/**` y `fonde-menu.png` | 20 | skybox / interfaz |
| Por nombre: `document_01`, `SIGN_KOPACKI_DOM`, `botanical_reference_plate`, `machine_hot_plate`, `T_Decals`, `Phone*` (3), `server`, `Green KeyCard` | 10 | posible texto, rótulo, foto |
| Fuera de rutas elegibles (`models/Marc/**`, `escoba_textures`, `items/3dexter`) | 7 | no clasificable |
| Rol mixto (`Image_0.006`) | 1 | no clasificable |

(Incluye texturas de carga solo "posible" o sin referencias que además coinciden con una regla de protección.)

El motivo exacto de cada entrada está en `manifest.json`.

## Límites conocidos

- No hay clasificación visual automática de "texto legible"; se usan rutas y nombres. Antes de ampliar las rutas
  elegibles, una persona debe abrir las imágenes (clasificación por inspección del original, no validación visual).
- El tamaño visible ignora la distancia real de juego, el LOD y la UV de modelos sin instancia en escena.
- No se deduplican ficheros: las rutas son contrato.
