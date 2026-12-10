# Cache compartida de texturas de GPU (escritorio)

Rama `feat/gpu-texture-cache`. Resuelve el hallazgo "duplicados exactos" de [README.md](README.md) e
[INTEGRATION.md](INTEGRATION.md): los cargadores cacheaban por **ruta**, de modo que dos ficheros con los mismos bytes
se subían dos veces a la GPU.

Estado: **implementado, compilado (Windows Release) y probado automáticamente (lógica sin GL)**. **No ejecutado en el
juego, no validado a ojo, no medido en GPU.** Quest no se toca (ver "Límites").

## Diseño

| Pieza | Fichero | Contenido |
|---|---|---|
| Lógica pura, sin GL ni SOIL | `src/rendering/TextureCacheKey.h` | `TextureKey`, hash de contenido de 128 bits, `FileHashMemo`, `TextureRegistry` con recuento. Solo biblioteca estándar: se puede reutilizar en el cargador de Quest. |
| Capa GL | `src/rendering/GpuTextureCache.{h,cpp}` | Crea/borra los objetos GL con SOIL; mantiene el registro único del proceso. |
| Cargadores conectados | `src/app/render/MaterialTextures.cpp`, `src/scene/objLoader.cpp`, `src/rendering/GlbDrawing.cpp` | Piden la textura a la cache en vez de subirla. |
| Liberación | `src/scene/SceneRuntime.cpp` (recarga de escena), `src/app/Shutdown.cpp` (cierre) | `Release` por referencia y `DeleteAll` al cerrar el contexto. |

Flujo de una petición: normalizar ruta -> `FileHashMemo` (hash del contenido; no se relee el fichero mientras no cambien
tamaño y fecha) -> construir la clave -> `TextureRegistry::Acquire`. Si existe, se suma una referencia y se devuelve el
mismo nombre GL. Si no, se sube con **el mismo cargador de siempre** (`loadIMA_SOIL` o `SOIL_load_OGL_texture*`, con las
mismas banderas) y se registra. `Release` resta una referencia y solo borra el objeto GL (`glDeleteTextures`) cuando la
cuenta llega a 0; un identificador que la cache no conoce se ignora, nunca se borra una textura ajena.

### Clave (`TextureKey`)

Contenido (hash lo+hi de 128 bits **y** tamaño en bytes) + todo lo que hace dos subidas intercambiables:
cargador, espacio de color (lineal/sRGB), formato interno, canales (nativos/RGBA forzado), inversión Y, mipmaps,
wrap S/T, min/mag filter, anisotropía, `nearest` retro, grupo de muestreo y banderas SOIL restantes. Se hashea el
**fichero codificado**, no los píxeles: a igualdad de bytes y banderas, SOIL decodifica igual, y así un acierto no
decodifica nada. Dos imágenes con píxeles iguales pero PNG distintos no se unifican (conservador).

El hash no es criptográfico (dos carriles de 64 bits + longitud): protege de coincidencias accidentales, no de un
adversario.

### Qué se comparte y qué no (a propósito)

| Se comparte | No se comparte |
|---|---|
| Texturas de material del entorno (`loadIMA_SOIL`: RGBA, mips, REPEAT) con los mismos bytes, aunque vengan de rutas distintas. Incluye las que carga el editor (`editorTexture`). | Material (`loadIMA_SOIL`) con OBJ/MTL con GLB: cargador y banderas distintos (el OBJ invierte Y; el GLB no, etc.). Aunque los bytes coincidan, son objetos distintos. |
| Texturas de OBJ/MTL (`SOIL_load_OGL_texture`, MIPMAPS, DDS_LOAD_DIRECT, INVERT_Y) con los mismos bytes. | Cualquier petición con otro formato/espacio de color/wrap/filtro/anisotropía/banderas (la clave es distinta; hay prueba para cada dimensión). |
| Imágenes incrustadas en GLB (`SOIL_load_OGL_texture_from_memory`), incluidas las de primitivas distintas del mismo modelo (antes: una por primitiva). | Textura elegida con el diálogo de archivos del menú heredado (`texturesID[]`, `RuntimeRenderControls`): se sigue subiendo y borrando como antes. |
|  | `ui/hand.png` (`InteractionHudTexture`), cubemap del skybox, `WhiteTexture2D`, framebuffers, sombra de linterna: no pasan por la cache. |

