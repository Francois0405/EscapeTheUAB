# Scripts de regresion con el juego real

`new_game_flow.txt`: JUGAR -> intro -> jugar -> pausa -> MENU PRINCIPAL -> JUGAR. Cada `do dump` escribe una linea
`DUMP ...` en stderr; las lineas A_inicio y E_nueva deben coincidir (posicion, reloj, Hirity, mancha, checksum fisico).

    cd build/windows-debug/bin
    ENTORNVGI_UI_PAD_SCRIPT=../../../tests/scripts/new_game_flow.txt ENTORNVGI_UI_CAPTURE=<carpeta> ./EntornVGI.exe 2>&1 | grep -E "DUMP|Nueva partida"

`multiplayer_create_room_flow.txt`: MULTIJUGADOR -> CREAR SALA (clic de raton simulado en proceso, `mouse`/`click` con
fracciones de ventana) -> DESCONECTAR -> CREAR SALA otra vez -> VOLVER AL MENU. Debe imprimir dos veces
`Red: host activo en UDP 47614 (socket abierto).`
