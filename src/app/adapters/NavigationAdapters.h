#pragma once

#include <string>

// Guia de orientacion: calcula la ruta hacia el objetivo actual y activa las flechas de las paredes.
// La logica vive en src/gameplay/navigation; aqui solo se presta el estado de la partida.
void resetNavigation();                  // tras cargar o recargar la escena
void updateNavigation(float deltaSeconds, bool gameplayActive);
// Peticion de ayuda del jugador (tecla H): muestra las flechas unos segundos aunque el nivel sea "solo marcadores".
void requestNavigationHelp();
// Solo desarrollo (script de pruebas): fuerza un destino por id de objeto; cadena vacia lo quita.
void setNavigationDebugDestination(const std::string& objectId);
// Texto para depuracion y pruebas.
int navigationActiveSignCount();
bool navigationHasRoute();
