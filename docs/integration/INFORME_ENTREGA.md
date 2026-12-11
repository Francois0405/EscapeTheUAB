# Informe de integración — presentación 18-12-2026

Rama: `integration/presentation-prep` (local, **sin push**). Commit inicial: `bd49174`
(`origin/feat/dualshock4-integration`). Commit final: ver `git log -1`.

## Ramas integradas
- `feat/dualshock4-integration` (base).
- `origin/feat/story-progression` — merge; conflicto en `AudioManager.cpp` (se conservan ambos includes y ambos bloques de apagado).
- `origin/puzzle3` — merge; conflictos en `src/CMakeLists.txt`, `InteractionRuntime.h`, `InteractionAdapters.cpp` y el JSON de escena (objetos añadidos al final por ambos lados; 227 ids únicos).
- `origin/master` ya estaba contenido (`a491d37`). `origin/pending-puzzle3` **no se integra**: es un WIP antiguo superseded por `puzzle3`.

## Cambios funcionales
- Puzzle 3: dispositivo `obj_puzzle3_microondas` + teclado de código (4695; solo desde que la mancha está limpia), objetivos nuevos, marcador cian del dispositivo, líneas de Hirity `puzzle3.code_found`/`puzzle3.solved`.
- Navegación: A* sobre rejilla de 0,10 m generada de la escena; carteles-flecha pegados a paredes en nudos de decisión, puertas y destino; ajuste «Ayuda de orientación» (desactivada / solo marcadores / flechas en paredes, por defecto flechas); tecla H pide ayuda. Solo activa tras descubrir a Hirity, en partida offline de escritorio.
- Tests: ver abajo; se actualizaron 3 expectativas obsoletas de tests (llave junto al matraz, mapas normales ≥54, rayo de puerta por la hoja) con justificación en el commit `9f92306`.

## Sistema de rutas
`NavMap` (cajas orientadas y huecos de paredes) → `NavGrid` (A*, 8 vecinos sin cortar esquinas, simplificación por línea de vista, puertas bloqueables) → `SignPlanner` (candidatos en caras de pared, restricciones de longitud, altura libre, distancia a puertas/ventanas, visibilidad desde 4 m, puntuación por orientación). Lógica pura, sin GL, probada en `NavigationTests`. Recalcula al cambiar de objetivo, desviarse >1,6 m o fallar, nunca por frame. Render: pasada de decals existente; sin luces dinámicas.

## Destinos
Puzzle→`obj_tauler`; llave→`obj_llave_puzle1`; escoba→`obj_escoba`; mancha→`obj_mancha_sangre`; código→`obj_puzzle3_microondas`. «Escapar» no tiene destino: la salida/fin de partida aún no existe en el juego (docs/FIN_DE_PARTIDA.md); no se inventa dirección.

## Verificación
- Debug: compilación OK; ctest 54/54 (incluye `CodeLockTests`, `NavigationTests`).
- Release: compilación completa OK (434 pasos, ejecutable y tests enlazados). ctest en Release no ejecutado.
- Capturas reales de carteles/rutas generadas con el script de desarrollo (`ENTORNVGI_UI_PAD_SCRIPT` + `ENTORNVGI_UI_CAPTURE`, comandos `tp`/`do`).

## Ejecución
`pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug` ; tests: `ctest --test-dir build/windows-debug --output-on-failure`.
Recorrido recomendado: intro → descubrir a Hirity → tablero deslizante (flechas) → llave → escoba → limpiar mancha → microondas (teclado 4695).

## Limitaciones y pendientes (honestos)
- **Sin validar físicamente** en esta fase: mando DS4, VR, pantalla 4K/DPI, multijugador LAN.
- Puzzle 3 y objetivos nuevos solo offline (sin sincronización de red inventada). En VR no se puede teclear el código.
- Carteles no están en el renderizador Quest (sin pasada de decals); marcadores sí donde existían antes.
- El radio del agente en la rejilla es 0,20 m (cápsula real 0,25): rutas ligeramente optimistas en pasos estrechos.
- Esquina NW del laberinto inalcanzable en la rejilla.
- **No realizado en este ciclo por alcance:** rediseño visual del panel de misiones, auditoría de audio exhaustiva (se revisó que los servidores ya funden con proximidad —`ServerRoomMix.h`— y que el latido se suspende en pausa), compilación macOS/Quest (ver sección V9: el código Quest está escrito pero NO compilado).
- Grabaciones por hacer: `GRABACIONES_PENDIENTES.md`.

## HIRITY CORRUPTION V9 (infección orgánica de la sala de servidores)
Sustituye por completo a V8 (venas de suelo, `uServerCorruptionTime`): no queda código V8 y nunca conviven (`InfectionTests`).

**Servidores.** Séptimo rack `obj_servers_6` (mismo modelo/escala/rotación/física), x = 6.2, 5.4917, …, 1.95 (paso 0.7083 m, hueco ≈ 11 cm), `ServerActivity::RackCount = 7`, LEDs en los 7; el audio (`EnvironmentAudio.h`) usa la misma lista y la fuente sigue siendo la media de racks (sin fuentes duplicadas). `ServerRoomTests`.

