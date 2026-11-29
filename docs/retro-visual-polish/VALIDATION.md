# Validación de Retro Visual Polish

## Base y comparación aislada

- Rama de trabajo: `feat/retro-visual-polish`, partiendo de `origin/master` en
  `8653b998b59e7c44105b9f0e3fa7e1953c59d54f`; commit visual conservado: `7a6cfb86f6083404e3b7a91d3a7f8061039b372a`.
- Correcciones de baseline en commit separado: `d77767d` (`test: align regression coverage with current scene`).
- Worktree aislado y detached de baseline: `build/retro-baseline-8653`, exactamente en `8653b998`.
- Debug y Release del baseline se compilaron en sus directorios independientes bajo `build/retro-baseline-8653/build/`.
  vcpkg necesitó acceso a su caché local de herramientas; el primer intento sandboxed fue denegado y la compilación
  posterior autorizada terminó correctamente.
- Quest y `master` no se modificaron.

### CTest del baseline, antes de corregir expectativas

Debug y Release reprodujeron los mismos cuatro tests fallidos (21/25 en ambos):

| Test | Evidencia en `8653b998` | Clasificación y corrección |
|---|---|---|
| `SceneLoaderTests` | Esperaba 83 instancias combinadas (22 de arquitectura + 61 objetos), spawn `(-6.5, 3, -3.05)`, posición antigua de Hiriti, un vaso dinámico eliminado y 13 luces. El JSON actual contiene 37 elementos de arquitectura, 90 objetos, 5 animados, 11 luces en objetos y spawn `(10, -17, -3.05)`. | Expectativas de contenido obsoletas. Se dejaron las pruebas del parser con fixtures pequeñas y se hizo el smoke test de escena independiente de los recuentos y coordenadas que cambian. Se conservan las comprobaciones semánticas de Hiriti, objeto dinámico, suelo y luminarias activas. |
| `PhysicsTests` | El total simple no contaba los tramos que reemplazan paredes con vanos. La prueba atravesaba las coordenadas antiguas de la puerta. El spawn se exigía dentro de la antigua recepción. | No se cambió Bullet ni el JSON. El total esperado ahora cuenta los segmentos de pared generados y los colliders animados. La prueba recorre la puerta de acceso real en `(-8.15, 3.9)`: abierta deja pasar; cerrada detiene al jugador cerca del plano. El spawn actual se valida con Bullet, se comprueba la superficie y se mantiene estable tras dos segundos. |
| `NetJuegoTests` | El factory nulo es inyectado a propósito para comprobar el caso offline. El fallo era el hash golden de la escena integrada, no esas aserciones de transporte. | Se conservaron los golden de algoritmo para fixtures sintéticas. Para la escena cambiante se exige captura válida y fingerprint no vacío y reproducible, sin congelar el hash de su contenido. |
| `RetroTests` | La prueba de prioridad trataba `agarrame.ogg` como no verificada, aunque el manifiesto la marca verificada; el test del baseline fallaba en prioridad y ocultación. | Se conserva la cobertura de línea pendiente con `story.hello_gl`; el cursor se fija dentro del primer segmento (1 s) antes de verificar visibilidad, ocultación y prioridad. No se cambiaron transcripciones ni flags `verified`. |

La puerta cerrada no mostró un defecto del motor: con el jugador iniciando en `x=-10`, el cuerpo termina en `x=-8.393`,
antes del plano de la puerta en `x=-8.15`; la variante abierta supera el vano. La prueba parametrizada de puerta
también conserva sus comprobaciones de raycast abierto/cerrado. El test de escena ya no falla por la puerta.

### Investigación de red

- CMake informó `ENet: encontrado; transporte real habilitado`.
- La fábrica nula en `NetJuegoTests` es una dependencia inyectada intencionalmente para ejercitar el diagnóstico
  offline; su mensaje “ENet no está incluido” es el resultado esperado de ese caso, no evidencia de que falte ENet
  en la aplicación.
- `ENetLoopbackTests` usa el transporte ENet real sobre `127.0.0.1`. El primer intento de repetición en baseline
  se ejecutó en paralelo con otra suite que usa el mismo puerto y falló por conexión; al ejecutar las pruebas en
  serie no se reprodujo.
