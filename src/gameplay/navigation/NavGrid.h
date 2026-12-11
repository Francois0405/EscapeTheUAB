#pragma once

// Rejilla de transitabilidad + A*. Reutiliza la geometria estatica de la escena (NavMap), asi que sigue
// cualquier cambio de paredes sin mantener un grafo a mano. Se reconstruye solo al cargar la escena.
#include "src/gameplay/navigation/NavMap.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace game::nav {

struct GridConfig {
	float cell = 0.10f;          // m por celda
	float agentRadius = 0.20f;   // radio del jugador + margen
};

class NavGrid {
public:
	void Build(const NavMap& map, const GridConfig& config = {});

	bool Valid() const { return !m_blocked.empty(); }
	int Width() const { return m_w; }
	int Height() const { return m_h; }
	float Cell() const { return m_cfg.cell; }
	bool Walkable(const glm::vec2& p) const;
	bool WalkableCell(int x, int y) const { return x >= 0 && y >= 0 && x < m_w && y < m_h && !m_blocked[Index(x, y)]; }
	glm::ivec2 ToCell(const glm::vec2& p) const;
	glm::vec2 ToWorld(const glm::ivec2& c) const;
	// Celda transitable mas cercana (radio maximo en metros). false si no hay ninguna.
	bool Snap(const glm::vec2& p, float maxRadius, glm::vec2& out) const;
	// Linea recta libre (muestreada a media celda).
	bool LineWalkable(const glm::vec2& a, const glm::vec2& b) const;
	// Camino mas corto simplificado a vertices de giro. Vacio si no hay camino.
	// `blockedDoor` marca puertas intransitables (cerradas con llave): su posicion se trata como un tapon.
	std::vector<glm::vec2> FindPath(const glm::vec2& from, const glm::vec2& to,
		const std::vector<glm::vec2>& plugs = {}, float plugRadius = 0.9f) const;
	int CountWalkable() const;

private:
	size_t Index(int x, int y) const { return static_cast<size_t>(y) * static_cast<size_t>(m_w) + static_cast<size_t>(x); }
	GridConfig m_cfg;
	glm::vec2 m_origin{0.0f};
	int m_w = 0, m_h = 0;
	std::vector<std::uint8_t> m_blocked;
};

// Longitud de una polilinea.
float PathLength(const std::vector<glm::vec2>& path);

} // namespace game::nav
