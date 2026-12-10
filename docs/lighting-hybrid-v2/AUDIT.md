# Hybrid Lighting V2 — Fase 1: auditoría, línea base y primeras optimizaciones

> Estado posterior: el prototipo de `perf-shader` se integró (ver [DESIGN.md](DESIGN.md)). Este documento conserva la auditoría y las mediciones de la fase 1.

Rama: `feat/lighting-hybrid-v2` (desde `master` = `4d41070`). Sin push ni merge.
Estado: **solo escritorio, solo una GPU discreta**. Nada de esto está medido en gráfica integrada, macOS ni Quest 3.

## 1. Qué es realmente estático, conmutable o dinámico

| Elemento | Naturaleza | Dónde |
|---|---|---|
| 13 lámparas de escena (slots 4–16), 15 declaradas en JSON: **2 quedan sin slot** y nunca iluminan | Conmutables (`luz.encendida`, `labLampsEnabled`); geometría fija | `rendering::BuildSceneLights`, `updateSceneLights()` |
| Linterna del teléfono (slot 3) | Dinámica; sombra por atlas de profundidad (escritorio) o cajas (fallback); Quest usa comparación GLES | shader + `FlashlightShadow` |
| Luz de relleno (slot 0), tormenta de menú (slots prestados) | Dinámicas, baratas | `FillLight`, `menu_storm` |
| Oclusores directos (12), de rebote (24), paredes con vanos (32) | Estáticos; se suben al UBO solo si cambia la firma de escena | `PhongOccluders.h` |
| Puertas animadas (24 oclusores) | Dinámicas: se reconstruyen **cada frame** | `BuildAnimatedOccluders` |
| Rebote indirecto | Aproximación por una sonda 0,75 m bajo cada luminaria, radio 6 m, filtrada por oclusores de arquitectura | shader, `indirectLampAvailability` |

`labLampsEnabled` (por defecto `true`): único punto de decisión en `updateSceneLights()` (apaga slots 4–16 y, por tanto, también sus sondas de rebote)
y en la escala de emisión de las mallas de lámpara (`LegacyVgiSceneRenderer.cpp`). Se cambia desde la casilla «Lamparas de escena» del panel VGI heredado.
No existe todavía un apagón/parpadeo por lámpara: `luz.encendida` es booleano.

## 2. Dónde está el coste (medido)

Por fragmento, cada lámpara con área hace 4 muestras y cada muestra recorre hasta 12 oclusores directos + 24 animados + 32 de paredes con vanos;
además cada lámpara lanza una sonda de rebote contra 24 + 56 cajas. El shader además calcula `inverse(viewMatrix)` por fragmento.
Las vistas de diagnóstico de `uLightingDebugMode` (1–4) **no evitan** ese cálculo: solo cambian lo que se devuelve.

Controles reales añadidos (`uLightingFeatureMask`, `ENTORNVGI_LIGHT_MASK`; 0 = comportamiento original, y Quest no fija el uniform):
1 lámparas de escena, 2 sonda de rebote, 4 oclusores directos, 8 muestra única de área, 16 sombra de linterna, 32 normal maps, 64 especular, 128 oclusores de portal.

Desglose (RTX 5070 Ti, Release, 1280×720 nativo, preset Original, vsync off, mediana GPU de escena, 2 repeticiones; `data/breakdown.csv`):

| Configuración | lab_center_east | lab_west_east |
|---|---|---|
| completo | 5,05 ms | 5,01 ms |
| sin lámparas de escena | 0,23 | 0,32 |
| sin oclusores de portal (vanos + puertas) | **2,59** | **3,22** |
| sin sonda de rebote | 3,99 | 4,33 |
| sin especular | 4,15 | 4,51 |
| sin oclusores directos | 4,47 | 5,19 |
| una muestra de área | 4,67 | 6,24 (*) |
| sin normal maps | 4,74 | 5,47 (*) |

