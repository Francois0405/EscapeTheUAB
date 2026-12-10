# Evaluación de formatos comprimidos (KTX2/Basis, ASTC, BC7/DXT)

Evaluación a partir del código, la documentación del repositorio y conocimiento general. **No se instaló ni
descargó nada** y no se ejecutó nada en GPU. En esta máquina no hay en el PATH `toktx`, `astcenc`, `basisu`, `ktx`,
`texconv` ni `compressonatorcli`.

## Qué hace hoy el código (verificado leyendo `src/`)

- **Escritorio:** SOIL2 (que lleva stb_image) decodifica a RGBA8 en CPU (`SOIL_load_image(..., SOIL_LOAD_RGBA)` en
  `loadIMA_SOIL`, `AcquireObjTexture`, `GlbDrawing.cpp`). Se sube con `glTexImage2D(GL_RGBA)` y `glGenerateMipmap`.
  El skybox se sube como RGB sin mips. SOIL2 sabe leer DDS/PVR comprimidos, pero esas rutas no se usan.
- **Quest:** `stbi_load` (`QuestSceneRenderer.cpp`), reduce a 2048 px, sube `GL_SRGB8_ALPHA8` (albedo) o `GL_RGBA8`
  (normales) y genera mips. Decodificación en hasta varios hilos.
- **No existe** ningún soporte de KTX/KTX2/Basis/ASTC/ETC2/BC en el repositorio (búsqueda en `src/`, `android/`,
  `vcpkg.json`, `third_party/`). Los shaders no se tocan (reservados a otra persona); los formatos con 2 canales
  (BC5/ASTC LA) exigirían reconstruir Z en el shader, así que quedan fuera.
- Evidencia de coste: `docs/quest/VALIDATION.md` registra 3653 ms de 4559 ms de carga en decodificación stb con
  310,6 MB de texturas; tras decodificación paralela y tope 2048, 183 MB y carga total 793 ms. La decodificación en
  CPU, no la subida GPU, es el coste de arranque.

## Soporte de formatos por plataforma

| Formato | Windows (GL 4.x, GPUs de escritorio) | macOS (GL 4.1 core) | Quest 3 (GLES 3.2) |
|---|---|---|---|
| RGBA8 sin comprimir | sí (actual) | sí (actual) | sí (actual) |
| BC1-BC3 / DXT (S3TC) | sí (extensión muy extendida) | sí, normalmente (`EXT_texture_compression_s3tc`; no verificado en esta máquina) | **no** |
| BC7 (BPTC) | sí (núcleo desde GL 4.2) | **no verificado**: BPTC es núcleo en GL 4.2 y macOS se queda en 4.1; depende de que el driver exponga `ARB_texture_compression_bptc` | **no** |
| ETC2/EAC | sí en GL 4.3+, opcional por hardware | no | sí (núcleo GLES 3.0) |
| ASTC LDR | no en general (solo algunas iGPU) | **no** (Apple no lo expone en GL) | **sí** (núcleo GLES 3.2; extensión KHR en 3.0/3.1; Adreno 740) |
| KTX2 contenedor | lector propio o libktx | idem | idem |

Lo que no pude verificar sin hardware: las cadenas de extensiones reales de cada equipo (`glGetStringi`), el
rendimiento de muestreo ASTC en Adreno 740, y BC7 en macOS.

## Tamaños (por píxel, sin mips; con mips ×1,33)

| Formato | bits/px | vs RGBA8 |
|---|---:|---:|
| RGBA8 | 32 | 1× |
| BC7 / ASTC 4×4 | 8 | 4× menos |
| BC1 | 4 | 8× menos (sin alfa fiable) |
| ASTC 6×6 | 3,56 | ~9× menos |
| ASTC 8×8 | 2 | 16× menos |

Con la política actual la VRAM estimada de escritorio es ~539 MB (todo lo cargable). Con BC7 en todo sería
~135 MB; en una escena de aula pequeña esto no es prioritario en escritorio. En Quest (memoria compartida, ancho
de banda y tiempo de carga críticos) sí.

## Recomendación

1. **Ahora (hecho aquí):** topes de resolución. Es la mejora de menor riesgo y no necesita cargador nuevo.
2. **Siguiente, solo Quest:** texturas **ASTC 6×6 (albedo, `SRGB8_ALPHA8_ASTC_6x6`) y ASTC 4×4 (normales y cualquier cosa
   con detalle fino)** precomprimidas offline con cadena de mips, en contenedor **KTX2 sin supercompresión**
   (carga directa con `glCompressedTexImage2D`, sin transcodificar; ahorra la decodificación stb que domina la carga).
   Es el mayor beneficio medible: ~9× menos VRAM, desaparece el coste de decodificar JPEG/PNG de 2048², y el cargador
   nuevo es un parser de cabecera KTX2 de unas 150 líneas, sin dependencias.
3. **Escritorio:** dejar RGBA8 + stb. Si se quisiera comprimir, BC7 solo en Windows y con detección de
   extensión; macOS cae a RGBA8 (o BC3 si `S3TC` está). No compensa duplicar el pipeline hasta que se mida un problema
   de VRAM o de carga en escritorio.
4. **Basis Universal (UASTC -> ASTC/BC7/RGBA8 en carga)** da un único fichero para todas las plataformas, pero añade el
   transcodificador (C++, ~varios cientos de KB de fuente) a escritorio y a Android, y trabajo en cada CMake. Es la
   alternativa de segundo paso si se quiere un único activo; no es necesaria para el primer objetivo (Quest).

Coste en disco: un ASTC en KTX2 sin supercompresión pesa más que el JPEG que sustituye (p. ej. 2048² en ASTC 6×6
son ~2 MB con mips frente a ~1 MB de un JPEG), así que **el APK crece** aunque la VRAM y el tiempo de carga bajen.

Reglas de seguridad para cualquier formato comprimido: nunca para fotos/pistas/texto/UI/rostros sin revisión;
albedo en variante sRGB (como hoy en Quest) y normales en variante lineal; ficheros hermanos
`<nombre>.<ext>.ktx2` junto al original para no cambiar rutas de JSON/MTL, con **caída al original** si falta la
extensión o el fichero; el bundle Quest debe seguir indexado por hash.

## Plan mínimo (sin implementar; cada puerta necesita decisión del propietario)

1. Instalar (con permiso) `astcenc` y `toktx` en una máquina de compilación; elegir 6 texturas representativas.
2. Generar `.ktx2` ASTC de esas 6, empaquetarlas como overlay Quest (el mecanismo `--texture-overlay` ya sirve para
   ficheros de superposición, habría que ampliar las extensiones permitidas).
3. Añadir en `QuestSceneRenderer.cpp` (otra persona está en ese fichero hoy) una rama: si existe `<ruta>.ktx2` y el
   visor expone ASTC, subir con `glCompressedTexImage2D`; si no, ruta actual.
4. Medir en el visor con las líneas de log existentes (`Quest GLES texture ready`, carga total, MB de texturas) y
   comparar capturas a mano. Solo entonces ampliar a la escena completa.
