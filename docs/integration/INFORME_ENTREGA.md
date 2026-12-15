# Informe de integración — presentación 18-12-2026

Rama: `integration/presentation-prep` (local, **sin push**). Commit inicial: `bd49174`
(`origin/feat/dualshock4-integration`). Commit final: ver `git log -1`.

## Ramas integradas
- `feat/dualshock4-integration` (base).
- `origin/feat/story-progression` — merge; conflicto en `AudioManager.cpp` (se conservan ambos includes y ambos bloques de apagado).
- `origin/puzzle3` — merge; conflictos en `src/CMakeLists.txt`, `InteractionRuntime.h`, `InteractionAdapters.cpp` y el JSON de escena (objetos añadidos al final por ambos lados; 227 ids únicos).
- `origin/master` ya estaba contenido (`a491d37`). `origin/pending-puzzle3` **no se integra**: es un WIP antiguo superseded por `puzzle3`.

## Cambios funcionales
- Puzzle 3: `lab_safe` + teclado de código (4695; solo desde que la mancha está limpia); al acertarlo se abre la caja fuerte y aparece `obj_water`. Se retiró el localizador HUD; se conservan las líneas de Hirity `puzzle3.code_found`/`puzzle3.solved`.
- Navegación: A* sobre rejilla de 0,10 m generada de la escena; carteles-flecha pegados a paredes en nudos de decisión, puertas y destino; ajuste «Ayuda de orientación» (desactivada / solo marcadores / flechas en paredes, por defecto flechas); tecla H pide ayuda. Solo activa tras descubrir a Hirity, en partida offline de escritorio.
- Tests: ver abajo; se actualizaron 3 expectativas obsoletas de tests (llave junto al matraz, mapas normales ≥54, rayo de puerta por la hoja) con justificación en el commit `9f92306`.

## Sistema de rutas
`NavMap` (cajas orientadas y huecos de paredes) → `NavGrid` (A*, 8 vecinos sin cortar esquinas, simplificación por línea de vista, puertas bloqueables) → `SignPlanner` (candidatos en caras de pared, restricciones de longitud, altura libre, distancia a puertas/ventanas, visibilidad desde 4 m, puntuación por orientación). Lógica pura, sin GL, probada en `NavigationTests`. Recalcula al cambiar de objetivo, desviarse >1,6 m o fallar, nunca por frame. Render: pasada de decals existente; sin luces dinámicas.

## Destinos
Puzzle→`obj_tauler`; llave→`obj_llave_puzle1`; escoba→`obj_escoba`; mancha→`obj_mancha_sangre`; código→`lab_safe`. «Escapar» no tiene destino: la salida/fin de partida aún no existe en el juego (docs/FIN_DE_PARTIDA.md); no se inventa dirección.

## Verificación
- Base anterior a la sustitución: Debug 54/54; Release compilado, sin ctest.
- Sustitución de la caja fuerte: compilación Debug OK; batería enfocada 8/9 y pruebas adicionales de editor/UI 5/5. `BroomPuzzleTests`, interacción compartida, puertas, red, navegación, código, pieza oculta, editor y UI pasan. `SceneLoaderTests` falla en las comprobaciones existentes de la tarjeta verde y el frasco químico; no se ha verificado si fallaban en la base anterior. No se ejecutaron CTest completo, Release ni validación visual manual; Quest no se pudo compilar porque faltan JDK y Android SDK en el entorno.
- Capturas reales de carteles/rutas generadas con el script de desarrollo (`ENTORNVGI_UI_PAD_SCRIPT` + `ENTORNVGI_UI_CAPTURE`, comandos `tp`/`do`).

## Ejecución
`pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug` ; tests: `ctest --test-dir build/windows-debug --output-on-failure`.
Recorrido recomendado: intro → descubrir a Hirity → tablero deslizante (flechas) → llave → escoba → limpiar mancha → caja fuerte (teclado 4695).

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

## Cambios locales de `integration/presentation-prep` (11-12-2026)

Las flechas y su planificación quedaron en `55123ec`; reloj, seguridad VR, audio y cordura, en `d6c20d4`; hápticos de servidores, en `729ca62`; tutorial con modelos de mando, en `16fe202`. Todo permanece local en `integration/presentation-prep`; no se ha publicado ni integrado en `master`.

**Replicación del reloj.** El evento fiable `kEvRelojPartida` (0x0140) transmite tiempo activo y resultado cada 250 ms; el host también entrega el último estado al entrar un peer tardío. Los clientes aplican el reloj autoritativo. Las poses, puertas y estados físicos de objetos siguen por ENet y sus rutas de autoridad existentes; no se sustituyó el protocolo. No se sincronizan la cordura individual, el estado/expresiones de Hirity ni la progresión del puzzle 3. La suite `NetJuegoTests` y `ENetLoopbackTests` pasan en Debug/Release, pero no prueban todas las combinaciones reales host/cliente VR, dos visores, LAN/Tailscale ni reconexión entre dispositivos.

**Colisión de cabeza en Quest.** Se añadió una consulta Bullet de proximidad alrededor de la pose real de la cabeza y un fundido de seguridad acotado, sin mover la pose ni cambiar FOV/proyección. Se corrigió el filtro de la consulta para usar `DefaultFilter`. El desplazamiento por joystick conserva el controlador físico existente. No está validado con geometría ni visor real. La consulta de cabeza es una protección visual: no impide que la pose de escala de habitación cruce una pared ni cambia la posición/cápsula autorizada por el host.

**Audio, servidores y cordura.** Se añadió ducking suave de 7,5 dB con ataque de 200 ms y recuperación de 600 ms para viento, música ambiental, zumbido de lámparas y servidores; se deja intacta la salida de Hirity/DS4. El zumbido de lámpara baja 15 dB. Mediciones RMS/pico de los WAV fuente con FFmpeg: lámpara −23,0/−16,9 dBFS; ventiladores −15,9/−3,9; viento −21,4/−8,0; puerta abrir −21,8/−1,7; puerta cerrar −19,6/−1,1; latido −14,7/−1,7. No son mediciones de mezcla reproducida ni demuestran ausencia de clipping en todas las rutas. El ambiente de los siete racks sigue siendo una sola voz espacial y ahora escala de −9 dB al nivel máximo existente durante 0–600 s, con pitch 0,95–1,15. La cordura mantiene su base de 900 s y deteriora x3–x8 dentro de los límites geométricos de la sala; exposición local separada decae en 1,2 s y el efecto visual de escritorio se aplica al escenario antes de la UI. Quest limita el cambio a una viñeta compatible con confort. Falta validar niveles mediante escucha y ejecución.

