# RAL-01 — iluminación atmosférica retro

> Actualización de continuación RAL (29-11-2026): las limitaciones de build y captura descritas en las secciones históricas se resolvieron con MSBuild y capturas repetidas. El estado actual, incluida la lista de trabajo que sigue pendiente, está al final de este documento.

## Resultado de esta iteración

Se cambió únicamente el término ambiental del shader Phong. Antes, `hemisphere = 0.30 + 0.70 * max(normalWorld.z, 0.0)` dejaba el mismo 0.30 para paredes y caras inferiores. Ahora el factor continuo interpola entre suelo 1.00, pared vertical 0.35 y techo 0.10. `smoothstep` da una transición C1 al pasar por la vertical, incluidas las superficies inclinadas.

El factor afecta a `Iambient`, a la base ambiental y al rebote ya existente. No afecta a `ILlums`: una fuente directa, incluida la linterna, puede iluminar la cara inferior del techo. No se oscurece el material del techo por color ni se cambiaron uniforms, JSON, el límite de 17 luces, presets, Bullet o ENet.

## Auditoría del punto de partida

- El flujo de escritorio dibuja la escena a un framebuffer interno y después aplica `RetroPostFX` o blit. Editor, estéreo F2 y OpenXR evitan ese posprocesado; `RuntimeRenderer.cpp` conserva rutas específicas para esos modos.
- Phong ya implementa hasta 17 luces, fuentes puntuales y focos con atenuación y transición angular, muestras de área, emisiones y uniformes de iluminación indirecta por escena.
- `SceneLighting.cpp` reserva slots 0–3 para fuentes generales y linterna; las luces JSON ocupan 4–16. El shader ya bloquea luz directa con hasta 12 cajas OBB y el rebote con hasta 24 cajas de arquitectura. El rebote actual usa una sonda bajo cada luminaria y cae con distancia; no es GI ni sombra por triángulo.
- `uDirtStrength` añade ruido determinista al albedo, no oclusión. No hay AO horneada general ni pase SSAO en el pipeline.
- La escena calibrada ya tiene iluminación ambiental y trece luminarias declaradas. Los recursos Poly Haven documentados como CC0 están inventariados en `assets/licenses/README.md`; numerosos modelos/texturas aún tienen procedencia incierta. Esta iteración no añade ni sustituye assets.
- La referencia CHERNOZEM se estudió solo como guía de atmósfera low-poly, horror de supervivencia y estética PSX. La página no documenta su implementación de iluminación; no se atribuyen técnicas internas ni se reutilizan recursos. `sm64coopdx` documenta iluminación por vértice, luz ambiental y puntos de luz, útiles como referencia de bajo coste, pero no se trasplantó código.

## Decisiones sobre el resto de fases

| Fase | Estado tras auditoría |
|---|---|
| 1. Techo e indirecta | Implementada en Phong. Falta validar con recorrido visual manual y con una linterna real del juego apuntando al techo. |
| 2. Luminarias | La auditoría confirma 13 luminarias JSON en la escena y 13 slots disponibles (4–16), con focos de 48°/68°, fuente de área y atenuación existentes. Todas usan el mismo color frío `[0.82, 0.94, 1.0]`; la escena carece de variación cálida localizada. No se cambiaron valores sin una captura comparable. |
| 3. AO | No se añadió. El shader no recibe AO de vértice y las texturas existentes no tienen mapas AO verificados. Iterar las 24 cajas indirectas por fragmento supondría trabajo repetido; además, los muebles dinámicos no están incluidos en los oclusores indirectos. Prioridad propuesta: AO horneada en mapas/materiales originales ya verificados, luego una máscara de contacto de bajo coste; no se justifica SSAO todavía. |
| 4. Assets | Sin cambios: se mantienen modelos, dimensiones y colisiones. `assets/licenses/README.md` identifica texturas CC0 verificadas, pero varios grupos de modelos tienen origen incierto; no se importó ningún recurso nuevo ni se atribuyó falsamente una licencia. |
| 5. Polvo | Pendiente de implementación. Debe ser local al cliente, con semilla estable, límite de partículas y distancia de corte; falta validar su coste y exclusión de OpenXR/editor. |
| 6. Bloom/halos/haces | Pendiente de implementación. El framebuffer actual no conserva una máscara emisiva selectiva. Se compararán halos geométricos de bajo coste con un pase de bloom selectivo después de tener mediciones válidas; no se añadió ray marching. |
| 7. Configuración | PSX Classic, Original, Retro Cinematic y editor no se modificaron. La nueva curva ambiental aún no cuenta con control del editor/INI. |
| 8. Plataformas | La implementación de iluminación se compiló en Debug y Release antes de modificar el capturador. Las últimas unidades del capturador se compilaron por separado en Release, sin enlace completo. Linux/macOS y visor OpenXR no se probaron. |
| 9. Evidencia | Se ejecutó captura antes/después, pero la comparación completa no se considera concluyente; ver abajo. |

