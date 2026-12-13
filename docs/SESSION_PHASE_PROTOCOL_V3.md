# Fases de sesión cooperativa (protocolo v3)

La integración añade un estado autoritativo pequeño para separar la espera, la introducción, la partida activa y
el cierre de una partida. El protocolo anterior solo replicaba el reloj y su indicador `running`; no podía
distinguir la sala de espera de una introducción con reloj detenido. Reutilizar ese bit habría permitido que un
cliente antiguo interpretase una sesión nueva de forma incorrecta.

Por ese motivo se incrementa `kProtocolVersion` de 2 a 3. La negociación ya rechaza versiones distintas durante
el handshake. Los clientes v2 deben actualizarse junto con el host; no se intenta una compatibilidad ambigua ni
se cambia ENet, la huella de escena, los IDs de objetos o el resto de los mensajes existentes.

El evento fiable `kEvFaseSesion` (`0x0141`) lleva un byte: `0 Waiting`, `1 Intro`, `2 Active`, `3 Finished`. El host
es el único que puede publicar transiciones. Al conectar un peer recibe un snapshot de la fase vigente, por lo
que un jugador tardío entra directamente en el estado actual y no vuelve a ejecutar la introducción. Un jugador
que recibió `Waiting` puede participar en la introducción de escritorio existente. Mientras dura, el host publica
el reloj como detenido; lo activa al finalizar la introducción. Quest conserva su seguimiento OpenXR y no mueve la
cabeza artificialmente; cuando Quest actúa como host, iniciar desde el menú avanza de inmediato a `Active`, ya que
no ejecuta la cinemática de escritorio.

La fase `Finished` sigue el estado terminal del reloj existente. Este evento no define una condición de victoria:
el requisito funcional de escape y su evento autoritativo continúan pendientes de la integración de Francho. La
prueba ENet loopback demuestra transporte local, no una partida física entre equipos.