**Flechas de sangre.** Se añadieron cuatro PNG RGBA originales de 512×512 y el planificador restringe colocaciones a paredes identificadas como interiores del laberinto. El adaptador solo las solicita cuando jugador y destino están dentro de la huella del laberinto. Las texturas son decals no emisivos; no se modificó la mancha del puzzle 3. La navegación actual es offline/de escritorio y el renderizador Quest no muestra estas marcas. Los objetivos universitarios quedan fuera de la huella, por lo que no reciben flechas. La ruta y visibilidad deben validarse en el juego.

**Hápticos de servidores.** `ServerRoomHaptics.h` usa los límites de la sala ya compartidos con el audio y cordura, comprueba distancia horizontal a los racks y no produce efecto fuera de la sala, a 2 m o más, en pausa ni con el juego inactivo. La intensidad crece suavemente con el reloj de infección. DS4 respeta las prioridades existentes y limita motores a 52/24; Quest envía pulsos de 55 ms como máximo cada 320 ms y usa ambos mandos. No hay camera shake en VR. `ServerRoomTests` y `DualShock4EffectsTests` pasan. Falta medir la sensación en hardware.

**Tutorial Quest.** El commit `16fe202` añade modelos 3D procedurales propios, anclados a las poses OpenXR reales y con el control de la etapa actual resaltado. El HUD acompaña con instrucciones de mover, girar, interactuar, agarrar, lanzar, pausar, confirmar/volver, linterna y objetivos. No se empaquetó un modelo de terceros. La compilación ARM64 incluye esta fuente. Los modelos y etiquetas aún no se inspeccionaron dentro del visor; no hay captura visual ni prueba física de las asignaciones.

**Resolución del bloqueo de compilación.** No había procesos de build anteriores al comenzar. `run-windows.ps1` inicializó Developer PowerShell y CMake configuró `build/windows-debug` correctamente, pero Ninja permaneció más de 40 s sin salida ni invocar `cl.exe`; se detuvo solo esa sesión. Como diagnóstico aislado se configuró el generador Visual Studio 2026 en `build/windows-vs-diagnostic`, reutilizando `build/windows-debug/vcpkg_installed` y con instalación de manifest desactivada. Un build serial directo de `ALL_BUILD.vcxproj` con MSBuild (`/m:1 /nodeReuse:false`) completó Debug y Release. Así queda verificado que MSVC y las dependencias disponibles compilan el código; la causa concreta del cuelgue de Ninja no quedó aislada. El intento paralelo posterior mostró solo `Checking File Globs` y dejó nodos MSBuild residentes; se cerraron exclusivamente los 30 nodos creados por ese intento.

**Build y CTest.** La compilación completa de `ALL_BUILD.vcxproj` terminó en Debug y Release con 0 errores/advertencias. CTest ejecutó 57 pruebas en cada configuración: 56/57 pasaron. En ambos casos falló únicamente `HirityInfectionGeneratorTests.test_writers_reproduce_the_committed_files`: el proceso Python hijo recibe `PermissionError` escribiendo en `TemporaryDirectory` y su cleanup falla en `chmod`. Cambiar `TEMP/TMP` a rutas permitidas no lo corrige. La ejecución directa del generador reprodujo los tres archivos y hashes esperados. Los tests C++/runtime pasan; no se cambió el test para eludir los permisos.

**Pendiente crítico antes de cerrar.** El APK Quest compila ARM64 desde el checkout integrado y se verificó el paquete de assets, pero no se instaló ni ejecutó en un visor; el modelo tutorial y la viñeta de cordura no tienen revisión visual. Quest aún no renderiza las flechas de sangre. El puzzle 3 y el estado/expresiones de Hirity no están sincronizados entre clientes; faltan pruebas reales de host VR, dos clientes VR, cliente tardío, desconexión/reconexión y LAN/Tailscale. El fundido de cabeza es solo protección visual: no evita que el desplazamiento físico de escala de habitación cruce una pared; la locomoción por joystick sí pasa por el controlador Bullet existente. Los niveles de audio requieren escucha; no se midió una mezcla en ejecución. No hay compilación macOS en esta máquina.

**Artefacto Android de recuperación.** `build/quest-artifacts/app-local-debug-integration-presentation-prep-16fe202.apk` se conserva junto con los APK históricos. Coincide con `android/app/build/outputs/apk/local/debug/app-local-debug.apk`: 45,811,770 bytes, SHA-256 `782161921C3A205D016703ACA2D06F9EA8B53726702773A4BC4F9EC67F116437`; la firma APK v2 se verificó. El bundle de recursos informado por el empaquetador contiene 321 archivos, 46,610,593 bytes, SHA-256 `6026b4bc71bc8e2b0d1761c9c86c5ddf3181b5463f29e144b359a0f921dd5e5f`. El APK es un build local de prueba; no acredita instalación ni ejecución en Quest.

**Límite del etiquetado del build Android.** El CMake cacheado imprimió `729ca62` como commit en la pantalla de versión, aunque el código fuente del tutorial de `16fe202` ya estaba presente al compilar. El hash del APK identifica el artefacto con precisión; no usar la etiqueta interna para atribuir este APK a un único commit. No se repitió la configuración Gradle/CMake solo para cambiar esa etiqueta.

## Cierre funcional actualizado — 11-12-2026 (checkpoint `21e2757`)

Este apartado sustituye las limitaciones antiguas de las secciones anteriores cuando se contradigan con los resultados de esta validación.

