#pragma once

// Planificacion de senales en pared: dado un recorrido (polilinea en planta) elige, para cada punto de decision
// (giros, puertas y destino), una cara de pared real donde colocar la flecha, con su normal, altura y direccion
// calculadas respecto a como se acerca el jugador. No dibuja nada: solo devuelve datos.
#include "src/gameplay/navigation/NavGrid.h"
#include "src/gameplay/navigation/NavMap.h"

#include <glm/glm.hpp>

#include <vector>
#include <cstdint>

namespace game::nav {

struct SignPlacement {
	glm::vec3 position{0.0f};   // centro de la senal, ya separado de la pared
	glm::vec3 normal{0.0f};     // hacia el pasillo (apunta al jugador)
	glm::vec3 right{0.0f};      // eje horizontal de la senal visto de frente
	float arrowAngle = 0.0f;    // radianes sobre el plano de la senal desde +right (0 = derecha, pi/2 = arriba)
	bool destination = false;   // senal de llegada (distinta de las intermedias)
	uint8_t variant = 0;        // variante visual determinista de la marca de sangre
	int node = 0;               // indice del vertice del recorrido que justifica la senal
	int hostRect = -1;
	float distanceToNode = 0.0f;
	float routeS = 0.0f;        // distancia a lo largo del recorrido (m) donde esta el punto de decision
};

struct SignOptions {
	float height = 1.55f;        // sobre el suelo
	float standoff = 0.03f;      // separacion con la pared (evita z-fighting)
	float size = 0.55f;          // semilado del cuadro (m)
	float minTurnDegrees = 35.0f;
	float approachDistance = 4.0f;
	float maxCandidateDistance = 6.5f;
	float minSignSpacing = 1.6f;
	float minViewCos = 0.30f;      // cos del angulo entre la normal de la senal y la direccion al lector que se acerca
	float maxIntoWall = 1.0f;      // una flecha no puede apuntar mas hacia la pared que esto (1 = sin limite); destino exento
	float maxNodeDistance = 0.0f;  // > 0: la senal debe quedar a menos de esto del punto de decision (m)
	bool alongRouteOnly = false;   // la flecha indica siempre el sentido del recorrido y se lee ANTES del punto de decision
	std::vector<float> extraNodes; // distancias del recorrido (m) con decision recta (cruces) que tambien llevan senal
};

struct PlanResult {
	std::vector<SignPlacement> signs;
	int unplacedNodes = 0;
};

PlanResult PlanSigns(const NavMap& map, const std::vector<glm::vec2>& route, const SignOptions& options = {});

// Punto de la polilinea a `distance` metros del inicio.
glm::vec2 PointAlong(const std::vector<glm::vec2>& route, float distance);
// Angulo (radianes) de la flecha sobre una senal para que apunte hacia `dir` (horizontal, unitaria).
float ArrowAngleFor(const glm::vec2& dir, const glm::vec2& normal, const glm::vec2& right);

} // namespace game::nav
