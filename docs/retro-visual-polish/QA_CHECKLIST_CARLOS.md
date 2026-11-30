# Checklist manual para Carlos

Probar una partida normal, no las fixtures del recorrido automático. Anotar estado del HUD, resolución, DPI de
Windows y resultado; conservar capturas o vídeo de los fallos.

## HUD y mecánicas

- [ ] F1 cambia entre `HUD clásico` y `HUD retro`; la selección persiste al reiniciar.
- [ ] Nunca se muestran a la vez barra inferior/anillo clásico y arco/escala retro.
- [ ] En reposo con estamina llena, la retícula sigue fija y el arco desaparece suavemente.
- [ ] Sprint consume el arco a 75/50/25 %; al parar se queda visible mientras recupera; agotada se distingue de llena;
      recuperación parcial y desaparición al recuperar el máximo.
- [ ] Mantener E: escala angular al 0/25/50/75/100 %, movimiento continuo y monotónico entre marcas.
- [ ] Cancelar, soltar/lanzar y perder el objeto oculta inmediatamente la escala; no cambia la estamina.
- [ ] Sprint y carga coexisten si el gameplay actual permite mantener ambos estados.

## Objeto, viewmodel y subtítulos

- [ ] Objeto sostenido, `Objeto recogido`, ayuda de E, estamina y subtítulos aparecen juntos sin recortes ni solapes.
- [ ] Viewmodel en F1: probar pared próxima, autooclusión, teléfono, salto al soltar/lanzar y conservar el objeto físico
      para otros jugadores.
- [ ] Probar subtítulos a tamaño normal y grande; español, catalán y gallego; prioridad de diálogo/efecto y aviso de
      texto pendiente. `story.hello_gl` solo se verifica tras escucha humana.
- [ ] Volver de F1, pausa y editor o perder el objeto no genera un aviso falso.

## Resoluciones y modos

- [ ] 1280×720, 1920×1080 y 3840×2160 reales: alineación de píxel, legibilidad y anclajes.
- [ ] Windows 100 %, 125 % y 150 %; además una ventana estrecha y una ultrapanorámica.
- [ ] Menú, pausa, F1 abierto, editor, F2/estéreo y OpenXR no muestran el HUD retro fuera de sus gates.
- [ ] Comparar clásico/retro con idéntico estado y confirmar que PSX Classic coincide con el aspecto aprobado.

## Red

- [ ] Dos equipos LAN: agarre reconocido por host, aviso/help correctos, liberación y objeto visible en posición física
      para el otro jugador. El test loopback no sustituye este punto.

El HUD retro y el viewmodel parten ahora activados por defecto tras la aprobación de la posición del objeto.
Este checklist registra la comprobación final de interacción, escalado y modos antes de la integración en `master`.
