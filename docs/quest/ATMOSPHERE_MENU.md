# Quest — atmósfera, polvo y mezcla de audio (2026-12-08)

## Decisión y alcance
- Base: `d0cefe8`, con renderer GLES nativo, audio ambiental compartido y reloj de muñeca.
- Quest mantiene las dos vistas a resolución nativa; no se activa el postprocesado PSX.
- Una elección local de brillo para el shader nativo multiplica el color lineal, incluida la niebla:
  Más oscuro (0,65, predeterminado), Original (1,0) y Más claro (1,45). No altera el shader de
  escritorio, las 17 luces ni parámetros de escena; se registra aquí el nuevo uniform local `uExposure`.
- El polvo reutiliza `BuildAmbientDust` en coordenadas del juego. A partir de lámparas encendidas
  se prepara un único lote por frame estéreo, presupuesto 0/64/96, por defecto 64.
  Un búfer dinámico de 3072 bytes máximo y un draw call GL_POINTS por ojo; el mismo lote
  se proyecta en cada vista. Transparencia con depth test sin escritura de profundidad,
  dentro del framebuffer de escena incluso con MSAA. No hay texturas adicionales.
  Se atenúa entre 35 y 85 cm de la cabeza y se congela con el reloj de partida.
  El fallo al compilar el shader decorativo no impide cargar el escenario.
- Ajustes > Gráficos: brillo Quest, polvo y shader nativo/experimental.
- Ajustes > Audio: volumen general, voces, pasos/puertas, viento, y música si hay una pista
  cargada mediante el editor. Los canales heredan `assets/audio/editor_mix.json` hasta que
  se modifican explícitamente; las preferencias locales se guardan en `vr_menu_prefs.ini`.
  La escena actual no referencia una pista musical, por eso aparece desactivada.
  No se modifica la mezcla de escritorio ni se introducen recursos de terceros.
- Reloj existente: cada 100 segundos activos, aviso sonoro y vibración configurables.
- Sin cambios en física, puzzles, progreso, puertas, protocolo LAN ni assets.

## Evidencia
- VrMenuTests, RetroTests y VrWatchTests compilados/ejecutados con C++20 en Linux: PASS.
  Cubren navegación, canales nuevos, preferencias inválidas, presupuesto, determinismo y
  atenuación cerca de la cabeza, y reloj de 6 horas/600 segundos activos.
- 39 pruebas Python y 4 casos del launcher: PASS.
- Compilación y enlace de shaders GLES nativo y polvo en EGL / OpenGL ES 3.2 Mesa: PASS.
- Empaquetado local: 285 archivos; contiene los tres pasos, ambos sonidos de puertas,
  viento y aviso de hora. No se distribuye el bundle ni el APK.
- APK Android: PENDIENTE, el host no dispone de Android SDK, JDK 17 y vcpkg.
  Quest 3 física: PENDIENTE; no se ha medido el rendimiento, legibilidad ni audio real.
  El shader nativo todavía no tiene oclusión exacta de lámparas por paredes o la linterna
  de escritorio. No se ha implementado el final de partida VR en este cambio.

## Validación física
1. Ejecuta `bash run-quest.sh --build-only`; si compila, `bash run-quest.sh` para instalar y abrir
   en un único visor autorizado (o selecciona explícitamente con `--serial`).
2. Comprueba ambos ojos, luces y sombras; alterna las tres opciones de polvo y el brillo.
   La oclusión del polvo se comprueba mirando una pared y la luz que queda detrás.
3. En Audio ajusta pasos/puertas y viento, camina, abre/cierra una puerta, pausa y reanuda.
   Comprueba que se mantienen los valores tras reiniciar. Cada 100 s activos debe sonar el reloj.
4. Captura `adb logcat -d -s EntornVGI_quest AndroidRuntime` y revisa
   `Quest dust ready`, `Quest audio mix`, `Quest perf` y posibles errores.
   Compara polvo apagado/suave en el mismo sitio (72 Hz = 13,89 ms por frame).