**Filtro nearest retro.** `applyEnvironmentTextureFilter` (MainLoop) cambia MIN/MAG de todos los objetos de
`sceneMaterialTextures` en bloque. Esos objetos van en el grupo `EnvironmentToggle`, que nunca se mezcla con otros
grupos (OBJ y GLB están en `Fixed`); por eso el cambio de filtro de un objeto compartido afecta exactamente a los mismos
usuarios que antes. `sceneMaterialTextures` sigue siendo ruta -> id; dos rutas duplicadas apuntan al mismo id y
cada una tiene su referencia (`SceneRuntime::ReleaseMaterialTextures` hace `Release` por entrada, ya no `glDeleteTextures`).

**Ciclo de vida.**

- Recarga de escena: `Release` por cada entrada; el objeto se borra al soltar la última. Dos rutas duplicadas ->
  una sola subida y un solo borrado.
- OBJ: `ReleaseObjTexture(id)` resta una referencia en la cache; el mapa de estadísticas por objeto se limpia solo cuando
  el objeto se destruye. Las estadísticas de diagnóstico conservan su significado y se añade `sharedByContent`
  (acierto desde una ruta distinta con contenido idéntico).
- Cierre/recreación de contexto: `Shutdown` llama a `gputexcache::DeleteAll()` (con el contexto vigente), vacía el registro
  y la memo, y limpia `sceneMaterialTextures`. Liberar después un id ya borrado es inocuo.
- Si un fichero cambia en disco mientras el juego corre, las peticiones **nuevas** ven el contenido nuevo (otra clave);
  los objetos ya subidos no se tocan.

## Resultados (calculados, no estimados a ojo)

`tests/TextureCacheTests.cpp` hashea con el código de la cache los 254 ficheros de imagen y las 12 imágenes incrustadas
de `assets/` y compara las particiones con el inventario de `tools/texture_audit.py`. Resultado: **25 grupos, 120
ficheros, idénticos a los del auditor** (se ejecutó `texture_audit.py` solo lectura con salida fuera del repositorio:
mismos 25 grupos / 120 ficheros). La clasificación runtime/escena y el cargador salen de `inventory.csv` (`users_sample`: los
24 ficheros no-GLB confirmados en runtime llegan todos por `<modelo>.obj:<material>`, es decir, por el cargador de OBJ/MTL,
y las imágenes de GLB por el de GLB; la prueba lo comprueba); "evitados" = objetos GL que
la cache no sube (solo se unifican peticiones del mismo cargador). VRAM = RGBA8 con cadena de mips, la misma estimación
del inventario (no medida con herramienta de GPU).

| Conjunto | Objetos GL pedidos | Evitados | VRAM estimada evitada |
|---|---:|---:|---:|
| Escena principal (`aula_informatica_calibrada`, carga confirmada) | 17 | **11** | 1 412 404 B (~1,35 MiB) |
| Todo lo confirmado en runtime (cualquier escena o GLB) | 27 | 18 | 1 426 712 B (~1,36 MiB) |
| Si se cargasen todos los candidatos (confirmados + "posible": OBJ sin instancia en ninguna escena) | 102 | 81 | 20 319 404 B (~19,4 MiB) |

Lectura honesta: **el ahorro real en la escena principal es pequeño (~1,4 MiB)**. Los 19,4 MiB del inventario solo
aparecen si se cargasen los OBJ del `escape_pack/extended` que ninguna escena instancia hoy (los `tex_00.png` de 256^2
repetidos 11-12 veces). La cache los dejaría en una copia por contenido si algún día se usan. También reduce las
subidas redundantes: 11 `glTexImage2D` + `glGenerateMipmap` + decodificaciones menos al cargar la escena principal (la
decodificación de un acierto es nula; el coste es el hash, que se hace una vez por fichero y se memoriza por
ruta+tamaño+fecha). El tiempo de carga no se ha medido.

## Pruebas

`TextureCacheTests` (CMake, `tests/CMakeLists.txt`), sin contexto GL:

- hash: determinismo, un byte distinto, longitud, buffer vacío;
- clave: igualdad y desigualdad **por cada dimensión** (contenido, tamaño, espacio de color, formato interno, canales,
  inversión Y, mipmaps, wrap S/T, min/mag, anisotropía, nearest, grupo de muestreo, cargador, banderas); las claves reales
  de material/OBJ/GLB con los mismos bytes no coinciden entre sí;
- registro: ciclo de vida (insertar, acierto, `AddRef`, liberar con y sin otros usuarios, doble liberación, id ajeno,
  re-subida tras destruir, `Drain`), rechazo de manejador/clave duplicados, escenario de dos rutas + recarga;
