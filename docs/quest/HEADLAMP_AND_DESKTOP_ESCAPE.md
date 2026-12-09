# Linterna frontal Quest y ESC en escritorio

## Quest

- Una linterna blanca fría acompaña la mirada en toda la partida, también
  al inclinar la cabeza, girar con el joystick o trasladarse.
- Encendida por defecto. Opciones > Gráficos > Linterna frontal permite
  apagarla y conserva la preferencia local. No consume una batería ni
  cambia las interacciones con objetos. No ilumina el menú principal ni
  la pausa, y se desactiva si el seguimiento deja de ser válido.
- Pose central calculada una sola vez por frame para los dos ojos:
  origen a 5,5 cm sobre la cabeza, cono interior/exterior 12/34 grados,
  atenuación suave. Alcance visual del renderer nativo: hasta 9 m.

Decisión de renderizado: el perfil nativo reserva el primer slot de su
lista compacta, sin aumentar las 17 luces ni tocar los shaders de PC.
En lugar del anterior UBO de 24 cajas y sus intersecciones por píxel,
el visor utiliza la técnica de la linterna del móvil de PC: un mapa de
profundidad de la geometría visible. Se renderiza una sola vez por frame
y se comparte entre ambos ojos. GLES usa 512 × 512 texels (un cuarto de
los 1024 × 1024 de PC), comparación de profundidad filtrada por hardware
en vez de 9 lecturas manuales, y culling conservador por frustum de 76°
y alcance de 9 m. No aumenta la iluminación indirecta.

Las sombras proceden de las mallas OBJ y GLB en su pose actual, incluidos
el modelo y la mirada de Hirity, las puertas animadas y las secciones de
pared con aperturas. Los vidrios no bloquean la luz. No se usan cajas de
colisión para la sombra de la linterna. El perfil Phong aplica el mismo
mapa y conserva los slots y el contrato de datos de PC; únicamente se
adapta una copia del fragment shader a GLES. Si no puede crearse el mapa,
se registra el motivo y se apaga la linterna para no atravesar paredes.
No se cambia el renderizado ni la linterna de escritorio.

La telemetría `Quest perf` incluye el coste GPU de esta pasada y sus
contadores `shadow draws` y `tris`. Al apagar la linterna, ambos son cero.
La frecuencia objetivo sigue siendo 72 Hz (13,89 ms por frame).

## PC

ESC se procesa al pulsar (no al mantener), antes de las condiciones de
cámara FPS y de captura de ImGui. Durante la partida abre la pausa; en
la raíz de pausa reanuda y reinicia el seguimiento del ratón. En un
submenú vuelve primero a la pantalla anterior. La navegación del menú
se reinicia cuando cambia el estado de juego para no arrastrar páginas
de una pausa anterior. No cierra el juego desde el título ni interfiere
con los atajos del editor.

## Validación

- VrMenuTests: políticas de ESC y acceso al ajuste, PASS.
- SharedRenderingTests: transforma la pose, comprueba los planos de
  profundidad, el culling del cono y las poses verticales.
- Prueba local en Mesa GLES 3.2: shader nativo y adaptación Phong
  compilados y enlazados; mapa de profundidad con comparación filtrada,
  sombra triangular (no rectangular) y restauración del viewport.
- Pendiente: build ARM64 y prueba física de ambos ojos (rendimiento,
  alcance, sombras de Hirity y del laberinto). El resultado de Mesa no
  mide los FPS de Quest. No se ha instalado un APK.
