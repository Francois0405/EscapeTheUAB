# Q-001 — POC Android OpenXR para Quest 3

## Alcance y estado

Este documento define una prueba autónoma y pequeña para demostrar que una aplicación Android puede iniciar una sesión OpenXR y dibujar en estéreo con OpenGL ES en una Meta Quest 3. La POC toma `hello_xr` de Khronos como referencia de integración; no porta el juego ni acredita que EscapeTheUAB compile o funcione en Android.

**Estado: propuesta documentada; no implementada ni ejecutada.** No se ha conectado ni detectado un visor, no se ha compilado un APK ni se ha verificado instalación, lanzamiento, imagen estéreo o entrada. La validación de escritorio OpenXR descrita en [OPENXR.md](../OPENXR.md) usa Windows/WGL y no sirve como evidencia de ejecución Android.

## Base y evidencia local

- Worktree: `quest-q001-poc`, rama `itsCarlosDev/quest-q001-poc`.
- SHA base al redactar: `7ff09af9ea280a1f1464db50bc23fe97b34041ca`.
- Estado previo: `git status -sb` limpio.
- Comandos de evidencia local: `git status -sb`, `git branch --show-current`, `git rev-parse HEAD`, `Get-Content docs/architecture/CODE_MAP.md`, `Get-Content docs/OPENXR.md`.
- Comprobación del alcance tras redactar: `git status --short` y `git diff -- docs/quest/POC.md`.

Solo se añade este documento. No se descargaron ni instalaron herramientas, no se modificó código de juego o build, y no se ejecutó `adb install`.

## Referencia Khronos y decisión de pin

Usar el repositorio oficial [OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source) y fijar la referencia a **OpenXR SDK 1.1.65**, incluyendo loader Android `org.khronos.openxr:openxr_loader_for_android:1.1.65`. Khronos publica ese artefacto en Maven Central y adjunta el AAR firmado a la [release 1.1.65](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.65). Registrar la versión como dependencia explícita, nunca como `+` o `latest`.