(*) Valores por encima de «completo»: es ruido (dispersión entre repeticiones hasta 0,7 ms con solo 2 repeticiones); no se interpretan como mejora ni empeoramiento.
**Conclusión medida:** las lámparas son ~95 % del coste de la escena; los oclusores de portal son el mayor bloque individual (~40–50 %), por delante del rebote (~20 %).
Esto coincide con lo medido en Quest (`docs/quest/VALIDATION.md`: 34 ms fiel → 9,8 ms con 1 muestra + 8 oclusores indirectos).

## 3. Cambios implementados y verificados

1. **Early-outs exactos** en `phong_shdrML.frag`: no se prueba la oclusión si difusa y especular son ambas cero; la sonda de rebote se detiene al saturar
   (`clamp(disponibilidad·2,0,1)`, disponibilidad ≥ 0,5), con intensidad indirecta 0 o contribución 0.
2. **Máscara de funciones** (arriba) y `ENTORNVGI_BENCH_POSE` en el arnés de captura; arreglo de `ENTORNVGI_RETRO_CAPTURE_PHASE` (solo creaba carpeta/CSV con la fase 0).
3. `tools/lighting_bench.py` (poses × máscaras × repeticiones, proceso nuevo por medición) y `tools/image_diff.py`.

Resultados antes → después (GPU escena P50, 3 repeticiones, `data/before.csv`, `data/after.csv`; mismo ejecutable, solo cambia el shader):

| Pose | Antes | Después | Δ | Imagen |
|---|---|---|---|---|
| spawn | 2,83 | 2,89 | ≈0 (poca luz) | idéntica |
| lab_center_east | 5,89 | 5,00 | −15 % | **idéntica bit a bit** |
| lab_center_south | 4,94 | 4,39 | −11 % | idéntica bit a bit |
| lab_west_east | 5,99 | 5,63 | −6 % | idéntica bit a bit |

Nota de método: la primera ejecución en frío de la serie «antes» en `spawn` difirió (también difiere de otra «antes»), por lo que no se atribuye al shader; las repeticiones 1 y 2 coinciden bit a bit con «después».
Usar ≥3 repeticiones y mediana.

## 4. Prototipo del equipo en `origin/perf-shader` (`2ce3b1b`, «Pending EOD»)

Hornea al cargar la visibilidad de lámparas y la sonda de rebote en una rejilla 3D (4 texturas RGBA8, vóxel 0,2 m; 129×205×25 vóxeles × 16 bytes = ~10,6 MB de VRAM (dato corregido: no 2,6 MB); 330 ms de CPU al cargar) y solo evalúa las puertas animadas por fragmento. Solo escritorio.

- **Tal cual no compila** en el driver NVIDIA: `shader.cpp` busca `"#version"` y encuentra el comentario `//#version 330 core` de la línea 13, inyectando el `#define` antes de la directiva real. Corrección de una línea: buscar `"\n#version"`. Evaluado con esa corrección, en una rama temporal descartada (parche no integrado).
- Medido con el mismo arnés (`data/perfshader.csv`): GPU escena P50 **5,89→1,01**, **4,94→1,47**, **5,99→0,89** ms (−75…−85 %). Es coherente en dirección con la mejora 10–12→30 FPS que reporta el equipo, **pero no la reproduce** (otra GPU, otra métrica).
- Calidad: diferencia media 0,1–0,18/255 y máx 24–35 en 4–17 % de píxeles; `lab_west_east` idéntico. Hay un parche claro localizado en un límite de habitación (cuantización del vóxel / posible fuga): requiere revisión visual antes de integrarlo.
- No se integra: es trabajo en curso ajeno, falta revisar fugas, puertas, apagones (la rejilla se invalida por firma, no por parpadeo) y el modo original no está garantizado como fallback bit a bit.

## 5. Evaluación de repositorios (sin incorporar ninguno todavía)

Licencias de memoria; **comprobar el `LICENSE` de cada repositorio antes de incorporar nada** (no se han descargado en esta fase).

