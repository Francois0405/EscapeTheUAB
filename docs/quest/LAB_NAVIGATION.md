# Laboratorio: uniones y zonas de paso

Escena común: `assets/scenes/aula_informatica_calibrada.json`. No se añade
ningún sistema de colisión, luz, textura externa ni lógica específica de Quest.

- Los tabiques transversales norte/sur penetran ligeramente en las paredes
  laterales, evitando pequeñas ranuras en los encuentros.
- Los tres tramos y los dos dinteles del lado de oficina siguen las medidas y
  centros reales de los marcos. Los tres marcos del pasillo comparten el eje X
  de su pared paramétrica. Los revestimientos interiores se separan 2 mm de
  la cara interior del muro para evitar z-fighting; no tienen cuerpos propios.
- Se retiran las flechas y los chevrons del suelo por decisión de diseño.

## Validación

```sh
python3 tools/validate_lab_layout.py
python3 -m unittest discover -s tests -p test_lab_navigation.py -v
```

El segundo comando comprueba dimensiones de paredes/colisiones, continuidad de
encuentros, centros de marcos, revestimiento, alcance de objetivos desde el
spawn con una expansión conservadora de cajas por 30 cm (radio jugador 25 cm
más 5 cm). Supone hojas
abiertas; no simula la animación ni la cápsula Bullet. Las pruebas existentes
`SceneLoaderTests`, `SceneDoorsTests` y `PhysicsTests` siguen aplicando.

Validación manual pendiente: caminar pegado a los tabiques, atravesar las
puertas abiertas y comprobar las colisiones en Quest.
Mover físicamente el visor sobre una pared (room-scale) no es lo mismo que
choques de la cápsula del joystick; no se modifica aquí el tracking XR.
