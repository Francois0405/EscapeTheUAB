# Iluminación del laberinto y espécimen contenido (14-12-2026)

Base: `ffaa235` (escena ajustada a mano con el editor F6). No se ha cambiado ningún objeto existente de la
escena; solo se añade `obj_capsula_especimen`.

## Laberinto

Relleno local en el shader (`src/rendering/LocalFill.h`), sin luces nuevas: solo afecta a los fragmentos dentro de
la planta del laberinto. Suelo y las dos orientaciones de muro reciben niveles distintos, el pie de muro queda más
oscuro y el nivel cae con la distancia. Intensidad: `kMazeStrength`. Las flechas del recorrido (shader propio)
suben de brillo para seguir leyéndose sobre el ladrillo iluminado: `shade` en PC y ambiente mínimo en Quest.

## Cápsula central

- Contiene `obj_troll2` sin moverlo (estaba en el laberinto antes de `ffaa235`).
- Peana, tapa, tubos, derrame y cristales: `assets/models/capsula_especimen.obj`.
- Cristal agrietado y con un hueco: pasada aditiva en `src/rendering/SpecimenGlass.h` (PC y Quest).
- El brillo verde sigue a la posición de la cápsula. Si se mueve la cápsula en el editor, mover también el troll.
- Colisión estática de 1,4 × 1,4 m; quedan unos 0,9 m libres hacia las dos mesas contiguas.

Uniforms nuevos (ninguno renombrado): `uMazeFill`, `uMazeFillRect`, `uSpecimenFill`.

## Validación

- Compilado Debug y Release; APK `localDebug` compilada y verificada, sin instalar.
- CTest: 64/65. `SceneLoaderTests` ya fallaba en `ffaa235` (espera las intensidades de las 17 luminarias y la
  escena publicada tiene 14: se quitaron las tres `lab_v2_*_door_light`). Python: 101 pruebas, 2 fallos en `test_lab_navigation`
  previos a estos cambios. Las rutas de `test_player_routes`, que ese fallo dejaba sin ejecutar, se han comprobado
  aparte con la cápsula puesta y pasan.
- Shaders nativos de Quest comprobados con `glslc` (como GLSL ES 3.10).
- Capturas en PC con la linterna apagada. **Sin validar en el visor Quest.**