**Generador offline reproducible.** `python tools/hirity_infection/generate.py` (config versionada `tools/hirity_infection/config.json`, semilla 2307; `--preview`, `--no-write`, `--out-dir`). Inspirado en colonización del espacio: 6 raíces principales (en racks 0,1,3,4,5,6), 33 secundarias, ≈360 terciarias, atractores irregulares por superficie (techo, paredes, suelo, frente/tapa/lados de rack), competencia por distancia de muerte, ramificación asimétrica, radios por modelo de tubería, exclusión de puerta, ventanas, rótulo, flechas y luminaria. Reparto de longitud: techo 31 % / paredes 34 % / racks 20 % / suelo 15 % (objetivo 35/30/20/15). Salidas: `infection_roots.bin` (≈9.8 k triángulos, 22 cadenas 3D, 4 sectores), `infection_mask.png` (atlas 2048², canales R cobertura oscura, G núcleo emisivo, B tiempo de aparición, A fase de pulso; textura de datos, no sRGB) y `src/rendering/InfectionLayout.h`. La puerta no concentra expansión (<15 % de los nodos a 1,2 m; `test_hirity_infection.py`).

**Render.** Híbrido: máscaras de superficie en el shader Phong de escritorio (solo 14 receptores: suelo, techo, paredes de la sala y 7 racks; el resto de objetos mantiene `uInfectionTime = 0`) + raíces 3D de 6 lados que aparecen por shader (sin reconstruir malla, sectores con frustum culling, ≤ 4 draw calls). Sin luces dinámicas, sin colisionadores. Quest reutiliza el mismo texto GLSL (comprobado por test) y las mismas tablas/colores.

**Progresión cromática.** Solo depende de `runClock.Elapsed()` (vía `ServerActivity::SetTime`; no hay segundo temporizador): verde #34CE68 → lila #A45CF1 con smoothstep 120→420 s y variación espacial de ±35 s; crecimiento monótono; se detiene en pausa y se reinicia con la partida. `hirity_core_violet_light` (mismo id) arranca verde y evoluciona a lila (luz y malla emisiva) sin re-hornear (las rejillas de visibilidad/rebote no dependen del color).

**Hirity.** `HiritiDirector::ConsumeAnomalyEvents()` cuenta eventos reales (líneas scared/pain/disturbing/angry y cues `damage.short/long`). `ActivityEnvelope`: hablar = pulso moderado, evento de angustia = salto breve con caída suave; nunca mueve ni reinicia la expansión. **No existen estados «procesando/error» en Hirity y no se han inventado.** Lógica DS4 sin cambios.

**Vista previa.** `ENTORNVGI_SERVER_CORRUPTION_PREVIEW=0|60|120|240|420|600` (o lista) y, en el script de desarrollo, `do infection N` (negativo lo desactiva). No toca el reloj real.

**Evidencia (real, escritorio Debug, script de desarrollo).** `docs/integration/hirity_v9/progresion_{door,inside,ceiling,corridor}.jpg`: estados 0/60/120/240/420/600 s (fila a fila izq→der). Con la puerta cerrada desde el pasillo no se ve nada de la infección.

**Pruebas automáticas.** ctest Debug 57/57 (nuevos: `ServerRoomTests`, `InfectionTests` —región/uniform/contrato de reloj, ausencia de V8, límites de triángulos, compilación GL de shaders—, `HirityInfectionGeneratorTests` —determinismo, 5–7 raíces, 20–35 secundarias, superficies válidas, monotonía, fases—); `tests/test_package_quest_assets.py` y `test_quest_environment.py` OK. Release compila; ctest en Release no ejecutado.

**Rendimiento** (Release, 1920×1080, escena de servidores, 2 repeticiones, `ENTORNVGI_BENCH_POSE`, `resize_1920x1080`): CPU de escena 0,727 ms (0 s) vs 0,727 ms (420 s) vs 0,727 ms (600 s); GPU de escena 0,795 → 0,798 → 0,798 ms (≈ +0,4 %, dentro del ruido); draw calls de la métrica 96 en los tres (no cuenta las ≤ 4 de las raíces). Línea base = V9 sin activar; no se midió V8 aparte. Coste añadido: 7.º rack ≈ 12 k tris + raíces ≤ 9.8 k tris.

**Limitaciones y pendientes (no validados).**
- **Quest: el código está escrito (`QuestShaderSources.h`, `QuestSceneRenderer.cpp`, `QuestEntry.cpp`, empaquetado) pero NO se ha compilado con el NDK ni ejecutado en visor**; solo hay tests de texto/anclajes. XR visible, rendimiento Quest y coordenadas juego↔XR de las raíces sin comprobar. En Quest el pulso por habla depende de que los subtítulos estén activos.
- Sin validación humana del aspecto: en el techo las ramas finas pueden recordar a rayos/venas eléctricas; el grosor y brillo se ajustan en `config.json` (`raster`, `radius`) y se regenera con el comando anterior.
- No se midió audio con 7 racks en ejecución (solo código/tests); sin variaciones de ambiente nuevas.
- Mando DS4, VR, 4K/DPI y LAN siguen sin validación física.
- `retro_settings.ini` y similares se restauraron desde copia tras las pruebas con script.
