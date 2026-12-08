# Tres acabados de puerta y cinco instancias

Revisión de la escena compartida `aula_informatica_calibrada.json`,
base `feat/redesign-environment` / `04283bb`.

| ID (sin cambios) | Modelo de acabado |
| --- | --- |
| puerta_acceso_laboratorio | Laboratorio verde |
| Puerta_Lab | Laboratorio verde |
| Puerta_Lab_1 | Servicio gris |
| Puerta_Lab_2 | Pasillo madera |
| Puerta_Lab_3 | Pasillo madera |

La asignación visual se ha hecho según los accesos existentes; no pretende
identificar el propietario de cada aula ni cambiar la progresión. Todos
conservan `DoorFrame`, `Door`, los dos tiradores, sus jerarquías, sus
buffers de vértices/índices, curvas de animación, posición, escala,
rotación, ID de portal y todos los cuerpos cinemáticos/estáticos.
No cambian las reglas de llaves ni los sonidos de apertura/cierre.
El panel de inspección, rejillas y desgaste están pintados en el acabado:
no son huecos transparentes ni nuevos elementos de colisión.

Los modelos nuevos se generan con Python estándar, sin Blender, paquetes
externos ni descargas:

    python3 tools/generate_original_doors.py

El generador copia solo los buffers de geometría/animación del rig que ya
tenía el equipo. Crea tres texturas PNG originales incrustadas por modelo
(hoja, tirador, marco), con UV de hoja orientada de manera independiente
en ambas caras. No utiliza los modelos de `extended`: su procedencia y
ausencia de licencia comprobada constan en `assets/licenses/README.md`.

Los tres modelos ocupan 304.380 bytes en total frente a los 3.245.624 del
antiguo GLB que referenciaban las cinco instancias (-90,6% de tamaño de
estos recursos). La versión base queda disponible para otros usos; no se
elimina del repositorio. La reducción de tamaño no es una medición de FPS.

## Validación efectuada

- GlbTests: carga de las tres variantes con texturas UV, jerarquía y
  duración de animación.
- `python3 -m unittest discover -s tests -p test_original_doors.py`:
  comprueba bytes de geometría y animación, UV por ambas caras, y las
  cinco referencias de la escena.
- Comparación contra la escena del commit base: únicamente cambian las
  rutas `model` de cinco puertas; el resto del JSON es semánticamente idéntico.
- Siete pruebas del empaquetador pasan y el paquete real de Quest incluye
  los tres GLB (278 archivos, 60.696.650 bytes en esta revisión aislada).
- Pendiente: ejecutar el juego de escritorio y el APK en un visor; verificar
  acabado bajo linterna, apertura/cierre, bloqueo por llave y sombras.
  Sin comprobación visual en el motor ni sesión física de Quest.
