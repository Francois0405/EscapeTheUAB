# Rendimiento: análisis y protocolo de medición

Estado: **análisis estático del código y de los assets; no hay mediciones en ejecución.** Nada de lo que sigue
se ha validado a mano ni con un perfil real. Commit analizado: `91dfd62` ("BIG BIG SERVERS").

## Qué se descartó leyendo el código

- Las raíces **no se actualizan en CPU**: `infection_roots.bin` (9 792 triángulos, 22 sectores) se sube una vez a un
  VBO estático; el crecimiento es el uniform `uTime` y lo evalúa el vertex shader. Los sectores fuera de cámara se
  descartan y, si aún no ha aparecido nada, no se dibuja (`DrawRoots`).
- El coste de la infección es de **GPU por fragmento**: ruido en el shader de raíces y `infectionApply` en el
  shader Phong (bucle de regiones + lectura de `infection_mask.png`, 2048²) en los objetos receptores.

## Sospechosos (por orden de probabilidad)

| # | Sospechoso | Evidencia estática |
|---|---|---|
| 1 | Racks: 8 × `rack.obj` (12 186 tris, 5 materiales), escala 1.25 | 97 488 de 188 630 tris de la escena (52 %); sin LOD |
| 2 | Pase de sombra de linterna (1024²) | repite toda la escena en profundidad cada frame con la linterna encendida |
| 3 | Shader Phong (17 luces, oclusores, PCF 3×3) | limitado por relleno: crece con la resolución |
| 4 | Texturas 4096² de arquitectura (`suelo_laboratorio`, `techo`, `suelo`, `pared`) | ~89 MB de VRAM cada una sin comprimir; el optimizador 4096→2048 solo corre si hay Python/Pillow en la compilación |
| 5 | Infección (raíces + máscara) | solo GPU, pequeña en geometría |

## Protocolo (misma pose, sala de servidores; anotar ms GPU, ms CPU y draw calls)

1. Base: partida normal, linterna apagada.
2. Linterna encendida.
3. Infección desactivada: `ENTORNVGI_SERVER_CORRUPTION_PREVIEW=0` y, con la infección avanzada, `=470`.
4. Racks ocultos (editor, visibilidad temporal) para aislar su coste.
5. Resolución interna reducida (ruta retro).
6. Repetir en un portátil antiguo / GPU integrada y en la máquina de desarrollo.

Referencia previa: `docs/lighting-hybrid-v2/data/perfshader.csv` (RTX 5070 Ti, 0.5–1.5 ms de GPU).

| Configuración | GPU p50 (ms) | CPU p50 (ms) | Draw calls | Máquina |
|---|---|---|---|---|
| (pendiente de medir) | | | | |

## Pendiente (tras medir)

LOD de racks, preset de gráficos «Rendimiento», sombra de linterna a 512², PCF reducido, texturas a 1024 y
escala de resolución interna. Ver el plan aprobado. No cambian el preset oficial `PSX Classic` sin aprobación.

## Uso de CPU (análisis estático)

No se usan todos los núcleos, y tampoco hace falta para casi todo: el render GL debe ir en un solo hilo.

| Tarea | Hilos hoy |
|---|---|
| Bucle principal, render GL, física Bullet, IA/gameplay, carga de OBJ y decodificación de texturas (SOIL) | 1 (hilo principal) |
| Horneado de iluminación (`LightVisibilityBake.h`) | hasta 8 trabajadores, **solo cuando falla la caché** (`cache/lightvis`, ignorada por git: pasa en cada equipo nuevo y tras cambiar colisiones estáticas, como en `91dfd62`) |
| Red ENet (`NetService`) y arranque de sesión | 1 hilo cada uno |

Cambio aplicado: el horneado deja 2 núcleos libres (`núcleos - 2`, mínimo 1) en vez de ocupar hasta 8, para no
competir con el hilo de render en portátiles de 4-8 núcleos. Resultado idéntico (cada rebanada es independiente).
Sin compilar ni medir.

Candidatos no aplicados (requieren compilar y medir): decodificar texturas/OBJ en paralelo durante la carga de
escena (mejora el tiempo de carga, no los FPS); entregar una rejilla de luz precalculada con el juego (ya existe
para Quest: `shippedKey`) para que el primer arranque no hornee; Bullet multihilo no compensa con ~29 cuerpos
dinámicos.

