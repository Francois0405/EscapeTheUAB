# Hybrid Lighting V2 — diseño integrado (escritorio)

Rama `feat/lighting-hybrid-v2`. Base: prototipo de `origin/perf-shader` (`2ce3b1b`) integrado con los early-outs exactos y la máscara de pruebas.
Solo escritorio. Quest usa el camino original del shader (la rama horneada queda fuera con `#ifdef ENTORN_BAKED_LIGHTING`).

## 1. Qué se hornea y qué no

| Se hornea (solo geometría) | Es de tiempo de ejecución (nunca regenera nada) |
|---|---|
| Visibilidad por lámpara desde cada vóxel (rejilla fina de 0,2 m, 4 texturas RGBA8, 16 canales) | Encendido/apagado, color, intensidad, apagones y parpadeos (uniforms de las luces) |
| Rebote por lámpara a luminancia **unitaria** (rejilla gruesa, mitad de resolución, 4 texturas) | Luminancia del rebote: el shader multiplica el valor horneado por la luminancia actual de la lámpara |
| | Puertas animadas (test por fragmento desde el centro de la lámpara), linterna, polvo, niebla, posproceso PSX |

Consecuencia: un apagón o parpadeo no toca la rejilla ni la caché. (Antes de este diseño, la luminancia estaba mezclada en un único canal de rebote.)

## 2. Identidad de lámparas, edición e invalidación

- Cada lámpara se identifica por `id` del objeto + geometría (`LampGeometryKey`: posición, cono, ejes y tamaño del área, atenuación). Nada de estado.
- `uLightVisChannel[slot]` mapea cada slot del shader a un canal horneado, o a `-1` si la lámpara es nueva, se movió o se editó desde la última cocción.
  Una lámpara `-1` usa el trazado exacto por fragmento (mismo resultado que el shader original), así que **una edición se ve correcta al instante**.
- Borrar una lámpara no desplaza a las demás (se busca por clave, no por posición).
- Cambio de los oclusores estáticos (paredes, cajas): se descarta toda la rejilla y todo cae al trazado exacto hasta que llega la nueva.
- Una única cocción asíncrona (hilo de trabajo, hasta 8 hilos de cálculo) por cambio de firma; si la firma vuelve a cambiar mientras se cocina, el resultado se descarta y se lanza otro. El hilo de render nunca espera.
- Caché persistente (`cache/lightvis/lightvis_<clave>.bin`, `ENTORNVGI_LIGHT_CACHE_DIR`, `off` la desactiva): clave por contenido (oclusores estáticos + claves de lámpara + parámetros + versión del horneador). Escritura atómica, validación de cabecera, dimensiones, tamaño exacto y hash de datos. Medido: 374 ms calculando → 14 ms cargando, imagen idéntica.
  Cada cambio del horneador debe subir `kLightVisibilityBakeVersion`.
- Editor: el inspector tiene ahora «Light» (emite luz, encendida, color, intensidad, desplazamiento, tamaño de área) con deshacer/rehacer. Añadir, duplicar, borrar y mover lámparas ya funcionaba porque son objetos con `luz`.

## 3. Límites y su escalado

- El shader evalúa a la vez 13 lámparas de escena (`MaxLights` = 17 menos 4 slots reservados), igual que antes. Escenas con más lámparas encendidas: por defecto se conserva el orden de la escena (aspecto aprobado: hoy 2 de las 15 no se iluminan);
  `ENTORNVGI_LAMP_SLOTS=nearest` se queda con las más cercanas a la cámara (opt-in, puede haber saltos al cambiar el conjunto).
- La rejilla hornea hasta 16 lámparas; las demás funcionan por el camino exacto sin límite de número.
- Subir cualquiera de los dos topes exige tocar `MaxLights`/`kBakedLampChannels` y las texturas; no depende del tamaño de la escena.

## 4. Calidad (mismo ejecutable; rejilla vs. trazado exacto con `ENTORNVGI_LIGHT_MASK=256`, pose fija por frame)

Diferencia de imagen, 13 poses (`data/integrated_13_poses_ab.csv`, 1 repetición): media 0,0–2,8 sobre 255; máximo local 22–58 en ≤0,9 % de los píxeles (bordes de sombra del suelo junto a vanos). `lab_west_east` idéntica.
La rejilla solo se usa donde las 8 esquinas del vóxel ven la lámpara por completo; los valores fraccionarios vuelven al trazado exacto. Se muestrea con dos tomas (a 1 vóxel y a 0,25 vóxel de la superficie) y se conserva el mínimo.
Diferencia residual conocida: el rebote horneado es ligeramente más oscuro en paredes (≈1–2/255) y más claro en suelos junto a vanos; imperceptible en pruebas estáticas, **no validado a mano**.

Casos dinámicos en ejecución (el re-horneado no ha llegado a la captura): lámpara apagada → media 0,21; atenuación global ×0,3 → 0,07 y 1,26 (dos poses); lámpara movida → idéntica a exacto.

## 5. Rendimiento (RTX 5070 Ti, Release, 720p nativo, GPU de escena P50, vsync off)

| Pose | master (`4d41070`) | integrado | |
|---|---|---|---|
| spawn | 2,83 ms | 0,55 | −81 % |
| lab_center_east | 5,89 | 1,45 | −75 % |
| lab_center_south | 4,94 | 1,46 | −70 % |
| lab_west_east | 5,99 | 1,13 | −81 % |

(master: 3 repeticiones, `data/before.csv`; integrado: 1 repetición, `data/integrated_13_poses_ab.csv`; con 3 repeticiones `lab_center_east` = 1,46 ms.)
Desglose restante (`data/integrated_breakdown.csv`): las lámparas siguen siendo ~1,1–1,3 ms de 1,5–2,2; puertas animadas y bordes de sombra (trazado exacto) 0,2–0,6 ms; especular 0,1–0,25 ms.
**No es una medición de gráfica integrada ni de Quest**; no se extrapolan FPS.

## 6. No hecho / siguiente

- **Quest**: el mayor beneficio potencial (9,8 ms de GPU por frame hoy). Requiere `precision highp sampler3D;` en el preámbulo GLES, `#define ENTORN_BAKED_LIGHTING`, subir las texturas y la tabla de canales en `QuestSceneRenderer`, y compilar con NDK. No hay SDK/NDK en esta máquina: no se ha escrito código a ciegas.
- Cocción incremental por lámpara (hoy se recalcula la rejilla entera, ~0,4 s en un hilo de trabajo; con caché 14 ms).
- Parpadeo con cambio de geometría de la lámpara (movimiento continuo) volvería al camino exacto con cada cocción; no hay parpadeo de posición en el juego.
- Pruebas manuales pendientes: linterna con rejilla activa, puertas abriéndose en juego, multijugador, VR, macOS.
