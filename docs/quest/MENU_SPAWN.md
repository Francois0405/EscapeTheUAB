# Quest — legibilidad de interfaz y orientación inicial (2026-12-08)

## Correcciones
- Se recorría UTF-8 dos veces en la medición del ancho, saltando letras y,
  si la última letra era ASCII, leyendo potencialmente más allá del terminador.
  El HUD, reloj, subtítulos y menú ahora comparten la misma lectura acotada.
- Tipografía sans-serif del sistema Android si existe; atlas integrado de ImGui
  como alternativa, con los caracteres españoles y filtrado lineal. No se
  incorporan fuentes ni assets de terceros. La escena no se pixelará.
- Distribución única de filas para puntero y dibujo, huecos claros, cajas con
  límites de ancho/alto, mayor contraste, valores y títulos centrados.
  Se reconstruye el layout al cambiar de página, conservando el fade de salida.
- Los subtítulos tienen un canvas independiente, se ajustan por ancho real,
  conservan todas las palabras y se separan físicamente del HUD de interacción.
- El escenario usa Z arriba, OpenXR Y arriba y -Z delante. El giro anterior
  mapeaba lookDirection a +Z: frente a la pizarra se convertía en su espalda.
  Se corrige la matriz y al primer pose válido con sesión enfocada se alinea
  una sola vez el rig completo a la dirección horizontal de spawn. Se conserva
  la altura, posición, pitch de cabeza y relación entre manos y ojos; no se
  fuerza la mirada en cada frame ni al regresar al juego.
- Sin cambios en la escena JSON, escritorio, controles, protocolo, assets o
  reglas de la partida. Se conservan las preferencias y las mejoras ambientales.

## Bibliotecas y referencias para el siguiente rediseño

| Repositorio | Encaje | Decisión |
| --- | --- | --- |
| [Dear ImGui — Omar Cornut](https://github.com/ocornut/imgui) | C++, MIT, backend Android/GLES3, ya incluido en third_party/imgui | Primera elección. Generar controles y estilos con su API de widgets/draw lists y usar el mismo modelo VrMenuModel. El backend GLES3 oficial sólo sería necesario si se renderiza una textura UI. |
| [Meta OpenXR SDK — TinyUI y XrCompositor_NativeActivity](https://github.com/meta-quest/Meta-OpenXR-SDK) | Ejemplos nativos Quest con puntero, etiquetas, botones y capas compositor | Referencia para UX, tamaño, eventos y composición. Licencia específica Oculus SDK: consultar antes de reutilizar código; no copiar su interfaz ni importar el framework completo. |
| [OpenXR — Khronos](https://github.com/KhronosGroup/OpenXR-Docs/blob/main/specification/sources/chapters/rendering.adoc) | XrCompositionLayerQuad, parte del estándar; independiente de Unity/Unreal | Spike recomendado: renderizar un único panel nativo en una textura y enviar un quad estéreo separado para nitidez. |
| [RmlUi — mikke89](https://github.com/mikke89/RmlUi) | MIT, C++, HTML/CSS-like, soporte Android; necesita adaptar su backend e integrar fuentes | Alternativa de futuro para diseñar menús como páginas CSS; más coste que reutilizar ImGui existente. |
| [Nuklear — Micha Mettke y colaboradores](https://github.com/Immediate-Mode-UI/Nuklear) | MIT o dominio público; una cabecera C, widgets inmediatos | Viable, pero duplica ImGui y exige conexión de eventos y render a XR. |
| [NanoVG — Mikko Mononen](https://github.com/memononen/nanovg) | Dibujo vectorial con GLES2/GLES3; tipografía, curvas, iconos | Útil si se necesita arte vectorial personalizado, no es un sistema de widgets ni de navegación. |

Propuesta visual propia: interfaz de terminal de emergencia UAB, fondo grafito,
acento ámbar y turquesa, reloj de noche independiente, estado de cordura en rosa,
navegación por páginas, botones con feedback háptico. Usar VrMenuModel como
fuente de verdad para mantener las acciones reales del juego. En un spike
posterior: ImGui en FBO RGBA con resolución lógica independiente; convertir la
intersección del rayo a coordenadas UI; actualizar sólo una vez por frame;
enviar una capa quad (respetando maxLayerCount) y conservar el canvas actual
como fallback si falla la creación de la capa. Probar ambos ojos, ray hit,
recentrado, accesibilidad y 72 Hz antes de integrar la nueva arquitectura.
No se añaden repositorios ni dependencias en este parche correctivo.

## Validación
- VrMenuTests (C++20, ASan/UBSan, leak sanitizer desactivado por limitación
  del host): PASS. Decodificación UTF-8 ASCII/acentos/malformada, límites,
  ausencia de solapamiento entre filas de las 11 páginas y navegación.
- VrWatchTests (C++20): PASS. Giro para cuatro direcciones cardinales,
  diagonal y caso real del aula, altura, pitch, rig rígido, reloj.
- Prueba de métricas con el ImGui del repositorio y dos atlas (integrado y
  sans-serif del host): PASS. Los dos contienen todos los acentos españoles
  probados y el ancho medido coincide con CalcTextSizeA de ImGui.
- 39 pruebas Python: PASS.
- APK Android y verificación física Quest 3: PENDIENTES. El host no tiene
  SDK/NDK ni visor. No se declara comprobado el render en hardware.

## Verificación en casa
1. Compilar e instalar desde el repo: `bash run-quest.sh`.
2. Arrancar desde cero mirando al frente físicamente: la pizarra debe quedar
   delante. Girar normalmente, abrir y cerrar el menú, pausar/reanudar:
   no debe repetirse el giro inicial.
3. Probar el menú principal y **todas** las páginas, incluidos teclado IP y
   ajustes de tamaño de texto; probar el puntero y el joystick en ambos ojos.
4. Mirar el reloj y comprobar subtítulos con ayudas de interacción presentes.
5. Revisar logcat: `Quest spawn heading aligned with scene lookDirection` una
   vez por partida, y `Quest HUD: system sans-serif loaded` o embedded fallback.
