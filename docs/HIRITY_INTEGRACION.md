# Hirity: estado de integración

## Compilación Windows

En esta rama se configuraron directorios exclusivos `build/hirity-debug` y `build/hirity-release` con los presets Windows y `cmake --preset <preset> -B <directorio>`, desde una sesión MSVC x64. vcpkg restauró las dependencias de su caché. Los directorios son independientes del trabajo de Quest.

## Recurso facial recibido

`build/hirity-import/verity-more-faces.zip` es una copia local recibida para inspección, no incluida en el repositorio. Contiene `VERITYMOREFACES.glb` y 23 PNG; no contiene un archivo de licencia ni información de autoría. El GLB identifica Blender glTF I/O como generador, lo que no identifica al autor ni concede derechos. Pendiente conocer procedencia y licencia antes de distribuir el recurso.

El OBJ actual es una esfera con un material verde sin mapa de textura; las imágenes recibidas presentan rostros sobre fondo amarillo. Se inspeccionó una hoja de contacto local `build/hirity-import/contact.png`. No se ha demostrado la compatibilidad UV, orientación ni correspondencia definitiva entre expresiones y geometría en el juego. No se ha integrado el modelo ni alterado el cuerpo, collider o identidad. La asignación facial en el guion es provisional.

## Diálogo y tutorial

El catálogo de subtítulos contiene las 29 frases solicitadas y rutas definitivas propuestas, con metadatos de eventos, cooldown, expresión y duración. Esos metadatos todavía no los consume el runtime: no hay disparo por evento, subtítulos sin audio, exclusión de voces ni tutorial adaptativo. El verificador `python tools/check_hirity_recordings.py` comprueba existencia y cabecera Ogg, no decodificación ni contenido audible. Las frases nuevas permanecen sin verificar.

Pendiente: integración visual con selector F1 y pruebas interactivas; conectar eventos reales, prioridad, cancelación y subtítulos sin grabación; tutorial por acciones reales PC/VR; validación offline, host/cliente y Android ARM64. No se ha hecho QA manual ni prueba en visor o LAN.
