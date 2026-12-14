# Plan: lag al recoger objetos y puzles multijugador

## Objetivo

Reducir el retardo de respuesta visual del objeto cuando lo recoge un invitado y permitir que pueda completar los
tres puzles jugables con las mismas acciones que en un jugador. Mantener el host como autoridad física y de juego,
sin cambiar el protocolo ENet v2 ni los contratos de escena.

## Punto de partida

- Rama actual: `mejora-conectividad`; existen cambios sin cerrar en interacción, timeline físico, sesión, física,
  pruebas y `docs/MULTIPLAYER_SYNC.md`. Se preservan y se revisan como trabajo previo, no se descartan.
- Ya está implementada la solicitud/confirmación host-autoritativa para el puzle deslizante y el químico, además
  de snapshots iniciales para clientes tardíos. El documento de sincronización ya señala que las acciones
  discretas deben confirmarlas los clientes al host.
- El diff previo reduce el buffer visual de física de 120 ms a 80 ms, evita capturas completas repetidas dentro
  del bucle de agarres y empieza a resolver el objeto asignado al cliente como objeto sostenido para el puzle.
- En Puzle 2, el invitado no resolvía como objeto sostenido el frasco cuya propiedad confirmaba el host. Además,
  el raycast para verter/examinar podía no excluir el cuerpo cinemático replicado de ese frasco.
- La espera inicial de agarre también incluía el viaje de ida y vuelta al host antes de que el invitado moviera su
  representación. El canal autoritativo se conserva y se predice solo la pose de la réplica local.

## Fases y criterios

1. **Auditar** el flujo cliente → host → Bullet → snapshots y las acciones de los puzles 1, 2 y 3. **Hecho:**
   se revisaron las solicitudes de agarre, propiedad, seguimiento y liberación; además tablero/llave/puerta, mezcla,
   limpieza y código.
2. **Corregir** los defectos encontrados con cambios pequeños y pruebas de regresión. **Hecho:**
   se añadió predicción cinemática owner-side con caducidad; se resolvió el objeto sostenido por el invitado para el
   puzle químico; se redujo a 80 ms el buffer y se evitó capturar todos los cuerpos repetidamente por agarre.
   Se mantiene el host autoritativo, la compatibilidad v2, los IDs/JSON, las 17 luces y la separación de autoridad
   física. La predicción queda limitada a la réplica visual local.
3. **Verificar automáticamente.** **Hecho parcialmente:** build Debug de Linux y pruebas de física, interacción,
   puzles y NetGame pasan. En sandbox loopback no pudo enlazar sockets; fuera del sandbox ENet loopback pasa.
   Suite completa (antes del último ajuste de predicción): dentro del sandbox, 55 pasan, ENet y la prueba de
   generación fallan, y `ObjLoaderTests` se omite. ENet pasa al repetirlo con acceso de sockets;
   `HirityInfectionGeneratorTests` requiere `numpy`, ausente en este entorno.
4. **Documentar.** **Hecho:** causa y correcciones registradas aquí y en `docs/MULTIPLAYER_SYNC.md`. La prueba manual
   de host + invitado sigue pendiente; no hubo dos instancias gráficas/equipos.

## Estado de cierre

| Área | Estado | Pendiente |
|---|---|---|
| Respuesta al agarre | Implementado; build y pruebas dirigidas pasan | Medir manualmente la respuesta en dos procesos y LAN |
| Puzle 1, tablero/llave/puerta | Flujo cliente/host y estado fiable auditados; pruebas `NetJuegoTests` y `SharedInteractionRuntimeTests` pasan | Completar manualmente desde invitado |
| Puzle 2, química/tarjeta | Corregida resolución del frasco sostenido y exclusión del raycast; build y pruebas dirigidas pasan | Completar manualmente mezcla/recompensa desde invitado |
| Puzle 3, escoba/código | Flujo de agarre remoto, limpieza autoritativa, snapshot y solicitud de código auditado; pruebas de puzle/red pasan | Completar manualmente limpieza y teclado desde invitado |
| Pruebas automáticas | 5 pruebas dirigidas PASS; ENet loopback PASS fuera del sandbox; suite completa antes del último ajuste: 55 PASS, 2 FAIL dentro del sandbox, 1 omitida; al aislar ENet: PASS | `HirityInfectionGeneratorTests` requiere `numpy`, ausente en este entorno |
| LAN gráfica y PC + Quest | No validado | Requiere instancias/hardware; no inferirlo de CTest |

## Validación manual pendiente

Con host y un invitado en PLAY: invitado recoge, mueve, lanza y suelta varios objetos; repetir con host y ambos
tomando el mismo objeto; observar respuesta local y remota, colisiones y reposo. Completar desde invitado cada
puzle (incluida recompensa, llave e interacción con puerta), comprobar que host y todos los invitados ven el mismo
estado, y conectar un invitado tarde. Registrar ping/tasa de snapshots y capturas si se investigan reportes de
lag residual. LAN entre equipos y Quest son validaciones separadas.