| Herramienta | Decisión | Motivo |
|---|---|---|
| xatlas | Candidata (offline) | UV secundarias sin solapes; MIT. Solo necesaria si se hornean lightmaps de superficie. |
| ands/lightmapper, diharaw/lightmap-baking | Referencia | Hornean con rasterizado en GPU/CPU; útiles como comparación, no como dependencia del juego. |
| ands/seamoptimizer | Candidata tras xatlas | Costuras de lightmaps; solo si se hornean atlas. |
| ericw-tools | Descartada | Compilador de mapas Quake (GPL): formato y modelo de datos distintos. |
| Filament | Descartada como dependencia | Prohibido migrar; solo referencia de IBL/sondas. |
| The_Lightmapper | Descartada | Add-on de Blender; comparar con Cycles se hace sin integrarlo. |
| KTX-Software | Aplazada (no es iluminación) | Útil para carga en Quest (decodificación stb = 3653 ms de 4559 ms medidos), fuera de este alcance. |
| Tracy | Opcional más adelante | Perfilado CPU/GPU con zonas; el arnés actual ya mide GPU por *queries*. |
| PresentMon | Herramienta externa | No se integra; útil para frametime de presentación en PC. |

Recomendación de arquitectura: dado que las lámparas son conmutables y hay puertas móviles, hornear **visibilidad** por lámpara (como el prototipo) y mantener la intensidad analítica preserva apagones, parpadeos y linterna sin hornear un atlas por estado.
Los lightmaps de superficie (xatlas) quedan para el rebote difuso/AO si la visibilidad horneada no basta. Decisión pendiente del equipo.

## 6. Validación y límites

- Compilación Windows Release: correcta. CTest Release: 39/40; `SceneLoaderTests` falla («el ajuste de escala directa no altera la configuración de intensidad por luminaria») y **ya fallaba con el shader original** (no depende del shader).
- Sin errores GL en las 4 poses (`gl_error`=0 en todos los CSV).
- **No verificado:** compilación GLES 3.00 del shader (no hay glslang ni Android SDK en esta máquina). Se comprobó mecánicamente que las anclas de `replaceOnce` de `QuestSceneRenderer.cpp` siguen presentes y que no hay código propio en el tramo que Quest reemplaza; los operadores usados (`&` entero, `uniform int`) son válidos en GLSL ES 3.00.
- **No medido:** gráfica integrada, 8 GB de RAM, macOS, Quest 3, memoria (RAM/VRAM) y el postprocesado PSX aislado. Las ms de GPU de una RTX 5070 Ti no se extrapolan a 60 FPS en PC básico.
- No comprobados a mano: linterna, apagones, puertas, Hirity, multijugador, VR.

## 6b. Auditoría independiente (Codex, solo lectura)

- Confirmado por lectura: anclas de Quest intactas, sin código propio en el tramo reemplazado, sintaxis válida en GLSL ES 3.00, máscara a 0 por defecto.
- Matiz aceptado: los early-outs son exactos para parámetros finitos y no negativos (atenuaciones constantes positivas y luminancia acotada, que es lo que produce la escena); con valores negativos o NaN no se garantiza.
- Corregido tras la auditoría: `lighting_bench.py` ya no acepta un CSV antiguo, comprueba el código de salida y rechaza medianas GPU sin muestras; `image_diff.py` compara también alfa.
- Pendiente (hipótesis): validar que `ENTORNVGI_BENCH_POSE` sea finito y no nulo.

## 7. Siguiente paso propuesto

1. Revisar con el equipo `perf-shader`: corregir el `#version`, localizar la fuga visible y decidir si es la vía de la fase 5/6.
2. Atacar el mayor bloque medido (oclusores de portal) con selección espacial conservadora por lámpara; aceptación: imagen idéntica en las 4 poses y −X % medido.
3. Medir en un PC con gráfica integrada y en Quest antes de dar objetivos de FPS.
