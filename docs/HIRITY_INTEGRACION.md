# Hirity: estado de integración

## Compilación Windows

En esta rama se configuraron directorios exclusivos `build/hirity-debug` y `build/hirity-release` con los presets Windows y `cmake --preset <preset> -B <directorio>`, desde una sesión MSVC x64. vcpkg restauró las dependencias de su caché. Los directorios son independientes del trabajo de Quest.

## Recurso facial recibido

`build/hirity-import/verity-more-faces.zip` es una copia local recibida para inspección, no incluida en el repositorio. Contiene `VERITYMOREFACES.glb` y 23 PNG; no contiene un archivo de licencia. Según el usuario, procede de Sketchfab: **Verity More Faces**, de Verity ANIMATES ([@IDK-KWI](https://sketchfab.com/IDK-KWI)). La licencia específica está pendiente de confirmación. El GLB identifica Blender glTF I/O como generador, lo que no concede derechos. El ZIP y sus recursos extraídos permanecen fuera de Git y del empaquetado hasta confirmar la licencia.

El OBJ actual es una esfera con un material verde sin mapa de textura; las imágenes recibidas presentan rostros sobre fondo amarillo. Se inspeccionó una hoja de contacto local `build/hirity-import/contact.png`. No se ha demostrado la compatibilidad UV, orientación ni correspondencia definitiva entre expresiones y geometría en el juego. No se ha integrado el modelo ni alterado el cuerpo, collider o identidad. La asignación facial en el guion es provisional.

## Diálogo y tutorial

El catálogo de subtítulos contiene las 29 frases solicitadas y rutas propuestas, con metadatos de eventos, cooldown, expresión y duración. El runtime conecta descubrimiento, agarre y lanzamiento; las frases conectadas muestran subtítulos temporizados si no existe el OGG, y el panel F1 permite previsualizar las entradas. La prioridad y cooldown se aplican a estas nuevas entradas; el audio anterior todavía no está integrado en ese control. Las expresiones y el tutorial adaptativo siguen pendientes. El verificador `python tools/check_hirity_recordings.py` comprueba existencia y cabecera Ogg, no decodificación ni contenido audible. Las frases nuevas permanecen sin verificar.

Pendiente: integración visual con selector F1 y pruebas interactivas; conectar eventos reales, prioridad, cancelación y subtítulos sin grabación; tutorial por acciones reales PC/VR; validación offline, host/cliente y Android ARM64. No se ha hecho QA manual ni prueba en visor o LAN.
