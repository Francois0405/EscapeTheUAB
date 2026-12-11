# Informe de integración — presentación 18-12-2026

Rama: `integration/presentation-prep` (local, **sin push**). Commit inicial: `bd49174`
(`origin/feat/dualshock4-integration`). Commit final: ver `git log -1`.

## Ramas integradas
- `feat/dualshock4-integration` (base).
- `origin/feat/story-progression` — merge; conflicto en `AudioManager.cpp` (se conservan ambos includes y ambos bloques de apagado).
- `origin/puzzle3` — merge; conflictos en `src/CMakeLists.txt`, `InteractionRuntime.h`, `InteractionAdapters.cpp` y el JSON de escena (objetos añadidos al final por ambos lados; 227 ids únicos).
- `origin/master` ya estaba contenido (`a491d37`). `origin/pending-puzzle3` **no se integra**: es un WIP antiguo superseded por `puzzle3`.

## Cambios funcionales
- Puzzle 3: dispositivo `obj_puzzle3_microondas` + teclado de código (4695; solo desde que la mancha está limpia), objetivos nuevos, marcador cian del dispositivo, líneas de Hirity `puzzle3.code_found`/`puzzle3.solved`.
- Navegación: A* sobre rejilla de 0,10 m generada de la escena; carteles-flecha pegados a paredes en nudos de decisión, puertas y destino; ajuste «Ayuda de orientación» (desactivada / solo marcadores / flechas en paredes, por defecto flechas); tecla H pide ayuda. Solo activa tras descubrir a Hirity, en partida offline de escritorio.
- Tests: ver abajo; se actualizaron 3 expectativas obsoletas de tests (llave junto al matraz, mapas normales ≥54, rayo de puerta por la hoja) con justificación en el commit `9f92306`.

## Sistema de rutas
`NavMap` (cajas orientadas y huecos de paredes) → `NavGrid` (A*, 8 vecinos sin cortar esquinas, simplificación por línea de vista, puertas bloqueables) → `SignPlanner` (candidatos en caras de pared, restricciones de longitud, altura libre, distancia a puertas/ventanas, visibilidad desde 4 m, puntuación por orientación). Lógica pura, sin GL, probada en `NavigationTests`. Recalcula al cambiar de objetivo, desviarse >1,6 m o fallar, nunca por frame. Render: pasada de decals existente; sin luces dinámicas.

## Destinos
Puzzle→`obj_tauler`; llave→`obj_llave_puzle1`; escoba→`obj_escoba`; mancha→`obj_mancha_sangre`; código→`obj_puzzle3_microondas`. «Escapar» no tiene destino: la salida/fin de partida aún no existe en el juego (docs/FIN_DE_PARTIDA.md); no se inventa dirección.

## Verificación
- Debug: compilación OK; ctest 54/54 (incluye `CodeLockTests`, `NavigationTests`).
- Release: ver nota final del registro de compilación (la compilación Release instala dependencias vcpkg; estado indicado al final).
- Capturas reales de carteles/rutas generadas con el script de desarrollo (`ENTORNVGI_UI_PAD_SCRIPT` + `ENTORNVGI_UI_CAPTURE`, comandos `tp`/`do`).

## Ejecución
`pwsh -NoProfile -File .\run-windows.ps1 -Configuration Debug` ; tests: `ctest --test-dir build/windows-debug --output-on-failure`.
Recorrido recomendado: intro → descubrir a Hirity → tablero deslizante (flechas) → llave → escoba → limpiar mancha → microondas (teclado 4695).

## Limitaciones y pendientes (honestos)
- **Sin validar físicamente** en esta fase: mando DS4, VR, pantalla 4K/DPI, multijugador LAN.
- Puzzle 3 y objetivos nuevos solo offline (sin sincronización de red inventada). En VR no se puede teclear el código.
- Carteles no están en el renderizador Quest (sin pasada de decals); marcadores sí donde existían antes.
- El radio del agente en la rejilla es 0,20 m (cápsula real 0,25): rutas ligeramente optimistas en pasos estrechos.
- Esquina NW del laberinto inalcanzable en la rejilla.
- **No realizado en este ciclo por alcance:** rediseño visual del panel de misiones, efectos de servidores ligados a eventos de Hirity, auditoría de audio exhaustiva (se revisó que los servidores ya funden con proximidad —`ServerRoomMix.h`— y que el latido se suspende en pausa), mediciones de rendimiento, compilación macOS/Quest.
- Grabaciones por hacer: `GRABACIONES_PENDIENTES.md`.