## Validación ejecutada

- Rama y base: `feature/retro-atmospheric-lighting`; SHA exacto de origen `8653b998b59e7c44105b9f0e3fa7e1953c59d54f` (merge-base y reflog coinciden). Se hizo checkout aislado detached de ese SHA en `build/ral01-baseline`.
- Base y candidata, Debug y Release: compilaciones previas a los últimos cambios del capturador terminaron correctamente. CTest dio 21/25 en las cuatro combinaciones. Los mismos cuatro nombres fallaron en base y candidata: `SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests`, `RetroTests`; `ObjLoaderTests` pasa en ambas. Frente al registro histórico 25/25 de VALIDATION.md, los cuatro fallos ya están presentes en el checkout base actual. No son regresiones de RAL-01.
- `SceneLoaderTests`: aserciones sobre número/contenido de objetos, spawn, collider de Hiriti, collider dinámico del cristal y 13 luces.
- `PhysicsTests`: aserciones sobre conteo de colliders, bloqueo de puerta animada y spawn del jugador. Se dejó física intacta.
- `NetJuegoTests`: falla en `fingerprint: golden value for the calibrated scene`; las menciones a no obtener respuesta de `127.0.0.1:7777` aparecen también en la misma ejecución. No se modificó red ni el protocolo.
- `RetroTests`: fallan `dialogue outranks ambient caption` y `unverified lines can be hidden`; no se modificó subtitulado.
- Repetición de red solicitada: 20/20 fallos en cada grupo base Debug, base Release, candidata Debug y candidata Release (80/80). Los 80 logs informan la misma discrepancia del fingerprint dorado. Es reproducible, no intermitente, y preexistente; el mensaje de transporte local es secundario a esa aserción.
- `ObjLoaderTests`: el checkout base pasa; una iteración candidata falló en las comprobaciones de rebote indirecto y doble cara porque el nuevo fixture GPU dejaba uniforms/estado GL modificados. Se restauró el estado antes de las aserciones originales y el test de doble cara usa modo albedo para medir rasterización sin depender de la nueva curva ambiental. En la candidata actual pasan las aserciones de suelo/pared/techo, luz directa al techo bajo la normal invertida, invariancia al rotar cámara y continuidad de normales inclinadas; el test completo vuelve a pasar sin reducir umbrales.
- Tras añadir el nuevo capturador, compilaron individualmente con MSVC Release `AppState.cpp`, `MainLoop.cpp`, `GpuFrameTimer.cpp` y `RetroCapture.cpp`. El enlace de aplicación y la compilación Debug de estos últimos cambios no están verificados.
- No se hizo una partida manual, prueba LAN con dos equipos, validación con visor ni medida independiente del coste exclusivo de esta curva.

## Capturas y mediciones

Los PNG y CSV antiguos están bajo `build/ral-01-captures/{baseline,after}/` (ignorados por Git). Aunque ambas corridas usaron el renderer `NVIDIA GeForce RTX 5070 Ti/PCIe/SSE2`, las imágenes tienen encuadres y escenas diferentes y la ventana inicial fue 3072×1728. **No son comparativa A/B válida y sus métricas no se deben interpretar como antes/después.**

El capturador se actualizó para seleccionar una fase con `ENTORNVGI_RETRO_CAPTURE_PHASE=official`, fijar el spawn y orientación de escena, reiniciar el balanceo, pausar física/animaciones, forzar ventana 1280×720, preset declarado y VSync desactivado, y registrar escena, pose, dirección, FOV, resolución interna/externa y renderer. El periodo de calentamiento es 120 frames; se toman 300 muestras CPU con mediana y p95. También recoge draw calls y CPU de escena/posprocesado. Consultas GPU distintas rodean la escena y el posprocesado, y se registran mediana/p95 solo al resolver muestras nuevas. La ejecución solicitada (tres procesos independientes por variante, seis capturas totales) no se ha podido completar porque el build de aplicación no llega al enlace en este entorno. Por eso no se afirma coste GPU ni comparativa visual nueva; memoria y coste aislado por efecto siguen pendientes.