**Puzle 3 autoritativo.** Commits `b9f6d2a` y `e6c01ba`. El host conserva el snapshot de escoba/limpieza/código/estado de resolución; valida las solicitudes de código y el progreso de limpieza en escritorio y Quest; los clientes aplican el estado compartido y los clientes tardíos reciben snapshot sin reproducir cues narrativos pasados. Se actualizan objetivos de escritorio y el panel de misión Quest. Tests de puzle y transporte incluidos en la suite. No se realizó partida física en visor.

**Hirity en red.** Commit `21e2757`. El host publica descubrimiento, expresión actual, objetivo de mirada y cues de diálogo aceptados. Los clientes no deciden descubrimiento ni comportamiento compartido: conservan mirada local, aplican el snapshot y reproducen cues aceptados por el host. Las solicitudes cliente se limitan a IDs del catálogo y el host las filtra por `HiritiDirector`; el snapshot para clientes tardíos recupera estado, no vuelve a reproducir diálogos anteriores. La posición física sigue en la replicación normal de objetos dinámicos. `NetJuegoTests` comprueba codecs, aceptación de cue, snapshot de Hirity y recuperación de estado para cliente tardío.

**Quest existente.** El tutorial de mandos propios sigue en `16fe202`; los hápticos de servidores siguen en `729ca62`. El cálculo usa contención de la sala, distancia a racks y reloj de infección; Quest no aplica camera shake. Código compilado en ARM64, pero tutorial y sensación háptica no se revisaron físicamente.

**Navegación de sangre — pendiente funcional.** La lógica pura `NavMap`/`NavGrid`/`SignPlanner` y el decal no emisivo de escritorio siguen disponibles, pero `NavigationAdapters` excluye sesiones online y OpenXR. No se habilitó un plan local en Quest: produciría marcas distintas al calcularse desde la posición de cada cliente. Falta un snapshot autoritativo y persistente de colocaciones/objetivo del host, además de la pasada GLES Quest con las cuatro texturas. Por tanto, las flechas no están disponibles en Quest ni en multijugador; no se declara corregido ese bloque.

**Validación Windows.** Compilación completa `ALL_BUILD` en MSVC Debug y Release. CTest: 57/57 Debug y 57/57 Release. Para el test de generador Python se configuró `ESCAPETHEUAB_TEST_TMPDIR` en un directorio aislado bajo chat-scratch; el test pasó sin tocar ACL globales ni deshabilitar pruebas. `NetJuegoTests` se ejecutó focalizadamente además de la suite.

**APK Quest.** Compilación incremental Android ARM64 completada con SDK/NDK/Gradle y cachés existentes; empaquetador/verificador informó 321 recursos y bundle SHA-256 `6026b4bc71bc8e2b0d1761c9c86c5ddf3181b5463f29e144b359a0f921dd5e5f`. Artefacto conservado en `build/quest-artifacts/app-local-debug-integration-presentation-prep-21e2757.apk`, 45,837,730 bytes, SHA-256 `DEFA571A4D7BAD8F9C09665F6697B24DCD23787CE7DDA047157D97055764CA83`. No se instaló ni ejecutó porque no había visor autorizado/conectado durante esta validación.

**Pendiente de hardware.** Probar host escritorio + Quest y cliente tardío; verificar código del puzle 3, diálogo único, expresión de Hirity, puertas/objetos, tutorial y hápticos. Las suites automáticas y el build ARM64 no sustituyen esa prueba. También faltan las flechas Quest/multijugador descritas arriba, compilación macOS y revisión visual en visor. No se hizo push ni merge a master.

## Ajustes derivados de feedback de jugadores — 11-12-2026

**Cordura.** Explorar fuera de servidores ya no deteriora la cordura. Dentro del volumen físico compartido con EnvironmentAudio se conserva la base de 900 s y el factor de infección x3–x8. Salir detiene la pérdida adicional y conserva la cordura acumulada; la exposición local se desvanece. El latido ahora está limitado a 58–92 BPM y baja durante voz de Hirity. Los glitches/mensajes permanentes no se generan en juego normal. Resolver los puzles 1 o 3 produce un pulso visual breve (4 s, ataque de 350 ms y desvanecimiento); el host publica un evento fiable una vez y no lo incluye en snapshots. La cordura se mantiene individual por jugador. Quest usa solo una variación ambiental leve y el mismo pulso, sin mover la pose OpenXR ni deformar FOV.

**Laberinto y aula.** Se elevaron de 6,0 a 7,2 las dos luminarias periféricas elegidas; las otras luminarias, `indirectLighting` y la iluminación de la sala de servidores no cambiaron. Esta solución reutiliza luminarias existentes y no añade slots. Se incorporó el cartel original «Viu la UAB» con OBJ/MTL/PNG propios, material no emisivo, textura relativa y sin collider.

**Validación de este ajuste.** Build MSVC Debug y Release; CTest completo 57/57 en ambas configuraciones. Tras ampliar `SceneLoaderTests` para comprobar los dos IDs de luz y el material/textura relativos del cartel, ese test focalizado volvió a pasar en Debug y Release. `SanityTests` y `NetJuegoTests` focalizados pasan; cubren exploración sin pérdida, deterioro al exponerse, pulsos de 4 s y no repetición para clientes tardíos. El APK ARM64 se compiló incrementalmente con las herramientas/cachés ya instaladas. El empaquetador reportó 324 recursos y bundle SHA-256 `e15cae4bb9169803c1a9141a52968ffc8de1b2c9e0ae85877900aee8f06c9ff1`; el APK contiene el mapa, el modelo, el material y el PNG del cartel. APK: `android/app/build/outputs/apk/local/debug/app-local-debug.apk`, 45,840,625 bytes, SHA-256 `fb7fc15bd1418fd92d5ed9fc07267ddf7fc932d70d969682a791459b3d49edc3`.

**Validación visual y hardware pendiente.** El capturador desktop ejecutó y cargó la escena sin errores GL, pero los encuadres generados no muestran claramente el laberinto ni el cartel, así que no cuentan como validación visual de estos cambios. No hubo captura desde el visor ni prueba física Quest; la luz local, el descubrimiento de flechas de sangre y la colocación física/legibilidad del cartel deben revisarse visualmente en escritorio y Quest. No se instaló el APK. Los cambios conservan pendientes las tareas previas de replicación VR, navegación compartida, colisiones y otras validaciones LAN.

