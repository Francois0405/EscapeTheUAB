# Tormenta en el menú — PC y Meta Quest

El menú principal conserva la iluminación normal; aproximadamente tres
segundos después de aparecer recibe un destello de tormenta exterior.
Hay cuatro pulsos aislados en un ciclo de 49 segundos, con subida suave
(0,24 s) y descenso (0,72 s). En Quest se emplea el 65 % de la intensidad
del pulso de PC. No se aplica un flash de pantalla completa, ni se añaden
destellos durante la partida o en la pausa.

Las fuentes de luz se calculan a partir de las dos aberturas exteriores
más anchas del escenario. Se sitúan fuera del edificio y se orientan al
interior; usan la oclusión de arquitectura y puertas del shader Phong.
Las superficies transparentes de las ventanas reciben un breve resplandor
adicional sin alterar su transparencia. Si Quest usa el shader de
reserva, solo brillan los cristales, para evitar que una luz sin oclusión
atraviese paredes.

Decisión de renderizado: se reutilizan temporalmente los slots 1 y 2,
normalmente apagados, sin aumentar las 17 luces ni modificar los uniforms.
PC conserva y restaura las luces generales y respeta las activadas
manualmente. No se modifican el JSON, los assets, los menús, la cámara,
la física ni las reglas de la partida.

La lámpara del pasillo `obj_Prop_Light_Wide_mesa_copy_copy_copy` ya no
fuerza el tinte naranja. Usa el blanco frío compartido por las otras
luminarias; conserva el multiplicador de intensidad 0,42 para mantener
el contraste previsto. El cambio está en el constructor común de luces.

Pruebas: `SharedRenderingTests` verifica el color y la intensidad de
las lámparas de la escena, el ciclo de los destellos, las dos aberturas
reales y la oclusión por sus paneles. La apariencia final y el rendimiento
deben confirmarse en el PC y en ambos ojos de Quest.
