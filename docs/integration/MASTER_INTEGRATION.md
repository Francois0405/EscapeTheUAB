# Integración final en master

Base: `d7b9953` (respaldo local: `backup/pre-integration-d7b9953`).

## Integrado
- `perf_and_sound_fixes` (`3e01aac`): merge. El commit llevaba marcadores de merge dentro de `AudioManager.cpp` y quitaba `FanTrim`. Prevalece `FanTrim = 0.178` de V7.5 (zumbido demasiado fuerte en Quest); se mantiene `RoomGain`.
- `feat/vr-immersive-interface` (V7.5, 32 commits): merge completo. Conflicto solo en `ServerRoomMix.h` (resuelto con el `FanTrim` de V7.5).
- `integration/presentation-prep` (`530ce7a`): por objetos. Todos los cambios ya estaban en la escena; solo faltaba `caja_material_embalaje_copy_copy_1` (atrezo estático), añadido por id sin tocar el resto del JSON. La rama no queda marcada como mergeada en el grafo.

## Descartado (obsoleto)
- `esp`: la mecánica de piezas escondidas está reimplementada en master (sincronizada por red, 2 piezas, escalado en el colisionador). La versión antigua no compila (`...recogida);)`) y bloquearía el puzle en LAN. Su escena usa la sala de servidores antigua.
- `Cola`, `Issue#5`, `Sliding`: layout previo `EntornVGI/`.
- `dependabot/...`: fuera de alcance de la entrega.
- `audiosHirity`, `finDePartida`, `release_files`: ya en master.

## Pendiente
- `RunResultScreenTests.exe` sigue haciendo `abort()` (no verificado ni modificado).
- Impacto visual del agua: usa el primer rack, no el seleccionado (ver `VICTORY_FX_CONTRACT.md`).
- APK Quest no compilado en esta máquina (sin JDK 17/SDK/NDK ni `pwsh`).
