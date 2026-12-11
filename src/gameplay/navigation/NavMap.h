#pragma once

// Mapa de navegacion 2D derivado de la escena: cajas estaticas orientadas (paredes, mobiliario fijo) vistas desde
// arriba. Es logica pura (glm, sin OpenGL ni Bullet) para poder probarla con la escena real y con casos sinteticos.
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>

#include <string>
#include <string_view>
#include <limits>
#include <vector>

namespace game::nav {

// Caja orientada en planta. `axis` es el eje local X (unitario); el eje local Y es su perpendicular izquierda.
struct Rect {
	std::string id;
	glm::vec2 center{0.0f};
	glm::vec2 half{0.0f};
	glm::vec2 axis{1.0f, 0.0f};
	float zMin = 0.0f, zMax = 0.0f;
	bool wallLike = false;   // alta (>= 2 m) y fina: admite senales
};

struct DoorPoint { std::string id; glm::vec2 position{0.0f}; };
struct AvoidPoint { glm::vec2 position{0.0f}; float radius = 1.0f; };   // ventanas y otros huecos donde no se coloca nada

struct NavMap {
	std::vector<Rect> rects;
	std::vector<DoorPoint> doors;
	std::vector<AvoidPoint> avoid;
	float floorZ = -3.05f;      // altura del suelo transitable
	glm::vec2 boundsMin{-13.0f, -22.0f};
	glm::vec2 boundsMax{13.0f, 22.0f};
};

// Rectangular footprint of the authored maze walls. Used to keep physical
// wayfinding marks out of university rooms and corridors.
inline bool InsideLabyrinthFootprint(const NavMap& map, const glm::vec2& point, float margin = 0.25f)
{
	glm::vec2 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
	bool found = false;
	for (const Rect& rect : map.rects) {
		if (std::string_view(rect.id).find("laberinto") == std::string_view::npos) continue;
		const glm::vec2 side(-rect.axis.y, rect.axis.x);
		const glm::vec2 extent = glm::abs(rect.axis) * rect.half.x + glm::abs(side) * rect.half.y;
		low = glm::min(low, rect.center - extent);
		high = glm::max(high, rect.center + extent);
		found = true;
	}
	return found && point.x >= low.x - margin && point.x <= high.x + margin &&
		point.y >= low.y - margin && point.y <= high.y + margin;
}

inline glm::vec2 RectLocal(const Rect& r, const glm::vec2& p)
{
	const glm::vec2 d = p - r.center;
	return { glm::dot(d, r.axis), glm::dot(d, glm::vec2(-r.axis.y, r.axis.x)) };
}

// Distancia con signo (negativa dentro) de un punto a la caja engordada `grow` metros.
inline float RectDistance(const Rect& r, const glm::vec2& p, float grow = 0.0f)
{
	const glm::vec2 l = glm::abs(RectLocal(r, p)) - (r.half + glm::vec2(grow));
	return glm::length(glm::max(l, glm::vec2(0.0f))) + std::min(std::max(l.x, l.y), 0.0f);
}

// Segmento a-b contra la caja (engordada `grow`); true si la cruza o la toca.
bool SegmentHitsRect(const Rect& r, const glm::vec2& a, const glm::vec2& b, float grow = 0.0f);

// Extrae los obstaculos estaticos de la escena: cajas con fisica estatica que ocupan la banda de altura del jugador.
// Las paredes con aperturas se parten en paños como hace PhysicsScene, de modo que los huecos de puerta quedan libres.
// Las puertas (objetos animados) no se incluyen: son pasos, y su estado se aplica al planificar (ver NavRoute).
NavMap BuildNavMap(const SceneData& scene, float floorZ);
NavMap BuildNavMap(const std::vector<SceneObject>& objects, const std::vector<SceneAnimatedObject>& doors, float floorZ);

} // namespace game::nav
