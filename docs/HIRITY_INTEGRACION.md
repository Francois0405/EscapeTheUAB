# Hirity: estado de integración

## Compilación Windows

En esta rama se configuraron directorios exclusivos `build/hirity-debug` y `build/hirity-release` con los presets Windows y `cmake --preset <preset> -B <directorio>`, desde una sesión MSVC x64. vcpkg restauró las dependencias de su caché. Los directorios son independientes del trabajo de Quest.

## Recurso facial recibido

`build/hirity-import/verity-more-faces.zip` es una copia local recibida para inspección, no incluida en el repositorio. Contiene `VERITYMOREFACES.glb` y 23 PNG; no contiene un archivo de licencia. Según el usuario, procede de Sketchfab: **Verity More Faces**, de Verity ANIMATES ([@IDK-KWI](https://sketchfab.com/IDK-KWI)). La licencia específica está pendiente de confirmación. El GLB identifica Blender glTF I/O como generador, lo que no concede derechos. El ZIP y sus recursos extraídos permanecen fuera de Git y del empaquetado hasta confirmar la licencia.

El OBJ actual es una esfera con un material verde sin mapa de textura; las imágenes recibidas presentan rostros sobre fondo amarillo. Se inspeccionó una hoja de contacto local `build/hirity-import/contact.png`. No se ha demostrado la compatibilidad UV, orientación ni correspondencia definitiva entre expresiones y geometría en el juego. No se ha integrado el modelo ni alterado el cuerpo, collider o identidad. La asignación facial en el guion es provisional.

En `Faces_0.001` hay 13 nodos de variante, cada uno con malla facial, malla corporal y escala local 2,5. El nodo `Verity_28.001` aplica además una traslación local de -1,813882 en Y a ambos meshes: esa diferencia debe compensarse antes de comparar pivotes. Las caras llevan `POSITION`, `NORMAL`, `TEXCOORD_0` y `COLOR_0` y materiales separados. El cargador GLB compartido actual solo guarda posiciones, normales y color base; ignora texturas y UV, por lo que todavía no puede mostrar estas caras fielmente. Los materiales de las variantes corresponden a `material_1.001`, `material_4.001` a `material_13.001`, `material_2.001` y `material_3.001`. La inspección no valida todavía las UV entre variantes ni la orientación en el juego.

## Diálogo y tutorial

El catálogo de subtítulos contiene las 29 frases solicitadas y rutas propuestas, con metadatos de eventos, cooldown, expresión y duración. El runtime conecta descubrimiento, agarre y lanzamiento; las frases conectadas muestran subtítulos temporizados si no existe el OGG, incluso si se ocultan transcripciones no verificadas. El panel F1 permite previsualizar las entradas. Las llamadas de audio de Hirity pasan por el mismo selector de prioridad y reproducción, incluidos los sonidos antiguos identificados por el catálogo; los archivos sin entrada en el catálogo no se reproducen. Las expresiones y el tutorial adaptativo siguen pendientes. El verificador `python tools/check_hirity_recordings.py` comprueba existencia y cabecera Ogg, no decodificación ni contenido audible. Las frases nuevas permanecen sin verificar.

Pendiente: integración visual con selector F1 y pruebas interactivas; conectar eventos reales, prioridad, cancelación y subtítulos sin grabación; tutorial por acciones reales PC/VR; validación offline, host/cliente y Android ARM64. No se ha hecho QA manual ni prueba en visor o LAN.