## Regresión de compilación en `SanityTests.cpp` — 11-12-2026

**Causa raíz corregida.** El commit `9f117c5` añadió al final de `tests/SanityTests.cpp` los dos caracteres literales `\n` después de la llave de cierre, además de dejar el archivo sin salto de línea final. MSVC los interpreta como una secuencia de escape fuera de contexto y reporta C2017/C1004. Se eliminó únicamente esa línea; no se quitó ni debilitó ninguna aserción.

**Relación con la validación previa.** El historial confirma que el texto inválido ya formaba parte de `9f117c5`, mientras que el informe anterior afirmaba 57/57. Por eso esos resultados no demuestran que se compilara este contenido fuente. En el directorio habitual Ninja considera `SanityTests.cpp.obj` sucio porque la información de dependencias almacenada no corresponde al archivo actual. No puede determinarse solo con las marcas de tiempo si el informe anterior ejecutó binarios obsoletos o usó otra copia del fuente; no se atribuyen aquí resultados a binarios antiguos.

**Comprobación de fuente actual.** Con el Developer Shell x64 de Visual Studio, se compiló manualmente el archivo actual con los flags Debug generados por CMake, se enlazó `build/windows-debug/tests/SanityTests.exe` y el ejecutable recién creado terminó con código 0. Después, `ctest --test-dir build/windows-debug --output-on-failure -R SanityTests` pasó 1/1. Es una comprobación focalizada del fuente corregido, no sustituye la compilación Ninja requerida ni CTest completo.

**Bloqueo de validación oficial.** `run-windows.ps1 -Configuration Debug -NoRun` configuró `build/windows-debug` con Ninja y MSVC x64, pero la compilación no avanzó ni terminó dentro del límite de observación. Ninja también se detuvo al compilar el target focalizado. Se reprodujo el bloqueo con un proyecto C++ mínimo de diagnóstico en `build/ninja-probe/build`: CMake quedó en “Detecting CXX compiler ABI info” después de generar el objeto temporal. En Release, la primera configuración intentó extraer CMake 4.4.0 en `%LOCALAPPDATA%` y recibió `Access is denied`; se encontró una copia 4.4.0 ya existente en una carpeta anidada. La configuración de `build/windows-release` terminó al reutilizar `build/windows-debug/vcpkg_installed` con `VCPKG_MANIFEST_INSTALL=OFF`, pero `run-windows.ps1 -Configuration Release -NoRun` se detuvo en `[0/2] Re-checking globbed directories` y se interrumpió tras 25 s. Esto apunta a un bloqueo del flujo CMake/Ninja/MSVC de este entorno, separado del error de sintaxis; su causa interna no quedó aislada. Los intentos se interrumpieron de forma controlada y no se ejecutó el juego antiguo.

**Estado de aceptación de esta fase.** La corrección de fuente está aplicada y el test focalizado compilado/enlazado manualmente pasa. La compilación completa y CTest fresco en `build/windows-debug` y `build/windows-release`, y el arranque a través de `run-windows.cmd`, siguen sin validar. En consecuencia, no se declara superada la fase obligatoria ni se continúa con cambios funcionales hasta resolver el bloqueo del build oficial.

## Continuación autónoma desde `3c06160` — 12-12-2026

Esta sección continúa el trabajo posterior al checkpoint anterior y prevalece sobre la frase histórica anterior que decía detener los cambios mientras Ninja estuviera bloqueado. Rama `integration/presentation-prep`; HEAD de esta actualización: `e426438`. No se hizo push, merge a `master`, ni se retiraron ramas/worktrees.

### Cambios guardados

- `ead28d6` — al reconstruir Bullet, conserva el historial del puzle deslizante al inicializarlo, distingue cuerpos cinemáticos de dinámicos incluso deshabilitados y restaura estados de puzles 2/3 en la escena desktop/Quest. Se corrigieron dos expectativas erróneas en tests de movimientos.
- `36b0bd2` — alinea el panel multijugador centrado debajo del título cinematográfico, limita su tamaño a la pantalla lógica disponible y conserva su anclaje lateral durante el juego.
- `c556198`, `f7792e1`, `86ea4bb` — reutiliza la introducción existente del móvil para jugadores desktop de sesiones nuevas; congela el reloj durante esa secuencia; difiere la introducción de un cliente hasta recibir el reloj autoritativo y omite la secuencia para un cliente tardío con tiempo de host ya transcurrido. El cliente no controla el mundo antes de que el reloj indique inicio del host. OpenXR no recibe movimientos de cámara de escritorio.
- `ac0a3f7` — desktop crea también el objeto lógico de escoba/código en clientes para aplicar los snapshots existentes sobre la réplica cinemática.
- `e426438` — al salir del estado OpenXR enfocado, invalida el inicio de frame y la muestra anterior para no contar la suspensión del SO como duración de un frame.

### Validación efectuada en esta continuación

| Área | Código implementado | Código compilado | Pruebas ejecutadas | Resultado / límite |
|---|---|---|---|---|
| Puzles y Bullet | Restauración entre reconstrucciones; lógica de escoba en cliente desktop | MSBuild de `BroomPuzzleTests` y sus dependencias | `BroomPuzzleTests`, `SharedInteractionRuntimeTests`, `NetJuegoTests`, `ENetLoopbackTests` | Focalizadas: pasan. Loopback no equivale a LAN física. |
| Inicio y reloj | Presentación inicial, cliente tardío y bloqueo hasta señal del host | MSBuild `ClCompile` Debug del proyecto desktop y `IntroSequenceTests`/`NetJuegoTests` | Ambos ejecutables focalizados | Pasan; no se ejecutó el juego ni una sesión multipuesto física. |
| Menú multijugador | Panel alineado con el título y escalado acotado | MSBuild `ClCompile` incluye `CinematicMenu.cpp`, `NetworkPanels.cpp`, `RuntimeUi.cpp` | `EscalaUITests` recién compilado | Pasa la fórmula de escala; no se hizo captura visual 1080p/1440p/4K ni QA de navegación en pantalla. |
| Launcher Quest | Infraestructura heredada, sin cambios nuevos | No aplica | `python tools/quest.py --self-test` (7/7); `run-quest.cmd --doctor` | Pasa; doctor confirmó SDK U:, JDK 17 local y vcpkg D:. No construyó ni tocó ADB. |
| Rendimiento Quest | Reset de referencias temporales al perder foco OpenXR | No compilado con NDK | Sin test Android | Solo revisión de código. |
| Validación completa | — | No se enlazó el juego completo en esta continuación | No se ejecutó CTest completo Debug/Release | MSBuild se usó como compilación focalizada alternativa; los resultados previos 57/57 pertenecen al estado documentado en la sección anterior, no a estos cambios nuevos. |