La ruta de render de referencia es el sample oficial [`src/tests/hello_xr`](https://github.com/KhronosGroup/OpenXR-SDK-Source/tree/release-1.1.65/src/tests/hello_xr) con `HELLOXR_DEFAULT_GRAPHICS_PLUGIN=OpenGLES`. Su [CMakeLists](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/release-1.1.65/src/tests/hello_xr/CMakeLists.txt) crea el módulo Android `hello_xr` y selecciona GLES como plugin por defecto; el [manifest](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/release-1.1.65/src/tests/hello_xr/AndroidManifest.xml) declara OpenGL ES 3.2 y el permiso OpenXR. Esto establece una ruta GLES de ejemplo; el requisito concreto del runtime de Quest y la configuración final del APK deben verificarse en el dispositivo.

El loader Android se distribuye con la aplicación, no se instala globalmente. Al integrar el AAR, su permiso `org.khronos.openxr.permission.OPENXR` se fusiona al manifest según el propio sample. Mantener el contenido del sample y sus términos de licencia Khronos Apache-2.0 para la POC; revisar licencias antes de redistribuir cualquier artefacto.

## POC mínima propuesta

1. Crear un proyecto Android aislado en `docs/quest`-adjacent implementation area elegido por el equipo; no añadirlo a los targets de escritorio ni alterar el árbol de juego.
2. Construir el `hello_xr` oficial en la release fijada, usando Android NDK/CMake y el plugin GLES predeterminado. Mantener las entradas y salida del ciclo de vida Android/OpenXR del sample sin portar código del motor.
3. Producir un APK de depuración que muestre la escena de prueba del sample. El criterio funcional es llegar a una sesión OpenXR visible en el visor y presentar una imagen distinta por ojo; el éxito se decide únicamente con la comprobación física de Carlos descrita abajo.
4. Registrar en el informe de ejecución las versiones efectivamente usadas de SDK OpenXR/loader, Android SDK, NDK, Gradle, Android Gradle Plugin, CMake, min/target SDK, ABI y hash del APK. Ninguno de esos valores de entorno está verificado localmente por esta tarea, excepto el pin propuesto de OpenXR 1.1.65.

### Metadatos de toolchain: por verificar

| Dato | Estado |
|---|---|
| Android SDK instalado / plataforma elegida | No verificado localmente |
| NDK instalado y versión | No verificado localmente |
| Gradle wrapper y versión | No verificado localmente |
| Android Gradle Plugin | No verificado localmente |
| CMake/ninja usados para Android | No verificado localmente |
| `minSdk`, `targetSdk`, ABI(s) y firma APK | No verificados localmente; fijar y registrar al implementar |
| Loader OpenXR | Pin documental propuesto: 1.1.65; aún no descargado ni integrado |

La release de Khronos documenta la versión de OpenXR y la coordenada del loader, no prueba qué NDK, Gradle, API level o ABI están instalados o son adecuados en esta máquina. No inferirlos del estado de Windows ni de los valores de un sample distinto de la release fijada.

## Validación física — Carlos

Precondición: POC compilada por separado y Quest 3 disponible con modo desarrollador/depuración USB habilitado. Esta precondición y la instalación del APK quedan fuera de lo realizado aquí.

1. Conectar el visor por USB y ejecutar `adb devices -l`; confirmar el serial seleccionado como `device`, aceptar el diálogo RSA en el visor si aparece y repetir. `unauthorized` o lista vacía significa que la prueba no empieza.
2. Instalar el APK de depuración en ese serial explícito y registrar el resultado: `adb -s <serial> install -r <ruta-al-apk>`.
3. Lanzar la actividad declarada en el manifest (anotar package/activity una vez generado el APK). Confirmar que abre en el visor y que no se cierra durante el arranque.
4. Verificar imagen binocular: escena visible en ambos ojos, perspectiva estable al mover la cabeza y sin pantalla negra, ojo invertido o duplicación anómala. Anotar resultado y grabar evidencia si es posible.
5. Probar la interacción de entrada que realmente exponga el sample; comprobar al menos botones/movimiento de controladores y salida/acción de menú si están enlazados. No declarar controles no implementados como aprobados.
6. Con la app abierta, poner el visor en reposo/retirarlo y volver a colocarlo; confirmar pausa/reanudación sin bloqueo y que la sesión recupera imagen. Repetir salida al Home y regreso si el runtime lo permite.
7. Recoger log del dispositivo: `adb -s <serial> logcat -d -s OpenXR:* hello_xr:* AndroidRuntime:E`; revisar creación/transiciones/cierre de sesión y crashes. Guardar el log con fecha, versiones de herramientas, modelo/OS del visor y resultado por paso.
8. Registrar nombre/versión del runtime OpenXR y extensiones anunciadas por el sample/runtime, en especial las extensiones Android y GLES que use esa revisión de `hello_xr`. Registrar frame time/FPS solo si el sample o el runtime lo expone, indicando la herramienta/medición; no inventar una métrica si no está disponible.

**Criterio de aceptación:** Carlos completa y registra todos los pasos, incluyendo estéreo, entrada y pausa/reanudación. Una compilación correcta, tests sin visor, enumeración en `adb devices` o APK instalado no bastan para afirmar éxito de runtime. Estado actual de todos los pasos físicos: **pendiente**.

## Fuentes oficiales

- Khronos, [OpenXR-SDK-Source release 1.1.65](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.65): versión publicada y coordenada del loader Android.
- Khronos, [`hello_xr` CMakeLists de 1.1.65](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/release-1.1.65/src/tests/hello_xr/CMakeLists.txt): target Android y selección del plugin GLES.
- Khronos, [`hello_xr` AndroidManifest de 1.1.65](https://github.com/KhronosGroup/OpenXR-SDK-Source/blob/release-1.1.65/src/tests/hello_xr/AndroidManifest.xml): requisito GLES 3.2 y permiso OpenXR.
- Khronos, [README de OpenXR-SDK-Source](https://github.com/KhronosGroup/OpenXR-SDK-Source): identifica `hello_xr` como sample de referencia.
