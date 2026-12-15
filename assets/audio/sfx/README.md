# Foley ambiental del juego

## Pisadas del jugador

- `../paso_1.wav`, `../paso_2.wav`, `../paso_3.wav`: pasos reales de zapatillas sobre hormigón.
- Grabación: Joseph Sardin / BigSoundBank (LaSonothèque), “Footsteps, Shoe on Concrete”, sonido 514.
  Fuente: https://bigsoundbank.com/footsteps-shoe-on-concrete-s0514.html
  Licencia: CC0 1.0 (dominio público), https://creativecommons.org/publicdomain/zero/1.0/
- Tomas aisladas y editadas del repositorio https://github.com/yegors/hard-lines/tree/main/public/audio :
  step-hard-0.wav (cba0f6646e38654e78eeb5b7b2e53fdedd2eb06a),
  step-hard-1.wav (2bac9d00b1d9f19fcee5068270fd3bb687e66b05),
  step-hard-2.wav (576450707fbd57b3beab5747cb0a0f2c41477f4d).
- Adaptación para EscapeTheUAB: recorte del silencio inicial, filtrado suave,
  reflejos interiores cortos, nivelación y fundidos. PCM mono 16 bits, 48 kHz.
  No se reutiliza el ambiente de pasos de Hirity; sus audios y subtítulos siguen intactos.

## Puertas y viento

Recursos originales sintetizados para EscapeTheUAB por el generador
`tools/generate_environment_audio.py` (Python estándar, semillas fijas).
Incluye `door_open.wav`, `door_close.wav` y `wind.wav` (bucle con fundido circular).
PCM mono 16 bits, 22.05 kHz. El generador ya no sobrescribe las pisadas reales.

`door_locked.wav` (115 ms) y `door_unlock.wav` (165 ms) son efectos originales
sintetizados para EscapeTheUAB con `tools/generate_door_lock_audio.py`, que usa
la biblioteca estándar de Python. PCM mono de 16 bits a 22,05 kHz.

## Golpes y silbidos

`knock_table_58.ogg` (tres golpes en una mesa, +4 dB) y `whistle_60.ogg` (silbidos) son las conversiones mono de
las tomas 58 y 60 de Hiro, con `tools/prepare_hirity_hiro.py`. Autoría y licencia sin anotar.

## Reloj de noche (Quest)

`hourly_chime.wav`: aviso original de dos tonos sintetizados (740 y 1040 Hz),
con envolvente suave y final gradual. PCM mono 16 bits, 24 kHz. Creado para
EscapeTheUAB; no procede de otro videojuego.

`plaque.wav` (0,68 s, placas de misión) es un sonido original sintetizado con `tools/generate_plaque_audio.py`.
`behind_scare.wav` (1,05 s, susto «No mires detrás de ti») es un sonido original sintetizado con `tools/generate_scare_audio.py`; no usa grabaciones ni material de otros juegos.

## Tramo final (V7.5)

`final_short_circuit.wav` (2,6 s: salpicadura breve, cortocircuito y apagado de los servidores) es un efecto original
sintetizado con `tools/generate_final_sfx.py` (numpy, semilla fija, sin muestras de terceros). PCM mono 16 bits, 22,05 kHz.
Es un marcador de posición de derechos conocidos: el equipo puede sustituirlo por una grabación propia con el mismo nombre.
