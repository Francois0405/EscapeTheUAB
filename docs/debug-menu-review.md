# Revisión del menú de depuración F1

## Organización aplicada

- **General:** móvil de primera persona, movimiento FPS, estamina, balanceo de cámara, FPS y frustum culling.
- **Física:** estado del mundo Bullet, colisionadores, agarres, posición del jugador, cubo de prueba, vista estereoscópica y OpenXR. Los parámetros de seguimiento de Hirity permanecen junto al gameplay.
- **Escena y objetos:** demo de puerta y estado/reproducción de objetos animados GLB.
- **Gráficos:** presets retro, resolución interna, dithering, imagen, efectos, HUD, subtítulos y diagnóstico de iluminación.
- **Personajes y gameplay:** mirada y expresiones de Hirity, audio y diálogos, tutorial y cordura.
- **Diagnóstico:** instrumentación por frame, percentiles, draw calls, medidas CPU/GPU y diagnóstico de cargas OBJ, texturas y variantes de Hirity.
- **Herramientas:** controles de EntornVGI renderizados dentro de la pestaña y datos de versión/rendimiento de ImGui.

La ventana F1 se mantiene anclada y no es redimensionable ni separable. El contenido de cada pestaña usa una región desplazable. La construcción, dibujo y activación mediante F1 se compilan únicamente en la configuración CMake `Debug`. El overlay de rendimiento es independiente del menú de desarrollo: F9 recorre los modos oculto, FPS normal y FPS avanzado; el selector equivalente está en General.

El modo avanzado muestra FPS arriba a la izquierda y utilización global de CPU, GPU y RAM arriba a la derecha. Linux obtiene GPU mediante NVML cuando está disponible y mediante los contadores de actividad DRM del controlador; GPU solo se muestra cuando existe una medición real, y en los demás casos se indica `N/D`. La lectura se limita a una muestra por segundo. En Quest, que no tiene teclado para F9, estos porcentajes se incluyen en el registro periódico `Quest perf` en lugar de un overlay activado por tecla.

## A. Elementos que convenía reorganizar

- Los nueve paneles anteriores (móvil, Hirity, movimiento, gráficos, iluminación, puerta, física, carga y GLB) compartían el mismo espacio visual como ventanas independientes. Se agruparon por dominio.
- El diagnóstico de carga estaba separado de otras métricas de rendimiento; ahora está en Diagnóstico junto al render y los tiempos de CPU/GPU.
- Hirity mezclaba expresiones, seguimiento y físicas. Expresiones, sonido y diálogo están en Personajes y gameplay; cuerpos, agarres y colisionadores están en Física.
- Los ajustes visuales y HUD estaban bajo una ventana denominada únicamente «Gráficos retro». Se ordenaron en grupos y se añadieron nombres/unidades descriptivos.
- EntornVGI se integra como contenido de la pestaña Herramientas, en lugar de abrirse junto con F1 como otra ventana.

## B. Elementos potencialmente obsoletos

- **Demo ImGui**, **Another Window** y el **Status Menu** son código de demostración heredado. Mezclan widgets de ejemplo con estado temporal/local y, al abrirse, contradicen el requisito de una sola ventana. Se excluyeron del flujo de F1; su código de muestra no se ha borrado. Conviene decidir por separado si se elimina o mantiene como una función de demostración independiente.
- Las opciones de herramientas/ventanas secundarias de ImGui (Metrics, Debug Log, Stack Tool, About y Style Editor) se mantienen condicionadas a su uso desde el menú académico independiente; el panel F1 no las abre como ventanas flotantes.
- La vista estereoscópica de prueba, el cubo dinámico, el halo de luminarias y las variantes faciales numeradas son herramientas de prueba o diagnóstico. Se conservaron porque tienen un efecto funcional, aunque algunos nombres y su utilidad para el flujo normal deberían revisarse.
- Algunas variantes faciales no tienen una descripción funcional en el código. Se muestran con una etiqueta neutral hasta disponer de nombres confirmados.

## C. Mejoras futuras

- Añadir capturas comparables de tiempo por etapa y un botón para reiniciar las ventanas de medición, con límites explícitos a la retención de muestras.
- Medir por separado CPU de carga, decodificación de imagen y subida de texturas; etiquetar siempre la memoria de texturas como estimación y no como telemetría real de GPU.
- Añadir inspección de entidades con filtros por tipo, identificador y estado, evitando crear listas grandes cada frame.
- Añadir inspección de mallas/materiales con conteos de vértices, índices, materiales y referencias compartidas.
- Añadir visualización de colisiones por capa/grupo y una tabla seleccionable de cuerpos dinámicos.
- Reemplazar los nombres faciales neutrales por etiquetas de contenido verificadas y documentar los controles de cámara/render heredados de EntornVGI.
- Revisar por separado las demostraciones ImGui heredadas y decidir si deben ser herramientas de desarrollo explícitas, fuera del panel principal, o si ya no aportan valor.

## Alcance de conservación

Los controles de los paneles de juego anteriores se han trasladado a las pestañas. El contenido principal de EntornVGI se conserva y se dibuja embebido en Herramientas. Los paneles de muestra de ImGui y el Status Menu no se muestran en F1 para evitar ventanas flotantes y widgets de demostración; se documentan aquí como material heredado pendiente de decisión, no como una eliminación del código fuente.
