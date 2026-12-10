# Optimización de geometría (variantes `_v3_*` y `_optimizado`)

Estado: **implementado y verificado de forma estática (headless)**. Ninguna comprobación visual ni de jugabilidad
está hecha; las realiza una persona.

Herramienta: `python tools/geometry_variants.py report|apply-lossless|apply-approved` (ver cabecera del script).
No abre ventanas ni programas gráficos; los originales se recuperan con git.

## 1. Variantes `_v3_lossless` — integradas (113)

Criterio de integración: el `_v3_lossless` se compara con su original **triángulo a triángulo** (posición, UV y
normal redondeadas a 1e-6, material por cara), mismo orden de `o`/`g`/`usemtl` y mismas propiedades en el `.mtl`.
Si todo coincide, el original se sustituye por el contenido del lossless (mismo nombre de archivo, mismo `.mtl`,
así que las referencias del escenario, materiales y colisiones no cambian).

- 125 variantes lossless examinadas: **114 idénticas** al original, 11 distintas.
  - Las **11 distintas** son los modelos que ya se habían sustituido por la versión aprobada (commit `227ed5b`,
    por ejemplo `wetFloor`, `Washer_01/02`, `wall_podval_01..05`): el original actual es ya la versión
    optimizada y el lossless es el antiguo. No se tocan (no se duplica la optimización).
  - **`chair`** queda excluido: ni `chair.obj` ni su lossless encuentran `COMPUTERchair.mtl` en el repositorio.
    Es un problema anterior; no se ha sustituido nada. Pendiente de decidir con el equipo.
- Resultado: **113 sustituidos**. Los vértices `v` pasan de 139 937 a 53 590 en el conjunto (soldadura de vértices
  duplicados) y el texto de los `.obj` baja de 16,0 MB a 12,3 MB (del conjunto de 114 antes de excluir `chair`).
  La geometría resultante es la misma: el beneficio es menos vértices y carga más rápida; la ganancia real de
  carga/GPU **no se ha medido**.
- Limitación de la comprobación: la igualdad se evalúa con tolerancia 1e-6 y no ejecuta el cargador del juego.
  Conviene que una persona cargue las escenas y revise a ojo los modelos usados (en `aula_informatica_calibrada`:
  `Hiriti`, `keycard`, `Prop_*`, etc.).

Regenerar el informe: `python tools/geometry_variants.py report --json build/geometry_variants.json`.

## 2. Variantes `quality` / `quality_2` / `optimizado` — NO sustituidas

En el repositorio no hay registro de que estas variantes hayan pasado la validación de Blender; la única
aprobación registrada es la de los 17 modelos ya integrados (`227ed5b`). **No se ha sustituido ninguna.**
Para aplicar las que apruebe el equipo: listar sus rutas (relativas a `assets/`) en un JSON y ejecutar
`python tools/geometry_variants.py apply-approved aprobadas.json --write` (solo toca lo listado y exige mismo `.mtl`).

Candidatas, por prioridad pedida (triángulos del original → variante; el escenario las usa si se indica):

| Modelo | Original → variante | En escena |
|---|---|---|
| `armariLab` | 96 120 → `_v3_quality` 20 441 / `_v3_quality_2` 20 831 | no (`aula_informatica_calibrada` no lo referencia) |
| `pizarra` | 13 169 → `_v3_quality` 1 326 / `_v3_quality_2` 1 514 / `_optimizado` 1 514 | sí (`pizarra.obj`) |
| `servers` | 1 048 → `_v3_quality` 768 | sí (2 instancias) |
| `Prop_Cable_1` | 2 632 → `_v3_quality` 2 105 | sí (2) |
| `Prop_Cable_3` | 5 264 → `_v3_quality` y `_optimizado` 1 316 (mismos triángulos) | sí |
| `peashotter` | 2 828 → `_v3_quality` 2 544 | sí |
| `monstruoVentana` | 15 808 → `_optimizado` 14 932 | sí |
| `pared_modular`, `suelo_rejilla_3d` | 1 548 → 308 / 2 220 → 1 332 | no |
| `hirity/face_00..12` | 2 864 → 1 584 | las caras se cargan por código; afectan a las expresiones: máxima cautela |

(Recuentos de triángulos tomados de las propias mallas con el script de comparación; difieren de otras
métricas del equipo si contaron caras sin triangular.) Los cuadros de límites coinciden con los originales dentro
de 0,0013 en todos; los materiales usados son los mismos. Esto **no prueba** que la forma o las UV sean
aceptables: es la aprobación visual la que falta.

## 3. Archivos temporales y variantes redundantes (no se eliminan)

- 125 `*_v3_lossless.obj`: tras la integración, 113 son copias exactas del original (redundantes) y 11 son la
  versión previa a la optimización aprobada. Ocupan ~12,5 MB en el repositorio.
- Variantes `quality`/`optimizado` pendientes (26 archivos, apartado 2), incluidos duplicados entre sí
  (`Prop_Cable_3_optimizado` = `Prop_Cable_3_v3_quality`, `pizarra_optimizado` = `pizarra_v3_quality_2` en
  triángulos; `armariLab_v3_quality_2` frente a `_v3_quality`).
- Archivos de aspecto temporal: `assets/models/Untitled.obj/.mtl` y `Untitled_v3_lossless.obj`,
  `chair_weld.obj`, `chair_v3_lossless.obj` (sin `.mtl`), y los `.blend` de `assets/models/` (`Armari`, `Lampara`,
  `TaulaRara`). No se han eliminado; decide el equipo.
- Los `.obj` de `assets/` se copian a `bin/assets`; las variantes no usadas aumentan el tamaño de la copia y del
  paquete salvo que se excluyan (ver `tools/package_quest_assets.py`, que solo empaqueta lo referenciado).

## 4. SceneLoaderTests (pendiente con el equipo)

Falla una aserción que **ya fallaba en `origin/master` (332f5c6)**: «la green keycard está configurada en el JSON
junto al frasco químico» (`tests/SceneLoaderTests.cpp`, ~línea 384). El test exige que `obj_keycard` y
`obj_Glassware` tengan la misma posición; en `assets/scenes/aula_informatica_calibrada.json` están en
(-9.60, -0.67, -2.20) y (-9.36, -0.67, -2.11). La escena se movió en el commit `6e0c603`. No se ha modificado
ni la posición ni la lógica de juego: hay que decidir si el test o la escena son los correctos. La corrección de
`bccff34` (intensidades de luminarias) sí está integrada y esa aserción ya pasa.