### Bloqueos y P0 todavía abiertos

- **Android/Quest:** `run-quest.cmd --build-only` sigue fallando antes de compilar por acceso denegado al `.lck` del wrapper Gradle en `%USERPROFILE%\.gradle\wrapper\dists\gradle-8.7-bin`. Invocar el Gradle cacheado también falla al crear `native-platform.dll.lock`. Un `GRADLE_USER_HOME` aislado arranca Gradle 8.7, pero en modo offline no encuentra Android Gradle Plugin 8.6.1 en el caché de dependencias. No se cambiaron ACL, instalaciones globales ni se reinstalaron paquetes; tampoco se instaló un APK antiguo. El cambio de temporizador Quest no está compilado ni empaquetado.
- **Puzle químico:** sigue sin protocolo de estado/solicitudes de host; las interacciones online están deshabilitadas y los clientes desktop/Quest no tienen una réplica interactiva del puzle. La restauración local durante reconstrucción no equivale a sincronización entre jugadores.
- **Flechas de sangre:** `NavigationAdapters` aún deshabilita su actualización en red y OpenXR. Quest sigue sin pasada GLES para las cuatro texturas; no hay colocaciones persistentes autoritativas ni prueba estereoscópica.
- **Lobby/fin/reconexión:** el reloj autoritativo ahora impide que el cliente juegue antes del host y los clientes tardíos omiten la introducción cuando reciben tiempo transcurrido. No existe aún una fase explícita de sala de espera con botón autoritativo compartido; victoria/derrota compartida y partida LAN completa no se probaron.
- **Físico y visual:** no hubo visor accesible durante esta continuación. No se validaron colisiones al caminar físicamente, interacción a través de puertas, reloj de muñeca, flechas, tutorial, hápticos ni modelos del menú. No se obtuvieron capturas nuevas.

### Estado de aceptación

Los checkpoints de escritorio descritos arriba están guardados en commits locales y sus pruebas focalizadas pasan. La misión solicitada **no está cerrada**: la sincronización del puzle químico, las flechas de sangre Quest/LAN, el APK ARM64 actualizado, la sala de espera real y la validación visual/física siguen pendientes. No se declara compilación Android, CTest completo nuevo, validación 4K visual ni partida física superadas.

## Continuación autónoma: integración de sesión y APK candidato — 13-12-2026

Rama `integration/presentation-prep`; HEAD validado `262fabccd4c6c139bedf177ba123e8495fee8fcd` (`262fabc`). Trabajo local, sin push ni merge a `master`. `origin/master` revisado en `24fae84`; no se mezcló por el historial divergente. El vaso de agua de ese commit aún requiere integración con la condición de salida que confirme Francho.

### Cambios guardados

- `3ef878f`: empaqueta las cuatro texturas originales de flechas de sangre en Quest y añade test del empaquetador.
- `128c315`: aviso de linterna al recoger el móvil desktop, adaptado a teclado/DS4, sonido `phone_vibration.wav`, una vez por partida. Quest nativo no tiene esta introducción desktop.
- `139c47c`: volumen master inicial predeterminado al 50 %; las preferencias guardadas mantienen precedencia.
- `daf3523`: exposición y hápticos Quest toman la posición de los pies dentro del volumen de servidores; test de regresión.
- `c2dfbf0`: fases `Waiting`, `Intro`, `Active`, `Finished`; sala de espera y comienzo explícito del host; reloj autoritativo; snapshots de fase para clientes tardíos.
- `8ed9b2a`: Hirity interpola el color de la progresión V9 de `#34CE68` a `#A45CF1` en desktop/Quest sin editar texturas originales.
- `262fabc`: el jugador online no puede saltar la sala de espera con el inicio individual `JUGAR`.

### Protocolo

Se añadió el evento fiable `0x0141` y el protocolo pasó de v2 a v3. `0x0140` solo comunica reloj/resultado y no puede distinguir de forma inequívoca sala de espera de introducción con tiempo cero. Reutilizar ese bit produce estados ambiguos. La decisión está en `docs/SESSION_PHASE_PROTOCOL_V3.md`. Peers v2 se rechazan explícitamente; el resto de ENet, IDs, fingerprints y mensajes no cambió. Los anfitriones y clientes deben reconstruirse en la misma versión. No se verificó la transición en una sesión física.

### P0 previos: estado comprobado en el HEAD actual

- **Puzle químico:** `NetworkGame` transporta snapshot de estado y solicitudes de acción; los clientes solicitan y el host valida/aplica y publica el resultado. `NetJuegoTests` y `ENetLoopbackTests` cubren estado, solicitudes acotadas, dos clientes y snapshot tardío en loopback. La compilación Windows y ARM64 del APK actual incluye estos cambios. Falta QA físico y recorrer todos los ingredientes/transformaciones en LAN real.
- **Flechas:** `NavigationAdapters` prepara una ruta estable con NavGrid/SignPlanner desde la geometría compartida. Quest tiene pasada GLES propia que carga las mismas cuatro texturas empaquetadas, aplica luz ambiental/linterna y prueba de profundidad/offset. Esto está en el APK ARM64 compilado. No se validó visibilidad estereoscópica ni oclusión en un visor; la captura de este turno no muestra el laberinto. Las posiciones son deterministas a partir de la escena, mientras el subconjunto revelado sigue la posición local del jugador.
- **Lobby/intro/reloj:** código de protocolo v3 compila en Debug/Release y la transición/late join pasa tests de `NetJuegoTests` y loopback. No hay sesión física ni prueba de victoria/derrota compartida completa.
- **Reloj, colisiones y menú:** commits previos conservados; compilación actual completa. La captura de este turno es solo el menú principal a resolución framebuffer 3840×1061 y no verifica 4K/DPI del panel multijugador. Las colisiones de escala física y protección VR siguen requiriendo visor.