- memo: no relee si no cambia; invalidación por contenido+fecha y por tamaño; `Invalidate`; fichero inexistente o vacío;
  límite conocido (mismo tamaño **y** misma fecha no se detecta);
- árbol real: particiones idénticas a `texture_audit.py` y cifras de la tabla (se imprimen al ejecutar).

Resultado en este equipo (Windows Release): `TextureCacheTests` OK; otras 36 pruebas ejecutadas OK salvo `SceneLoaderTests`
(falla ya en una copia limpia por un motivo ajeno). **No se ejecutaron** 4 de las 41: `ObjLoaderTests` (abre una ventana GLFW
oculta), `AudioPlaybackTests` (dispositivo de audio), `OpenXRTests` y `WindowsLauncherDoesNotRunStaleBuild`. La configuración
Debug no se compiló (solo Release); el código solo de Debug (`DebugPanelDiagnostics.cpp`, `LoadDiagnostics.h`) lee
`CacheStats` por nombre de campo, así que añadir `sharedByContent` no lo rompe (revisado por búsqueda, no compilado).

## Límites

- Solo escritorio. Quest conserva su cargador (`src/platform/android`, no modificado); `TextureCacheKey.h` está pensado
  para reutilizarse allí (sin GL ni SOIL).
- Un único hilo (el del contexto GL). No hay cache entre contextos.
- La memo se fía de tamaño + fecha: un fichero reescrito con el mismo tamaño y la misma fecha no se detecta.
- La clave no mira píxeles: PNG y JPEG con la misma imagen no se unifican.
- Duplicados entre cargadores distintos (p. ej. una imagen de GLB y el mismo PNG usado por un OBJ) no se unifican.
- `ObjLoaderTests` (cubre las estadísticas de la cache OBJ) abre una ventana GLFW oculta; **no se ejecutó** (norma de
  trabajo sin GUI). Se revisaron a mano sus aserciones contra el nuevo comportamiento: escoba (3 peticiones, 2 cargas,
  texturas de contenido distinto) y cables (acierto desde ruta normalizada distinta) deberían seguir igual.

## Riesgos conocidos

- `AcquireXxx` ignora el valor de `TextureRegistry::Insert`: solo podría fallar si GL devolviese un nombre ya registrado
  (no ocurre); en ese caso el objeto no se compartiría ni se liberaría con `Release`.
- OBJ: ahora cada petición hace `fopen` y un `stat` (también en aciertos). Un fichero borrado tras su primera carga falla
  en una segunda petición en lugar de devolver la textura cacheada por ruta.
- La prueba fija `== 25` grupos y depende de `inventory.csv`: fallará si cambian los assets sin regenerar el inventario
  (`python -I tools/texture_audit.py`).
- GLB: `Release` ya no es un `glDeleteTextures` inocuo si se repite; no hay copias de primitivas tras subirlas (los modelos
  viven en un mapa y `ReleaseModelFromGpu` pone `texture = 0`), pero una copia futura de un `GlbModel` subido restaría
  una referencia ajena.
- `visualstudio/EntornVGI.vcxproj(.filters)`: se añadieron a mano solo las 3 entradas nuevas. Regenerarlo con
  `tools/generate_vs_project.py` desde una build Release quita fuentes de depuración y añade entradas atrasadas ajenas a
  este cambio, así que no se usó el generador.

## Qué debe comprobar una persona a ojo

1. Escena principal en modo normal y en `PSX Classic`: paredes, suelo, techo, mesas y mobiliario del `escape_pack`
   idénticos a antes (sin texturas blancas, negras o intercambiadas).
2. Alternar "Texturas de entorno nearest" (panel gráfico) varias veces: las texturas de material cambian a nearest y
   vuelven a linear; las de OBJ (carteles, pistas) y la UI **no** cambian; ninguna se queda en el filtro equivocado
   tras la alternancia ni tras recargar la escena.
3. Recargar escena (editor y menú) varias veces y cerrar el juego: sin texturas negras, sin errores GL ni mensajes
   "No se encontro la textura OBJ" en la consola.
4. Puertas animadas GLB (`Puerta*.glb`) con sus texturas incrustadas, antes y después de recargar.
5. Cargar una textura desde el menú heredado (diálogo de archivos) y colocar texturas desde el editor.
6. Opcional: medir VRAM/tiempo de carga antes y después con una herramienta de GPU (no medido).
