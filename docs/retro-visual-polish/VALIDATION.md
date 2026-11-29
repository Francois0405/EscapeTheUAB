# Validación de Retro Visual Polish

## Baseline

- Rama `feat/retro-visual-polish`, `origin/master` actualizado a `8653b998b59e7c44105b9f0e3fa7e1953c59d54f`.
- El fast-forward de la rama no cambió el worktree Quest.
- Debug: `run-windows.ps1 -Configuration Debug -NoRun` falló durante configuración. vcpkg requiere CMake 4.4.0 y
  no pudo crear `C:\Users\spend\AppData\Local\vcpkg\downloads\tools\cmake-4.4.0-windows.partial.141876` por
  `Access is denied`; CMake concluyó además que C/CXX compiler no estaban configurados.
- CTest Debug: la ruta de VS a `ctest.exe` existe, pero el directorio generado no tiene pruebas registradas
  (`No tests were found!`) porque la configuración falló. El comando `ctest` directo no está en PATH.
- No había binario Debug ni Release previo en `build/`; no se obtuvo captura baseline.

## Resultado de esta sesión

- `run-windows.ps1 -Configuration Debug -NoRun`: compiló correctamente después de permitir a vcpkg usar su caché
  de CMake 4.4.0 fuera del workspace. El mensaje `vswhere.exe` no reconocido no impidió que VS Developer
  PowerShell seleccionara MSVC 14.51.
- `run-windows.ps1 -Configuration Release -NoRun`: compiló correctamente con MSVC 14.51 y OpenXR/ENet habilitados.
- CTest Debug y Release: 22/25 pasan. Los tres fallos reproducibles en ambas configuraciones son:
  - `SceneLoaderTests`: valores esperados (22 instancias/61 objetos, entre otros) no coinciden con la escena actual
    integrada (127 instancias, 143 cuerpos físicos).
  - `PhysicsTests`: conteo de colliders, puerta cinemática y spawn de recepción difieren de los valores esperados
    por el test.
  - `NetJuegoTests`: falla el golden fingerprint de la escena calibrada; el test informa también de no tener
    transporte ENet.
- `RetroTests` pasa tras ajustar su fixture: se usa el saludo gallego que sigue sin verificar y el filtro se comprueba
  sin retirar una línea de audio que luego necesita el escenario de prioridad. Las pruebas de persistencia y HUD
  nuevas pasan.
- El primer intento de CTest mostró dos aserciones de subtítulos obsoletas: el test trataba `agarrame.ogg` como
  pendiente aunque el manifiesto la marca verificada, y mantenía activa una leyenda de tos al comprobar el filtro.
  Se alineó la fixture con la única entrada aún pendiente (`story.hello_gl`) y no se cambiaron textos ni flags
  verificados.
- Ejecución real de `ENTORNVGI_RETRO_CAPTURE`: terminó con código 0, creó 35 capturas de fase y `metricas.csv` en
  `build/retro-visual-polish-captures/`. Las filas registraron `gl_error=0` y las fases de modo nuevo/clásico,
  estamina, potencia, simultaneidad, objeto, pausa/menú y tamaños 1280×720, 1920×1080, 3840×2160, ultrapanorámico
  y ventana estrecha. Hay dos PNG adicionales con recortes ampliados para inspección. Las fracciones de estamina/
  potencia son fixtures de presentación, no cambios reales de física.
- Tamaños realmente capturados: 1280×720, 1920×1061, 3840×1061, 3440×1061 y 600×900. Windows restringió la altura
  útil de las ventanas grandes en esta sesión, por lo que 1920×1080 exacto, 4K UHD exacto y ultrapanorámico 3440×1440
  quedan pendientes. La resolución nativa no se cambió.
- Se revisaron visualmente la comparativa clásico/retro al 50 %, el viewmodel con subtítulos, agotamiento y ventana
  estrecha. La retícula se mantiene fija; la ayuda y aviso quedan abajo a la derecha y los subtítulos suben cuando
  hay objeto. La vista no constituye prueba de interacción manual.
- `retro_settings.ini` no existía antes ni después de las capturas; el modo nuevo sigue desactivado por defecto.
- La revisión independiente fue estática, solo lectura. Encontró la necesidad de restaurar uniforms del viewmodel;
  ya se han añadido sus valores previos al estado restaurado. Señaló como cobertura aún pendiente el pase OpenGL
  frente a pared/teléfono y la interacción manual de cancelación/lanzamiento.

## Pendiente de QA y aprobación

- Probar manualmente E: inicio, carga, cancelación, lanzamiento y pérdida del objeto; validar que los estados reales
  actualizan cada indicador y el aviso.
- Revisar paredes cercanas, teléfono, HUD/subtítulos y el viewmodel tras el pase de profundidad.
- Repetir a 125 %/150 % de escala Windows (no se cambió la escala global), observar F1, pausa, editor, F2 y OpenXR.
- Probar multijugador LAN real y OpenXR con hardware; no se infieren de estas capturas.
- Confirmar con el equipo la aprobación del HUD retro y del viewmodel. Ambos controles mantienen estado optativo.
- Los doce subtítulos verificados siguen intactos. Solo el saludo en gallego continúa pendiente de escucha humana.

Las capturas en `build/retro-visual-polish-captures/` son evidencia automática de presentación. El baseline visual
anterior no pudo capturarse: no había binario previo en esta rama tras el fast-forward desde el SHA actualizado.