### Validación de este HEAD

| Configuración | Compilación | Tests ejecutados | Resultado |
|---|---|---|---|
| Windows Debug | Build completo CMake/MSBuild, generador Visual Studio, MSVC 14.51.36231, `build/windows-vs-diagnostic` | CTest completo, binarios recién compilados | 57/57, 99,39 s |
| Windows Release | Mismo directorio/toolchain, todos los targets | CTest completo, binarios recién compilados | 57/57, 26,35 s |
| ENet | `NetJuegoTests` y transporte real loopback | Incluidos en ambas suites | Pasan; loopback no demuestra LAN/Tailscale |
| Quest | Gradle 8.7 `--offline`, SDK/NDK/cachés existentes | `tools/quest.py --self-test` 7/7; verificador APK confirma manifiesto y biblioteca ARM64 | Compilado/empaquetado, no instalado ni ejecutado en visor |

En CTest Debug se reejecutó una vez la suite tras dirigir el temporal del test Python a `build/windows-vs-diagnostic/python-test-tmp`; pasó 57/57 sin modificar ACL ni desactivar tests. La suite Release pasó 57/57.

APK candidato: `android/app/build/outputs/apk/local/debug/app-local-debug.apk`, 45.906.840 bytes, SHA-256 `3C1B37578CE9E252378A73B2F9DC4136A09F57608C62354FAB17654281B23EB3`, construido desde `262fabccd4c6c139bedf177ba123e8495fee8fcd`. Bundle: 329 archivos, SHA-256 `3f0c26edf01a0ef7694f9f580c2c1aebb35ad01a6d381c98bed03e1a0a8b3369`. Incluye las cuatro `blood_arrow_*.png` y `phone_vibration.wav`. ADB encontró `2G0YC5ZH9K0276` como `unauthorized`; no se instaló ningún APK.

Captura real del menú principal desde el ejecutable Release: `build/final-captures/menu-4k/main_menu_4k.png`; shaders cargados y métrica `gl_error=0`. El capturador solicitó 3840×2160 pero el framebuffer fue 3840×1061 por la pantalla conectada. No cuenta como validación del panel multijugador a 4K ni de escalados DPI.

### Tareas pendientes de las nueve peticiones

| Petición | Estado |
|---|---|
| Lámpara blanca sobre pizarra | Pendiente; coordinar escena, slots y sombras con Marc. |
| Fade de lámparas/servidores | Ya existen fades de proximidad, una fuente compartida para servidores, crescendo y ducking en `EnvironmentAudio`/`ServerRoomMix`; no se hizo validación auditiva física. |
| Música del menú | Falta archivo de tema original aprobado, loop/cue y derechos de uso; no existe en `assets/audio`. No se inventó ni reutilizó música incidental. |
| Hotplug DS4 Windows | Se conserva detección HID periódica y selector probado automáticamente; USB/Bluetooth y duplicación con DS4Windows no probados físicamente en este ciclo. |
| Reubicación/orientación de puzle | Pendiente de decisión y edición de escena coordinada con Marc/Jiafu; no se movieron mecánicas ni colliders a ciegas. |
| Color de Hirity V9 | Implementado, testado y compilado; falta inspección visual en Quest. |
| Cordura en servidores | Corregido cálculo Quest basado en cabeza, ahora usa pies; tests pasan. Falta verificar HUD/exposición en recorrido físico. Sin temblor artificial en VR. |
| Esqueleto y nota | Pendiente hasta confirmar con Francho la condición real de salida y con Marc la ubicación/escena. No se inventaron pistas ni requisitos. |
| Aviso del móvil | Implementado y testado en introducción desktop; Quest nativo no usa el pickup del teléfono. |

La integración no proporciona todavía una partida cooperativa física completa hasta victoria. Se necesita la condición/salida aprobada por Francho; la presencia del vaso en `origin/master` no basta para declarar el final integrado. No aparecieron nuevos commits remotos de los responsables revisados. Faltan además confirmación/grabaciones del puzle 2 de Hiro y validación de progresión de Jiafu. No se generaron capturas nuevas del laberinto, flechas, aula/cartel, Hirity o estados de cordura en esta continuación. ADB permanece sin autorización, por lo que queda pendiente instalar el APK y probar GLES/flechas/partida desde Quest.

### Comandos de validación

Desde la raíz del repo, Windows:

```powershell
.\run-windows.cmd -Configuration Debug -NoRun
ctest --test-dir build/windows-debug --output-on-failure
.\run-windows.cmd -Configuration Release -NoRun
ctest --test-dir build/windows-release -C Release --output-on-failure
```

Quest: ` .\run-quest.cmd --doctor`, compilar con ` .\run-quest.cmd --build-only`; al autorizar Developer Mode/ADB, consultar `adb devices -l` y ejecutar ` .\run-quest.cmd --device SERIAL`. El lanzador instala con `adb install -r`; ante conflicto de firma, detenerse y revisar el APK anterior. No usar reinstalación explícita si no se acepta perder datos/preferencias. LAN directa usa IP local del host y UDP 7777; Tailscale es opcional. Logs: `adb -s SERIAL logcat -c`, iniciar la app, luego `adb -s SERIAL logcat -d -s EntornVGI_quest`.

## Continuación de estabilización — 13-12-2026 (HEAD 4f967d4)

### Cambios y causa

