| Conjunto | Texturas | Disco (MB) | GPU RGBA8 sin mips (MB) | GPU RGBA8 con mips (MB) |
|---|---:|---:|---:|---:|
| Todos los ficheros de imagen en assets/ (sin imagenes embebidas en GLB) | 254 | 122.5 | 955.1 | 1273.4 |
| Imagenes embebidas en GLB | 12 | 1.2 | 13.3 | 17.7 |
| Cargadas en runtime por alguna escena o ruta fija | 196 | 89.6 | 602.4 | 803.2 |
| Cargadas en runtime y en la escena principal (aula_informatica_calibrada) | 95 | 40.3 | 363.4 | 484.5 |
| Sin referencias o que ningun cargador lee | 70 | 34.2 | 366.0 | 487.9 |

Nota: la subida GPU en escritorio es RGBA8 con mipmaps (loadIMA_SOIL, objLoader); los tamanos 'con mips' son la
estimacion de VRAM de escritorio. Quest limita a 2048 px el lado mayor al decodificar (no los GLB).

Por rol (solo cargadas en runtime):

| Rol | Texturas | Disco (MB) | GPU con mips (MB) |
|---|---:|---:|---:|
| albedo | 182 | 79.6 | 742.9 |
| albedo+other | 2 | 1.1 | 5.3 |
| normal | 5 | 4.8 | 21.7 |
| skybox | 6 | 4.1 | 32.0 |
| ui | 1 | 0.0 | 1.3 |

Duplicados exactos: 25 grupos, 120 ficheros; VRAM duplicada subida dos veces por cache por ruta (solo grupos donde todos se cargan): 19.4 MB.
Casi duplicados (dHash 8x8 <= 3 bits, mismo aspecto; candidatos, no confirmados): 8 grupos.
Referencias a ficheros inexistentes: 4.

Referencias rotas:
- models/Marc/cajaFuerteAbierta.mtl: C:/Safe_Alpha.png
- models/Marc/cajaFuerteAbierta.mtl: C:/Safe_BaseColor.png
- models/Marc/cajaFuerteAbierta.mtl: C:/Safe_Normal.png
- models/Marc/cajaFuerteAbierta.mtl: C:/Safe_Roughness.png
