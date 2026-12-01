# Hirity: estado de integración

## Compilación Windows

En esta rama se configuraron directorios exclusivos `build/hirity-debug` y `build/hirity-release` con los presets Windows y `cmake --preset <preset> -B <directorio>`, desde una sesión MSVC x64. vcpkg restauró las dependencias de su caché. Los directorios son independientes del trabajo de Quest.

## Recurso facial recibido

`build/hirity-import/verity-more-faces.zip` es una copia local recibida para inspección, no incluida en el repositorio. Contiene `VERITYMOREFACES.glb` y 23 PNG; no contiene un archivo de licencia. Según el usuario, procede de Sketchfab: **Verity More Faces**, de Verity ANIMATES ([@IDK-KWI](https://sketchfab.com/IDK-KWI)). La licencia específica está pendiente de confirmación. El GLB identifica Blender glTF I/O como generador, lo que no concede derechos. El ZIP y sus recursos extraídos permanecen fuera de Git y del empaquetado hasta confirmar la licencia.

El OBJ actual es una esfera con un material verde sin mapa de textura; las imágenes recibidas presentan rostros sobre fondo amarillo. La captura local `build/hirity-import/comparison/contact.png` reúne las 13 variantes dibujadas por el juego con la misma cámara y el preset oficial. La indicación de agarre tapa parcialmente la boca; requiere revisión más detallada. La variante 10 se usa como normal, 9 para aburrimiento, 12 para alegría y conversación, 1 para miedo/dolor y 4 solo para la sonrisa perturbadora. La asignación sigue la propuesta del equipo, no una etiqueta oficial del recurso.

En `Faces_0.001` hay 13 nodos de variante, cada uno con malla facial, malla corporal y escala local 2,5. El nodo `Verity_28.001` aplica además una traslación local de -1,813882 en Y a ambos meshes: esa diferencia debe compensarse antes de comparar pivotes. Las caras llevan `POSITION`, `NORMAL`, `TEXCOORD_0` y `COLOR_0` y materiales separados. El cargador GLB compartido actual solo guarda posiciones, normales y color base; ignora texturas y UV, por lo que todavía no puede mostrar estas caras fielmente. Los materiales de las variantes corresponden a `material_1.001`, `material_4.001` a `material_13.001`, `material_2.001` y `material_3.001`. La inspección no valida todavía las UV entre variantes ni la orientación en el juego.

Para pruebas locales, `python tools/import_verity_faces.py build/hirity-import/verity-more-faces.zip build/hirity-import/obj` genera 13 OBJ/MTL con sus PNG bajo `build/`, y un manifiesto de nombres, centros y escala. En PowerShell, establecer `$env:ENTORNVGI_HIRITY_LOCAL_FACES = (Resolve-Path build/hirity-import/obj).Path` antes de iniciar el juego activa la precarga opcional; F1 permite seleccionar 0–12. La selección usa la matriz física existente y no cambia el modelo, collider ni propietario de escena. Al faltar un archivo se conserva el OBJ original. El importador admite únicamente el subconjunto de GLB detectado y falla explícitamente ante transformaciones o datos no compatibles. Las variantes completas se suben una vez, con uso de memoria mayor que una malla compartida. Se corrigió la orientación vertical de las UV tras comparar una captura del juego antes y después. Dos conversiones independientes produjeron 41 archivos idénticos. No se ha comprobado interactivamente la equivalencia del tamaño visual con el collider.

## Diálogo y tutorial

El catálogo de subtítulos contiene 37 frases nuevas y rutas propuestas, con metadatos de eventos, cooldown, expresión y duración. `face_sequence` contiene etapas ordenadas (`at`, `variants`, `interval`), expresión `final` y `return_delay`. Una sola variante mantiene la cara fija; varias alternan con intervalo mínimo 0,25 s. El tiempo procede del cursor del audio si existe y del subtítulo si falta, sin análisis de amplitud ni detección automática de silencios. F1 puede previsualizar la secuencia completa a través de la frase. El runtime conecta descubrimiento, agarre, lanzamiento, recuperación, búsqueda, tutorial contextual y puzle resuelto; las frases inquietantes y los eventos sin mecánica confirmada no están conectados. Las llamadas de audio de Hirity pasan por el mismo selector de prioridad, incluidos los sonidos antiguos identificados por el catálogo; los archivos sin entrada no se reproducen. El tutorial y los diálogos son compartidos entre escritorio y Quest (ver «Integración Quest»). El verificador `python tools/check_hirity_recordings.py` comprueba unicidad, guion y cabecera Ogg Vorbis, no decodificación completa ni contenido audible. Las frases nuevas permanecen sin verificar.

## Tutorial y eventos

El estado portable `game::tutorial::State` recibe eventos confirmados de movimiento, apertura de puerta, agarre, lanzamiento y movimiento de pieza. En escritorio se muestran las instrucciones con WASD/E y se pueden reiniciar en F1; el progreso es de sesión. El cliente de red registra el agarre cuando observa propiedad local, pero no marca como completas las solicitudes de puerta o lanzamiento pendientes de confirmación. El puzle resuelto dispara `progress.puzzle_complete` tras un movimiento aceptado. La búsqueda se activa solo tras 60 segundos continuos a más de 8 m sin agarre, en el lado con autoridad física; el retorno se observa a menos de 4 m. Estos umbrales aún requieren QA de partida.

El estado no incluye ImGui, GLFW, Bullet ni Android. No se han conectado eventos de llaves ni zonas sin una fuente de evento real, y no existe una acción de soltar sin lanzar identificada en el escritorio actual.

Pendiente: QA interactivo de tutorial, movimiento, agarre, lanzamiento, impacto y propiedad de red; integración y prueba en Quest. Las capturas son de presentación y no acreditan interacciones reales. El arranque del juego por `orca computer launch-app` se intentó en Release y Debug: ambos procesos terminaron con `app_launch_failed` y no apareció una ventana utilizable.

## Validación de secuencias

La captura local `build/hirity-import/final-normal/official.png` muestra la variante 10 dentro del juego con el aviso de agarre oculto por el modo de captura. Es una composición estática; no valida el cambio de caras durante el movimiento, el agarre o el lanzamiento. El control de frecuencia en F1 ajusta el intervalo de los sonidos ambientales actuales, no activa automáticamente las nuevas frases inquietantes. Faltan QA interactivo, la integración de Quest y los eventos de progresión no disponibles.

La prueba `AudioPlaybackTests` usa el decodificador real de un OGG existente y un motor sin dispositivo, y comprueba la secuencia facial y el subtítulo de un archivo ausente; no sustituye la escucha humana ni demuestra que las 37 grabaciones futuras sean válidas. Las carpetas de destino se incluyen vacías; al añadir archivos a `assets/audio/hirity/dialogue` hay que recompilar para sincronizarlos a `bin/assets` si se ejecuta desde el directorio de compilación.

Debug y Release compilaron con MSVC en los directorios aislados de esta rama. CTest pasó 25/25 en cada configuración; la prueba de audio usa un OGG existente y motor sin dispositivo, y la prueba de estado de tutorial usa eventos sintéticos, no una partida ni un cliente de red real. El verificador informa 37 archivos pendientes.

## Integración Quest (rama `integration/quest-hirity`, 2026-12-02)

Una sola implementación para ambas plataformas, en `src/gameplay/hirity`:

- `HiritiRuntime` (ya compartido): seguimiento, recuperación, propiedad física, **objetivo de mirada multijugador** (`GazeTargetPeer`, 5 s de retención tras soltar) y cálculo de `GazeWeight`/rotación visual. Se ejecutan también en Quest porque `UpdateHiriti` es el mismo código.
- `HiritiDirector` (nuevo): catálogo de diálogos con prioridades y cooldowns (`SubtitleManager`), expresiones y secuencias faciales, voces de eventos y avisos de comportamiento (`intro.wakeup`, `interaction.recovery`, `search.lost`, `search.follow`). Escritorio lo usa desde `HirityAdapters.cpp`; Quest lo instancia en `QuestEntry`. El comportamiento de escritorio no cambia.
- Tutorial adaptativo: Quest usa `game::tutorial::State` con `Platform::QuestControllers`, alimentado por `onConfirmedTutorialEvent` del runtime de interacción compartido; solo el paso previo «girar con el joystick derecho» es específico de Quest. Quest dispara `tutorial.door/grab/puzzle/complete`, `interaction.grab/throw` y `progress.puzzle_complete` igual que escritorio. Sustituye al tutorial experimental de 4 pasos.
- `rendering/HirityGaze.h` (`BlendHirityGaze`): mezcla visual mirada/rotación física, usada por el renderer de escritorio y cubierta por `AnimacionHiritiTests`.

Límites reales: los modelos con cara (`hirity-local/*`) son recursos de licencia pendiente, están fuera de Git y **no se empaquetan en el APK** (comprobado: 0 entradas). Quest muestra el OBJ original como fallback; el cálculo de mirada y de objetivo se ejecuta, pero no es visible, y las variantes faciales no se dibujan. Las grabaciones pendientes no bloquean: sin audio, las frases se presentan como subtítulos silenciosos. Nada de esto se ha visto en el visor.