- `3efa4a9` oculta el objetivo “Encuentra la salida” hasta que una condición de escape real lo habilite. `docs/FIN_DE_PARTIDA.md` indica que esa condición todavía no está implementada; mostrarla antes prometía una progresión que el juego no ofrece.
- La primera suite completa tras ese cambio dio 56/57: `QuestPanelModelTests` todavía esperaba el objetivo de salida permanentemente. `4f967d4` actualiza la prueba para comprobar que la salida está oculta de inicio y aparece solo con `escapeAvailable`. No se quitó ni debilitó cobertura.

### Validación reciente

| Configuración | Compilación | Tests | Resultado |
|---|---|---|---|
| Debug | `build/windows-vs-diagnostic`, CMake + MSBuild, VS generator, todos los targets incluidos `EntornVGI.exe` y tests | CTest completo, ejecutables recompilados | 57/57 superados |
| Release | Mismo directorio y toolchain, todos los targets incluidos `EntornVGI.exe` y tests | CTest completo, ejecutables recompilados | 57/57 superados, 24,69 s |
| Pruebas focalizadas | Ejecutables `QuestPanelModelTests`, `RuntimeUiTests`, `CodeLockTests` recién compilados | CTest Debug y Release | 3/3 por configuración |
| ENet | Incluido en ambas suites | `NetJuegoTests` y `ENetLoopbackTests` | Pasan; solo loopback, no LAN/Tailscale física |

El launcher Windows habitual (Ninja/MSVC) había quedado sin progreso visible en “Compilando windows-debug”; se interrumpió ese proceso propio tras espera acotada. La validación completa anterior se hizo con el generador Visual Studio y MSBuild, no con Ninja. No se afirma que el launcher Ninja haya quedado validado.

### Android, dispositivo y artefacto preservado

- `run-quest.cmd --doctor` y `tools/quest.py --self-test` (7/7) pasan. `run-quest.cmd --build-only` sigue bloqueado antes de Gradle por acceso denegado al `.lck` del wrapper compartido; no se modificaron permisos ni cachés compartidas.
- Reutilizando el Gradle 8.7, JDK 17, SDK/NDK y dependencias ya extraídos, `:app:assembleLocalDebug --offline --no-daemon` terminó correctamente sin instalar dependencias. El APK pasa el verificador, contiene la biblioteca `arm64-v8a`, las cuatro texturas `blood_arrow_01..04.png` y `phone_vibration.wav`; el bundle tiene 329 recursos y SHA-256 `3f0c26edf01a0ef7694f9f580c2c1aebb35ad01a6d381c98bed03e1a0a8b3369`.
- APK candidato preservado en `build/quest-artifacts/app-local-debug-integration-presentation-prep-3efa4a9.apk`, 45.906.840 bytes, SHA-256 `3C1B37578CE9E252378A73B2F9DC4136A09F57608C62354FAB17654281B23EB3`. Su código de runtime corresponde a `3efa4a9`; `4f967d4` cambia únicamente expectativas de tests y no altera el APK.
- ADB detecta `2G0YC5ZH9K0276` como `unauthorized`. Por ello no se leyeron batería/temperatura/almacenamiento/versionado del visor, no se instaló el APK, y no hay evidencia nueva de arranque, GLES/OpenXR, logs de la app o sesión LAN física. No se aceptó la clave ADB ni se cambió configuración del visor.

### Estado y límites que siguen abiertos

- El juego no tiene condición aprobada de escape/victoria completa. El objetivo falso se oculta; no se inventó un final. La sala de espera y fase de sesión tienen pruebas de estado/loopback, pero no se completó una partida física cooperativa.
- No se obtuvo QA visual nuevo del menú de red a 4K/DPI, de flechas en visor, iluminación del laberinto, cartel Viu la UAB o recorrido físico. La captura previa del menú principal no demuestra esos casos.
- Tarea del tema musical sigue esperando el recurso aprobado. La lámpara de pizarra y la nota/esqueleto dependen de coordinación y contenido/escena aprobados; no se añadió material narrativo inventado. No se reubicó a ciegas un puzle ya identificado en el documento de validación como ajustado.
- DualShock 4: detección y selección automatizadas existen, pero DS4Windows sin mando físico no equivale a hotplug físico. El mando estuvo apagado según el plan; no se reclama prueba real.
- El cambio de `origin/master` sigue sin integrar: el vaso OBJ/MTL aún no está conectado a una condición real de salida. El último fetch no reveló commits nuevos de compañeros. Sin push ni merge.

**Comandos que puede ejecutar Carlos cuando el dispositivo esté autorizado:**

```powershell
adb devices -l
.\run-quest.cmd --doctor
.\run-quest.cmd --build-only
.\run-quest.cmd --device 2G0YC5ZH9K0276
adb -s 2G0YC5ZH9K0276 logcat -c
# Iniciar/reproducir la prueba en el visor
adb -s 2G0YC5ZH9K0276 logcat -d -s EntornVGI_quest
```

Si vuelve a aparecer error de firma, detenerse: no desinstalar ni borrar datos para resolverlo. En escritorio, ejecutar `run-windows.cmd -Configuration Debug` y luego `Release`; para LAN usar UDP 7777, sin requerir Tailscale.