## Texturas PNG/JPG (comprobado con `tools/texture_optimize.py`, salida fuera del repo)

- El paso `optimize_textures` **sí actúa en esta compilación**: `build/windows-debug/bin/assets/.../techo.jpg` y
  `pared.jpg` miden 2048², no 4096² (perfil `conservative`, aprobado). Los originales de `assets/` no se tocan.
- Riesgo: el paso usa `--soft`; si una máquina no tiene Python + Pillow + numpy solo avisa y el juego carga los
  originales (4096²). Un equipo así rinde bastante peor sin que falle nada. Comprobar el aviso en el log de CMake.
- Estado de la escena principal con los assets actuales (estimación RGBA8 + mips, sin medir en GPU):

| Perfil | Reducidas | VRAM escena principal | Disco |
|---|---:|---|---|
| `off` | 0 | ~540 MB | ~47 MB |
| `conservative` (defecto) | 4 | ~508 → ~365 MB (manifiesto commiteado, algo anterior a la escena actual) | 42 → 28 MB |
| `ps1` (**sin aprobación visual**) | 13 | 540 → 277 MB (-49 %) | 47 → 22 MB |

- Con `ps1` bajarían a 1024²: `pared`, `techo`, los trims y `Safe_BaseColor`, y los 1k de ladrillo/yeso a 256–512. Es
  coherente con el aspecto oficial (PSX Classic: 360 p internos, filtro nearest), pero la reducción de `pared`/`techo`
  está marcada **riesgo alto** y nadie la ha mirado en pantalla. Se activa con
  `-DENTORNVGI_TEXTURE_PROFILE=ps1`; **no se ha cambiado el defecto** (requiere aprobación del equipo).
- Siguen protegidas por política (no se reducen): caras de Hirity, skybox, fotos/pistas/puzles, `server.png`, `T_Decals`
  y UI. Suman unos 100 MB; reducirlas exige revisión humana.
- Compresión en GPU (BC/DXT, ~4–8× menos VRAM): evaluada en `docs/texture-optimization/FORMATS.md` como no
  prioritaria en escritorio. Para portátiles viejos (iGPU, memoria compartida) merece reabrirse; requiere cargador nuevo
  y decisión del propietario.
- Pendiente: `ps1` y/o compresión BC probados a mano en un portátil real (capturas antes/después).

## Primera medición real (2026-12-14)

Equipo: Intel Core i7-7567U (2 núcleos / 4 hilos), **Intel Iris Plus 650 (integrada)**, 8 GB RAM. Ejecutable
`build/windows-debug/bin/EntornVGI.exe` (**Debug**, compilado antes de los cambios de esta sesión), fase `official`
(PSX Classic), 1280×720 de ventana / 640×360 internos, vsync desactivado, caché de luz desactivada
(`ENTORNVGI_LIGHT_CACHE_DIR=off`), pose `ENTORNVGI_BENCH_POSE=4.2,-2.0,-1.35,0,-1,0` (**pensada** para mirar la fila de racks, pero la captura `official.png`
muestra una puerta de servidores casi a bocajarro y el resto negro: la pose no es la buscada y hay que corregirla).

| Métrica | Valor |
|---|---:|
| FPS (mediana) | 4,3 |
| GPU escena (mediana / p95) | 232,5 / 245,6 ms |
| GPU post-proceso | 0,75 ms |
| CPU fotograma (mediana) | 233,9 ms (escena 85,4 ms, Debug) |
| Draw calls | 157 |
| Carga de escena (Debug) | 16,8 s |

Lectura provisional (la pose no es la prevista, así que **no es una línea base fiable**): el cuello de botella es la **GPU en el pase de escena** (232 ms de 234 ms), no la CPU, no el post-proceso y
no las llamadas de dibujo. Con la caché de luz desactivada se mide el peor caso (shader con ruta exacta por
fragmento). Es un solo punto: falta aislar qué parte de ese pase pesa (racks, infección, linterna, texturas).
Limitación: Debug (la cifra de CPU no es representativa; la de GPU sí). La ejecución se detuvo al final por falta de
memoria (1,7 GB libres), tras escribir `metricas.csv`.
