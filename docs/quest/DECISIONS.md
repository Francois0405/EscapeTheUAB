# Decisiones de la integración Quest

Registro de decisiones que cambian o acotan lo pedido. Una decisión nueva va al final con fecha.

| Fecha | Decisión | Motivo |
|---|---|---|
| 2026-12-01 | El menú de pausa VR tiene Continuar, Ajustes, Multijugador, Controles y Salir. **No** incluye «Volver al menú principal». | Quest arranca directamente en la partida; no existe pantalla de título que mostrar. Un botón así sería decorativo o tendría que reiniciar el estado del juego, algo que aún no existe en código compartido. Si escritorio añade un reinicio compartido, se conecta aquí. |
| 2026-12-01 | El modelo del menú (`src/vr/VrMenuModel.h`) es lógica pura compartible; escritorio mantiene su presentación ImGui. | «No duplicar la lógica del menú». La presentación VR (panel, puntero, háptica) es lo único específico de Quest. Reutiliza `runtimeui::BuildNetworkStartRequest` y `netgame::ParseEndpoint` para conectar. |
| 2026-12-01 | Los clics de los joysticks no cambian ajustes; todo se cambia desde el menú. | Un clic accidental bajó el giro de 180 a 45 °/s. |
| 2026-12-01 | Pausa: en solitario se detiene la simulación (física, animaciones, Hirity); con red activa solo se bloquean locomoción, giro, interacción y lanzamiento locales. | Pausa local sin detener a los demás jugadores ni la comunicación ENet. |
| 2026-12-01 | «Voces y ambiente» es un único volumen sobre todos los `playOneShot` (`AudioManager::setOneShotVolume`, por defecto 1). | El audio actual solo usa one-shots (Hirity y ambiente); no hay buses separados. Sin efecto en escritorio mientras no se use. |
| 2026-12-01 | Página Gráficos limitada a opciones reales (visibilidad del rayo) más una nota de estado del shader. | No se muestran ajustes retro/calidad que Quest todavía no implementa; llegarán con `phong_shdrML`. |
| 2026-12-01 | Subtítulos en pantalla y su opción de accesibilidad quedan fuera de este hito. | `SubtitleManager` no está integrado en Quest; no se añade un interruptor sin función. |
| 2026-12-01 | El teletransporte se confirma solo con una suelta del stick con tracking; perder tracking, foco o abrir el menú cancela. | Hallazgo de la auditoría independiente: antes, perder el tracking con un arco válido ejecutaba el salto. |
| 2026-12-01 | La guarda de entradas al cerrar el menú no tiene salida por tiempo. | Un control mantenido no debe pasar a actuar por haber esperado 2 s. |
| 2026-12-01 | Canales de actualización: `stable` (master) y `experimental` (ramas `experimental/**`); manifiesto en GitHub Pages, hash SHA-256 obligatorio. | Permite APK de prueba sin tocar la versión estable. La publicación nunca es automática. |
| 2026-12-14 | V7.1: ningún HUD persistente en Quest; reloj y misión solo en las muñecas y en la pausa. Se eliminan las opciones «Mostrar reloj/misiones: HUD» y se ignoran `watch_mode`/`missions_mode` guardados. | Pedido por Carlos tras la prueba física: los elementos fijos rompen la inmersión. |
| 2026-12-14 | Reloj procedural propio en vez de un asset externo. | Sin licencia que verificar ni recurso nuevo que empaquetar; 702 triángulos. |
| 2026-12-14 | Las placas de misión dejan de dibujarse delante de los ojos; queda sonido, vibración derecha y marca «NUEVA». La pista de química pasa al panel de misión y a la pausa. | Eran ventanas fijas a la cabeza; la pista es ayuda de puzle y no puede perderse. |
| 2026-12-14 | Subtítulos y descripciones desactivados por defecto; las preferencias sin la marca `immersive_ui` no cuentan. | Las versiones anteriores guardaban `subtitles=1` sin que nadie lo eligiera. |
| 2026-12-14 | Se conservan las ayudas de puzle al apuntar; abrir, cerrar, agarrar, soltar y lanzar solo durante el tutorial. | No son persistentes y explican puertas cerradas y la mezcla; se pueden desactivar en Accesibilidad. |