## Correcciones tras pruebas físicas (13-12-2026)
| Incidencia | Causa raíz (reproducida) | Corrección | Verificación |
|---|---|---|---|
| **CREAR SALA no hace nada** | En `NetworkPanels.cpp` el selector de modo (`Selectable "CREAR SALA"`) y el botón de acción (`Button "CREAR SALA"`) compartían etiqueta → mismo ID de ImGui; el botón nunca recibía el clic (igual con CONECTAR). Reproducido en test headless con eventos de ratón. | IDs explícitos `##modo` / `##accion`; diagnósticos por stderr (botón, solicitud, puerto, hilo ENet, socket abierto, rechazos); escena inválida ahora da error visible. Puerto 47614 intacto. | `MenuNavigationTests`; flujo real con ratón simulado en proceso (`tests/scripts/multiplayer_create_room_flow.txt`): crear → sala de espera → DESCONECTAR → crear otra vez → volver al menú, 2× «host activo en UDP 47614». |
| **JUGAR conserva la partida anterior** | Solo se recargaba el mundo si la partida anterior terminó con resultado (victoria/derrota). Pausa → MENU PRINCIPAL → JUGAR no reconstruía nada (posición, puzles, objetos, Hirity). La máquina de estados cooperativa no interviene (JUGAR está bloqueado online). | `NewGamePolicy` (pura): JUGAR reconstruye el mundo desde el JSON guardado si se jugó; nunca online (manda el host); REANUDAR no reconstruye. Se reinicia también Hirity (animador, comportamiento, eventos de anomalía). Nada se guarda en el JSON. | `NewGamePolicyTests`; script `tests/scripts/new_game_flow.txt` con `do dump`: A_inicio y E_nueva idénticos (posición, reloj, Hirity, mancha, intro, checksum de 27 dinámicos). |
| **Notificación de linterna no se veía** | `tutorialPrompt` solo se dibuja cuando el panel de objetivos NO está visible, es decir, nunca en partida real. El sonido `phone_vibration.wav` sí existe en Debug y Release. | Banner propio sobre el panel de objetivos con el texto dependiente del dispositivo («Pulsa F» / «Pulsa Triángulo»); se reinicia con cada partida nueva. | Captura real (script, mando): «MOVIL RECOGIDO \| Pulsa Triangulo para encender la linterna». Teclado usa «Pulsa F» (misma función `FormatPrompt`). Quest: no tiene intro de escritorio, no aplica. |
| **Iluminación** | No hay regresión del límite: la escena tiene 16 lámparas y 13 slots Phong (orden de declaración). Se quedan fuera `lab_v2_main_door_light`, `lab_v2_storage_door_light`, `lab_v2_botany_door_light` (acentos cálidos, intensidad 1,6). En `master` eran 15 lámparas (2 fuera); `hirity_core_violet_light` (índice 12, commit `f939da7`) ocupa el slot que antes tenía la luz de la puerta principal. Pizarra (`lab_v2_puzzle_light`) y laboratorio sí tienen slot; la caché horneada se clave por geometría+identidad; copias runtime idénticas salvo texturas optimizadas (intencional). | Solo diagnóstico: el aviso lista ahora los ids sin slot. **No se ha cambiado el límite ni la selección** (decisión de equipo pendiente: p. ej. liberar slots 1-2 heredados o fusionar los acentos de puerta). | Log real; sin capturas antes/después porque no hay cambio visual. |
| **DualShock 4** | No reproducible sin hardware: la selección y el estado se leen bien (`jid=0`, DS4Windows virtual confirmado). | Solo diagnóstico: primera entrada recibida del mando seleccionado (`Mando: primera entrada recibida...`). Sin cambios de hotplug. | Pendiente de prueba física. |

Pasos para que Carlos lo compruebe: (1) MULTIJUGADOR → CREAR SALA → debe aparecer «Host / Escuchando» y «Sala de espera»; DESCONECTAR y repetir; stderr muestra `Red: host activo en UDP 47614`. (2) JUGAR, avanzar la intro, coger el móvil (banner abajo), moverse, pausa → MENU PRINCIPAL → JUGAR: debe empezar en la mesa con la intro y sin puzles resueltos. (3) Con mando, pulsar un botón y mirar la consola: línea `Mando: primera entrada...`.

Límites: flujo de ratón simulado en proceso (no ratón físico); Quest sin compilar/probar; la política de «reinicio global» multijugador no se ha ampliado (solo host inicia; cliente no reinicia a otros); un cliente tardío no se probó con dos partidas consecutivas.

## Merge de puertas e integración final (13-12-2026)

Rama `integration/presentation-prep`; merge de `origin/LLAVES-INVENTARIO` (2 commits de Albert, base `a491d37`).

**Conflictos resueltos a mano (19 ficheros):** AppState, MainLoop, UiFrame, RuntimeUi (.h/.cpp), InteractionRuntime (.h/.cpp),
InteractionAdapters, SceneAdapters, slidingPuzzleObj (se mantiene nuestro `estado()/aplicarEstado()`; el `rebindPhysics`
de Albert queda sustituido), teclado/ratón, GameplayState, EnvironmentAudio, tests/CMakeLists, QuestPanelModelTests,
proyecto VS (regenerado con `tools/generate_vs_project.py`). Se conserva todo lo nuestro (protocolo v3, lobby, reinicio
completo, puzle sincronizado, V9, cordura, DS4, flechas, Quest) y todo lo de Albert (inventario, panel Tab, avisos,
sonidos, assets/licencias, tests).

**Puerta del laboratorio en LAN y Quest:** el estado del puzle deslizante es el registro compartido (flag `0x04`
= puerta desbloqueada; exige `0x02` llave recogida). El host valida (`ISceneDoors::MayOpen`, `RequestResult::Locked`),
gasta la llave una vez y publica; cada par refleja el estado cada fotograma (`KeyInventory::SyncShared`; el primer
snapshot de un cliente tardío no repite avisos). Nueva partida, reconstrucción de física y reinicio restauran
inventario y candado a la vez. Quest usa el mismo inventario/avisos; la navegación trata la puerta bloqueada como tapón.
El panel Tab funciona también en LAN. No se han añadido otras puertas bloqueadas (no hay requisito de progresión definido).

**Posteriores:** pulso de mando DS4 al aparecer el aviso del móvil (luz + vibración, se restaura solo); lámpara blanca con
parpadeo sobre la pizarra del aula inicial (luz real; las lámparas dinámicas reservan slot Phong; las puertas cálidas
siguen sin slot, y también la lámpara ya atenuada del pasillo).

**Pruebas:** Debug 59/59 CTest; Release compila; APK ARM64 `app-local-debug.apk` compilado con `run-quest.ps1 -NoInstall -NoRun`
(SHA-256 `61195cfd42c5f249459b8d16a42bbc2442296103586be173ec33d54725454826`). Capturas de la pizarra en escritorio.

**Límites:** sin probar con mando físico, visor Quest ni dos PC reales (la lógica de host/cliente se prueba con ENet en
memoria y bucle local); el parpadeo de la pizarra se verificó por captura en el escritorio y con test unitario (Quest
comparte `FixtureScale`, no se ha visto en visor). El audio de desbloqueo remoto no suena en clientes (solo el aviso).