El lanzador falló al pedir vcpkg instalar CMake 4.4 en el perfil global denegado. La configuración CMake directa con `VCPKG_MANIFEST_INSTALL=OFF` sí completó usando los paquetes ya presentes, pero los procesos Ninja quedaron bloqueados durante la compilación/regeneración y hubo que interrumpirlos. Se compilaron por separado los cuatro `.cpp` afectados en Release; eso no equivale a un build enlazado. No se consiguió una ejecución nueva de `ENTORNVGI_RETRO_CAPTURE` tras el cambio.

## Referencias consultadas

- [CHERNOZEM (prototype), DeadKir / IntoTheDev](https://deadkir.itch.io/chernozem): referencia artística; la página lo presenta como prototipo de horror cooperativo low-poly con etiquetas PSX/retro.
- [sm64coopdx — Lighting Engine](https://github.com/coop-deluxe/sm64coopdx/blob/dev/docs/lua/guides/lighting-engine.md): referencia técnica sobre iluminación por vértice, color ambiental, luces de punto y modos de aplicación.

## Continuación RAL y MVP visual (29-11-2026)

### Cambios incorporados

- **Iluminación indirecta:** el shader Phong usa la curva continua suelo 1.00, pared 0.35 y techo 0.10. El término directo conserva la linterna y no se aplica un material negro al techo.
- **Acento cálido:** una luminaria existente identificada por ID recibe tinte ámbar localizado, con intensidad reducida para compensar el tinte. Las demás mantienen la iluminación fría de la escena. No cambia el JSON ni los slots de luz.
- **Bloom selectivo experimental:** opción `lampBloom`, desactivada por defecto, usa muestras brillantes cercanas en el único pase de posprocesado. Control disponible en el panel gráfico y persistido en `retro_settings.ini`; PSX Classic no se ha retocado.
- **Polvo local experimental:** `dustParticles` y `dustBudget` controlan puntos 3D deterministas alrededor de lámparas activas a menos de 8 m de cámara. El máximo es 256, el valor inicial 96; no colisionan ni se replican. Se excluye de editor, F2 y OpenXR. Una consulta GPU independiente mide el render del efecto.
- **Sombras frías:** permanecen en las fuentes frías ya declaradas y en el contraste ambiental del preset. No se añadió una nueva luminaria de ventana/pasillo.

### Estado por fase y limitaciones

| Fase | Estado verificable |
|---|---|
| RAL-01 | Curva ambiental implementada; captura fija de techo y prueba de linterna completadas. |
| RAL-02 | Un acento cálido localizado sobre una lámpara existente. La captura conserva contraste frío. El escenario sigue oscuro y requiere ajuste artístico/manual para confirmar legibilidad de todos los puzles. |
| RAL-03 | No se añadió AO nueva. El bloqueo de luz directa y de rebote por cajas arquitectónicas ya existente no equivale a AO de contacto; aún faltan esquinas/muebles y medición de técnica. No se justifica SSAO con el pipeline actual. |
| RAL-04 | No se incorporaron assets. Hay recursos con licencia CC0 inventariados, pero no se encontró una selección nueva de mobiliario con procedencia/licencia y compatibilidad de escala/colisión verificadas durante esta iteración. No se reemplazó ningún objeto. |
| RAL-05 | Polvo opcional implementado y capturado. En la toma de pasillo aparece sutilmente; está anclado a lámparas, con presupuesto y distancia configurables. |
| RAL-06 | Bloom selectivo opcional implementado y comparado. Sigue siendo sutil; no se añadió halo geométrico separado, haz volumétrico ni niebla localizada. |
| RAL-07 | Toggles/slider de polvo y toggle de bloom se guardan en el archivo de preferencias; apagados por defecto e independientes del preset. El editor no usa estos efectos. |
| RAL-08 | Windows Debug/Release, ObjLoaderTests Debug/Release y capturas Release probados. Linux/macOS y hardware OpenXR no disponibles en esta validación; no se afirma QA física de VR o juego completo. |

RAL queda como MVP visual parcial, no como finalización de AO, assets, niebla/haces ni QA manual. No se alteraron Bullet, ENet, autoridad del host, IDs, colisiones, JSON de escena, contrato de uniforms ni límite de 17 luces.

### Desbloqueo y builds

- El SHA origen sigue siendo `8653b998b59e7c44105b9f0e3fa7e1953c59d54f`, confirmado como merge-base de esta rama; no se modificó `master` ni la rama Quest.
- CMake/Ninja quedó atascado durante `try_compile` de ABI aun con un trabajo; no se dejó corriendo. La alternativa efectiva fue `EntornVGI.slnx` con MSVC x64, vcpkg instalado verificado en `build/windows-release/vcpkg_installed`, `VCPKG_DOWNLOADS=build/vcpkg-downloads`, manifiesto desactivado y OutDir/IntDir exclusivos `build/ral-mvp-msbuild/{Debug,Release}`. Se mantuvo la integración clásica de vcpkg para enlazar todas las dependencias.
- MSBuild completó y enlazó `build/ral-mvp-msbuild/Debug/EntornVGI.exe` y `build/ral-mvp-msbuild/Release/EntornVGI.exe` después de los últimos cambios. Los capturadores ejecutaron el EXE Release recién generado, no un binario antiguo. Solo aparecieron avisos ya conocidos `NOMINMAX` y la advertencia de `vswhere.exe` del entorno.
- No se repitieron las 80 ejecuciones de `NetJuegoTests`. Se mantienen los cuatro fallos de base ya diagnosticados: `SceneLoaderTests`, `PhysicsTests`, `NetJuegoTests` (golden fingerprint) y `RetroTests`. No se alteraron esos módulos.
- `ObjLoaderTests` pasó en Debug (7.35 s) y Release (2.89 s). No se ejecutó CTest completo en esta continuación. La matriz completa previa Base/Candidata dio 21/25 en ambas; la misma falla de cuatro tests en base demuestra que no son regresiones de RAL.

### Captura A/B de iluminación

Artefactos reproducibles (PNG/CSV dentro de `build/ral-mvp-final-captures/`, tres procesos por configuración):

- [A/B pasillo PSX Classic](../../build/ral-mvp-final-captures/ab-official.png)
- [A/B linterna directa al techo](../../build/ral-mvp-final-captures/ab-ceiling-flashlight.png)
- [A/B polvo apagado/encendido](../../build/ral-mvp-final-captures/ab-dust-effect.png) (captura final con tamaño de punto habilitado en OpenGL)
- [A/B bloom apagado/encendido](../../build/ral-mvp-final-captures/ab-bloom-effect.png)

Las nueve capturas de pasillo (base, candidata, polvo) comparten escena `laboratorio_retrofuturista_compacto`, ventana 1280×720, render interno 640×360, origen de cámara `(10,-17,-1.34992)`, dirección `(0,1,0)`, FOV 15°, PSX Classic, VSync apagado, simulación pausada, 11 luces activas y GPU `NVIDIA GeForce RTX 5070 Ti/PCIe/SSE2`. Se calentaron 120 frames y se midieron 300. Los hashes PNG coinciden entre las tres repeticiones de cada configuración.

El cambio de iluminación mantiene el suelo legible, oscurece mucho el techo y reduce luz ambiental de las paredes. El nuevo foco cálido aparece localizado en la pared izquierda. El techo recibe la linterna en la toma dirigida hacia arriba; la captura candidata lo ilumina con un parche amplio y brillante. El A/B puede revisarse en las imágenes; la toma de techo intencionalmente incluye el modelo de la linterna y no se usa como vista artística.

Medianas de las tres medianas de proceso para el pasillo: base/candidata CPU total 0.797/0.846 ms; p95 CPU 1.086/1.392 ms; GPU de escena 0.781/0.787 ms; GPU de posprocesado 0.028/0.028 ms; 163 draw calls. Una pasada base tuvo un outlier CPU (1.80 ms de mediana de esa pasada), por lo que estas seis corridas no sostienen una conclusión de regresión/mejora de rendimiento.

El bloom fue medido en tres procesos apagado/encendido, a la misma cámara y condiciones: mediana GPU de posprocesado 0.0280/0.0345 ms (incremento 0.0065 ms); mediana de CPU post 0.0076/0.0084 ms. El A/B visual confirma que es sutil y local. El render de polvo tuvo 300 consultas independientes por proceso y mediana GPU 0.000352 ms; p95 0.000352 ms en estas pasadas, cercano a la resolución práctica de la consulta. La CPU total observada con polvo fue 0.794–0.800 ms de mediana por pasada, sin incremento que se pueda separar del ruido de ejecución. No se mide memoria GPU por efecto. Ninguna prueba implica rendimiento en GPU distinta de la indicada.

Las capturas ambientales son evidencia de renderer, no sustituyen una comprobación humana de que cada puzzle/objeto sea reconocible en una partida, ni una prueba física OpenXR. La cámara de evidencia muestra un corredor de la escena calibrada, no un recorrido de habitación completa.