- En la rama corregida, `NetJuegoTests` y `ENetLoopbackTests` pasaron tres ejecuciones consecutivas en Debug y tres
  en Release (12 ejecuciones). Esto valida loopback local, no una sesión LAN de dos equipos.

## Validación de la rama corregida

- `pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug -NoRun`: compilación correcta.
- `ctest --test-dir build/windows-debug --output-on-failure`: **25/25**.
- `pwsh -NoProfile -File .\run-windows.ps1 -Configuration Release -NoRun`: compilación correcta.
- `ctest --test-dir build/windows-release --output-on-failure`: **25/25**.
- Los tests de red descritos arriba se repitieron después de las suites completas.
- `git diff --check`: pendiente de registrar al cerrar el commit correctivo.

## Revisión visual automática

Capturas y métricas en `build/retro-visual-polish-captures/` (fuera de Git). La revisión comprende retícula, Pixel Arc,
escala de potencia, agotamiento/recuperación, ayuda y aviso del objeto, subtítulos, selector clásico/retro, viewmodel,
menú, pausa, F2 y tamaños variados. Las fracciones inyectadas son fixtures de presentación, no interacción ni física.

- Retícula centrada y cuadrada; el arco de estamina y el marcador de potencia se dibujan por separado.
- El indicador de carga muestra el marcador intermedio al 50 % y el arco conserva el estado de estamina independiente.
- La captura de objeto sostenido mantiene la representación en la esquina inferior derecha, la ayuda junto al aviso y
  los subtítulos españoles por encima de la zona inferior ocupada.
- La última captura Release recorrió 37 fases y guardó 40 PNG (incluye recortes de inspección); todas las fases
  registraron `gl_error=0`. Resoluciones reales: `1280x720`, `1920x1080`, `3840x2160`, aspecto `800x900`, ventana
  estrecha `600x900` y ultrapanorámica `3440x1440`.
- Se revisaron visualmente las capturas del HUD sostenido con objeto y subtítulos en `1280x720`, `1920x1080` y
  `3840x2160`: retícula fija, indicadores separados, objeto abajo a la derecha y textos legibles sin colisión. Son
  capturas automáticas de presentación, no validación de interacción.
- La suite pura `EscalaUITests` pasa con referencias 1280x720, 1920x1080, 3840x2160 y DPI sintético. No se cambió
  el DPI del sistema; 125 %/150 % siguen pendientes de prueba real.
- No había captura baseline anterior al pulido; la comparativa disponible es clásico/retro con estado equivalente en
  la rama actual.
- `git diff --check` terminó limpio para los cambios de estabilización.

## QA manual para Carlos y el equipo

Checklist imprimible: [QA_CHECKLIST_CARLOS.md](QA_CHECKLIST_CARLOS.md).

Usar una partida normal, sin fixtures de captura. Conservar screenshots o una grabación corta por bloque y apuntar
resolución, escala de Windows, preset, HUD seleccionado y resultado.

- [ ] F1: cambiar entre HUD clásico y HUD retro; confirmar persistencia tras reiniciar. Verificar que nunca aparecen
      juntos barra inferior/anillo clásico y Pixel Arc/escala angular.
- [ ] En reposo con estamina llena: retícula fija; arco oculto después de la transición de desaparición.
- [ ] Sprint: arco disminuye a aproximadamente 75/50/25 %, permanece visible al parar, agotamiento tenue y distinto
      de lleno, recuperación parcial y desaparición al recuperar todo.
- [ ] Carga E al 0/25/50/75/100 %: solo escala angular; movimiento continuo y monotónico del marcador entre marcas.
      Confirmar cancelación, lanzamiento, pérdida del objeto y ocultación inmediata de la escala.
- [ ] Sprint y carga simultáneos, si la mecánica permite ambos estados; confirmar que cada indicador sigue su fuente.
- [ ] Objeto sostenido: viewmodel, aviso `Objeto recogido`, ayuda de E y subtítulos simultáneos; comprobar ventana
      estrecha y zona de estamina sin recorte ni solape.
