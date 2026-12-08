# Revision Quest: reloj nocturno y auditoría (8 diciembre 2026)

Base revisada: `feat/redesign-environment`, `04283bb`. Cliente autónomo
Android ARM64/OpenXR, no la opción OpenXR del escritorio.

## Cambios de esta revisión

- Reloj digital original asociado al grip del mando izquierdo. Se muestra si
  está a 22–90 cm de la cabeza y cerca de la dirección de la mirada (orientación
  del visor, no seguimiento ocular). Se orienta hacia el usuario, con la misma
  transformación virtual que la cámara, incluidos giro artificial y teletransporte.
- Canvas independiente del menú/subtítulos, dibujado en resolución completa una
  vez por ojo. No añade shaders, dependencias, texturas ni mallas.
- De 00:00 a 06:00, una hora por cada 100 segundos activos. Aviso sonoro original,
  breve vibración del mando izquierdo cuando está disponible y aviso HUD durante
  2,8 segundos. En el menú se configura por separado reloj en mando/HUD,
  sonido y vibración. Las preferencias se guardan en la ruta privada existente.
  Si el mando izquierdo deja de estar localizado, el HUD recupera el reloj.
  La cordura sigue visible; el reloj incorpora también su barra.
- No se cuenta el intervalo que abarca pausa, pantalla del sistema, tracking
  inválido o reanudación. Los avisos no se repiten al permanecer en una hora.
- Incluye `assets/audio/sanity/heartbeat.wav` en la lista de recursos de Android:
  estaba referenciado por el reproductor, pero no se empaquetaba.
- El menú de pausa muestra hora narrativa y tiempo real, y Controles explica
  dónde encontrar el reloj. Se corrige el texto gráfico desactualizado.

La hora 06:00 sigue siendo el objetivo de los diez minutos, no una victoria.
Se preserva el comportamiento previo de Quest/LAN (tiempo extra) porque el
cliente no conecta aún los eventos finales y las pantallas de resultado.

## Auditoría de lo que existe / lo que falta

| Bloque | Estado |
| --- | --- |
| Giro por saltos/suave, movimiento continuo/teletransporte, postura, recentrado, viñeta de confort | Ya implementados; probar en dispositivo |
| Menú en el espacio, puntero, volumen, subtítulos, accesibilidad y LAN | Ya implementados; comprobar legibilidad y uso sentado |
| Puzle deslizante, llave, puertas, agarre/lanzamiento, Hirity | Conectados a interacción compartida; recorrido físico completo pendiente tras cambios de escena |
| Intro, recoger móvil, linterna y objetivos de progresión equivalentes al escritorio | No conectados como flujo completo en QuestEntry; pendiente adaptar al mando, no trasladar movimientos forzados de cámara |
| Final por escape/tiempo: victoria, derrota, reiniciar partida | Pendiente conectar la misma progresión autoritativa; no mostrar victoria por llegar a 06:00 ni forzar cámara del visor |
| Segundo puzle y limpieza en el recorrido | Comprobar cuando se integre la rama del compañero, incluidos colisiones, controles y recompensa |
| Rendimiento | La escena nueva tiene 230 instancias (27 arquitectura + 198 objetos + 5 animados); SCENE_PARITY.md documenta 149 de una revisión anterior. Volver a medir en Quest al recorrer las salas, en ambos perfiles gráficos. No asumir el mismo FPS. |

## Validación

- VrWatchTests: avance, exactamente seis avisos, pausa/reanudación, tiempo extra,
  tracking, cercanía y orientación, posición relativa tras el giro virtual.
- VrMenuTests, DemoRunTests, SanityTests: pasan por compilación C++20 en host con
  `-Wall -Wextra -Werror`.
- Python: 7 pruebas de empaquetado y 4 del lanzador Quest pasan. Se generó el
  paquete de la escena actual (278 archivos, 63.679.179 bytes), incluyendo
  heartbeat.wav y hourly_chime.wav.
- `bash run-quest.sh --no-install`: bloqueado por ausencia del SDK Android y
  vcpkg en el host de revisión. No se instaló nada ni se contactó ADB.
- No se ha compilado el APK, probado el reloj en un visor físico ni verificado
  la fluidez de las nuevas salas. Los umbrales de distancia/mirada y la escala
  serán ajustables en código tras esa prueba.

Prueba manual cuando el propietario tenga el visor listo:
1. Abrir la partida, levantar el mando izquierdo, bajar la mano; verificar que
   no aparece un segundo HUD persistente de tiempo y que no tapa el puzle.
2. Cambiar a HUD; apagar y reactivar pitido/vibración; reiniciar la app y
   comprobar las preferencias. Ocultar el mando izquierdo para comprobar el fallback.
3. En 01:00 (100 s de partida) comprobar pitido, vibración y hora mostrada.
   Abrir pausa y menú del sistema o quitar el visor durante 30 s; reanudar:
   no debe saltar la hora ni caer súbitamente la cordura.
4. Recorrer aula, laboratorio, puzle, puerta, pasillo y laberinto. Verificar
   que se ve la mano/los mandos, la llave es accesible y no se atraviesa el mobiliario.
   Medir tiempos de cuadro en el visor; a 72 Hz hay ~13,9 ms por frame.

## Referencias técnicas

- Khronos OpenXR-SDK-Source, hello_xr:
  https://github.com/KhronosGroup/OpenXR-SDK-Source/tree/main/src/tests/hello_xr
  Ejemplo oficial de poses grip y acciones hápticas.
- Meta OpenXR SDK, XrHandsAndControllers:
  https://github.com/meta-quest/Meta-OpenXR-SDK/tree/main/Samples/XrSamples/XrHandsAndControllers
  Ejemplo nativo de tracking y UI espacial.
- Unity MR example for Meta OpenXR:
  https://github.com/Unity-Technologies/mr-example-meta-openxr
  Referencia de interfaz asociada a la mano, no una dependencia compatible con C++.

Se ha implementado el reloj con APIs y componentes ya existentes en este proyecto.
No se importa código de esas muestras ni se distribuyen recursos de terceros.