- [ ] Activar/desactivar el viewmodel en F1; probar pared cercana, autooclusión, teléfono y soltar/lanzar el objeto.
      Confirmar que el objeto físico sigue en el mundo para otros jugadores.
- [ ] Subtítulos: tamaño normal y grande en F1, español/catalán/gallego, prioridad diálogo/efecto e indicador de texto
      pendiente. No marcar `story.hello_gl` como verificado sin escuchar su audio.
- [ ] Menú, pausa, F1 abierto, editor, F2/estéreo y OpenXR: comprobar que el HUD nuevo respeta los gates establecidos.
- [ ] Repetir en 1280x720, 1920x1080 y 3840x2160 reales; Windows al 100 %, 125 % y 150 %; añadir ventana
      ultrapanorámica y estrecha. Revisar tamaño, alineación física de píxel, anclajes y colisiones.
- [ ] Comparar HUD clásico/retro con idéntico estado y revisar el preset PSX Classic frente a la referencia aprobada.
- [ ] Multijugador: agarre reconocido por host, aviso correcto, liberación y objeto físico remoto. Requiere dos equipos;
      no inferir este resultado del test ENet loopback.

## Pendiente de validación y aprobación

- La revisión visual de esta sesión usa capturas automáticas y pantallas limitadas por el área disponible. No equivale
  a una prueba manual de teclado, DPI real, editor, OpenXR con visor, LAN de dos equipos ni a aprobación del equipo.
- El HUD retro y el viewmodel quedan activados por defecto tras la aprobación manual de la posición del viewmodel.
  El QA manual final de F1, DPI real, otros modos, multijugador LAN y revisión en el equipo sigue pendiente.
- Se mantienen doce subtítulos verificados; solo `story.hello_gl` continúa pendiente de escucha humana.

## Ajustes tras QA manual

- Carlos aprobó la posición inferior derecha del viewmodel. Se activó por defecto y se retiró la etiqueta
  «experimental» de la opción F1; el control sigue disponible para desactivarlo.
- El HUD retro quedó activo por defecto. El indicador circular continúa representando estamina y la potencia usa
  su escala angular independiente; F1 conserva el HUD clásico como alternativa exclusiva.
- `retro_settings.ini` pasa a formato v3. En archivos v1/v2 se promueven a activo únicamente las dos opciones
  visuales introducidas por esta fase; parámetros del preset, ajustes gráficos y preferencias de subtítulos se
  conservan. Como v2 no registraba si los valores `0` de estas opciones eran defaults o una elección expresa,
  esos ceros se interpretan como defaults antiguos. El formato v3 preserva elecciones explícitas `0`.
- Pruebas de persistencia cubren default-on en instalaciones nuevas, migración desde v2, preservación de los demás
  ajustes y roundtrip de opciones v3 desactivadas.
- Tras los cambios: Debug y Release compilaron correctamente; CTest pasó 25/25 en ambas configuraciones.
  `RetroTests` confirmó defaults activos, migración v2 y persistencia de las opciones v3 desactivadas.
- El Release recorrió el harness: 37 fases, 40 PNG y `gl_error=0` en las 37 entradas. Incluye comparativa
  clásico/retro, retícula, estamina, potencia, objeto con subtítulos y capturas a 1280x720, 1920x1080 y 3840x2160.
  Se inspeccionó `retro_held_subtitle.png`: viewmodel abajo a la derecha, sin invadir la retícula; retícula, escala,
  porcentaje, subtítulos, aviso y ayuda son visibles simultáneamente. Las capturas de fixtures no validan interacción.
- El Release leyó `build/windows-release/bin/retro_settings.ini`, un archivo v2 preexistente con HUD retro en `0`;
  el harness de captura no lo guardó y su hash/timestamp permanecieron iguales. La migración y los defaults se
  validaron con pruebas unitarias; no se sobrescribieron preferencias de usuario.
- La captura usa resolución 4K del escritorio y genera 720p/1080p/4K. No hubo cambio de DPI real: Windows 125 % y
  150 %, F1 interactivo y prueba manual siguen pendientes.
