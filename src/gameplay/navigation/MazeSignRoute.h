#pragma once

#include "src/gameplay/navigation/SignPlanner.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace game::nav {

// Orientation marks live only on the authored maze walls. Two deterministic routes are derived from the shared scene
// (never from the player or the network role): the way in (entry door -> safe) and the way back (safe -> entry door).
// Only the one that matches the puzzle phase is drawn, so the player never sees contradictory arrows.
struct MazeSignRoute {
	std::vector<glm::vec2> route;
	PlanResult plan;
	glm::vec2 destination{0.0f};
	float clearance = 0.0f;   // agent radius (m) the route was planned with: the path keeps at least this far from walls
	bool valid{};
};

struct MazeGuidance {
	MazeSignRoute toSafe;
	MazeSignRoute toExit;
	glm::vec2 entry{0.0f};          // inside the maze, just behind the entry door
	glm::vec2 safeApproach{0.0f};   // walkable point next to the safe
	bool valid() const { return toSafe.valid && toExit.valid; }
};

enum class MazePhase { ToSafe, ToExit };

// Distances along `route` where it crosses an opening without turning (a real junction): a sign there avoids
// the player wondering whether to take the side branch.
inline std::vector<float> StraightDecisionPoints(const NavGrid& grid, const std::vector<glm::vec2>& route,
	float minSpacing = 3.2f, float turnClearance = 2.2f)
{
	std::vector<float> turnS, out;
	float walked = 0.0f;
	for (std::size_t i = 1; i + 1 < route.size(); ++i) {
		walked += glm::length(route[i] - route[i - 1]);
		turnS.push_back(walked);
	}
	const float total = PathLength(route);
	float last = -1.0e9f;
	for (float s = 1.5f; s < total - 1.5f; s += 0.4f) {
		const bool nearTurn = std::any_of(turnS.begin(), turnS.end(), [&](float t) { return std::abs(t - s) < turnClearance; });
		if (nearTurn || s - last < minSpacing) continue;
		const glm::vec2 p = PointAlong(route, s);
		const glm::vec2 t = glm::normalize(PointAlong(route, s + 0.4f) - PointAlong(route, s - 0.4f));
		const glm::vec2 side(-t.y, t.x);
		bool open = false;
		for (const float sign : { -1.0f, 1.0f }) {
			const glm::vec2 q = p + side * sign * 1.2f;
			open = open || (grid.Walkable(q) && grid.LineWalkable(p, q));
		}
		if (open) { out.push_back(s); last = s; }
	}
	return out;
}

inline MazeSignRoute BuildMazeSignRoute(const NavMap& map, const glm::vec2& from, const glm::vec2& to,
	const std::vector<glm::vec2>& plugs = {})
{
	MazeSignRoute result;
	// Prefer routes that keep >= 0.55 m from every wall (a 1.2 m corridor leaves 0.05 m spare), then relax.
	for (const float clearance : { 0.55f, 0.45f, 0.35f }) {
		NavGrid grid;
		grid.Build(map, GridConfig{ 0.10f, clearance });
		if (!grid.Valid()) continue;
		glm::vec2 a, b;
		if (!grid.Snap(from, 1.6f, a) || !grid.Snap(to, 2.6f, b)) continue;
		auto route = grid.FindPath(a, b, plugs);
		if (route.size() < 2) continue;
		SignOptions options;
		options.height = 1.40f;
		options.standoff = 0.018f;
		options.size = 0.22f;
		options.minViewCos = 0.38f;
		options.maxIntoWall = 0.45f;
		options.maxNodeDistance = 3.2f;
		options.alongRouteOnly = true;
		result.route = std::move(route);
		result.destination = b;
		result.clearance = clearance;
		result.plan = PlanSigns(map, result.route, options);
		auto& signs = result.plan.signs;
		signs.erase(std::remove_if(signs.begin(), signs.end(), [&](const SignPlacement& s) {
			return !InsideLabyrinthFootprint(map, glm::vec2(s.position)); }), signs.end());
		// V7.5: solo en intersecciones reales (>= 3 salidas libres en el punto de giro) y separados al menos 7 m a lo
		// largo del recorrido: el jugador sigue explorando y no ve varias flechas a la vez.
		{
			const auto openExits = [&](const glm::vec2& p) {
				int n = 0;
				for (const glm::vec2 d : { glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1) }) {
					const glm::vec2 q = p + d * 1.1f;
					if (grid.Walkable(q) && grid.LineWalkable(p, q)) ++n;
				}
				return n;
			};
			float lastS = -1.0e9f;
			signs.erase(std::remove_if(signs.begin(), signs.end(), [&](const SignPlacement& s) {
				if (s.destination) return false;
				const glm::vec2 node = PointAlong(result.route, s.routeS);
				if (openExits(node) < 3 || s.routeS - lastS < 7.0f) return true;
				lastS = s.routeS;
				return false;
			}), signs.end());
		}
		// Un cartel de destino sustituye al de giro que queda a menos de 2 m (evita carteles apilados).
		if (signs.size() >= 2 && signs.back().destination) {
			const glm::vec2 dp(signs.back().position), pp(signs[signs.size() - 2].position);
			if (glm::length(dp - pp) < 2.0f) signs.erase(signs.end() - 2);
		}
		result.valid = !signs.empty();
		return result;
	}
	return result;
}

// `entryDoor`: position of the maze door; `safe`: position of the safe (read from the live scene, so a hand-moved
// safe is respected). Returns an invalid guidance when the scene has no connected route.
inline MazeGuidance BuildMazeGuidance(const NavMap& map, const glm::vec2& entryDoor, const glm::vec2& safe,
	const std::vector<glm::vec2>& plugs = {})
{
	MazeGuidance g;
	glm::vec2 low(1.0e9f), high(-1.0e9f);
	for (const Rect& r : map.rects) {
		if (r.id.find("laberinto") == std::string::npos) continue;
		const glm::vec2 side(-r.axis.y, r.axis.x);
		const glm::vec2 e = glm::abs(r.axis) * r.half.x + glm::abs(side) * r.half.y;
		low = glm::min(low, r.center - e);
		high = glm::max(high, r.center + e);
	}
	if (low.x > high.x) return g;
	const glm::vec2 centre = (low + high) * 0.5f;
	g.entry = entryDoor + glm::normalize(centre - entryDoor) * 1.0f;
	g.safeApproach = safe;
	g.toSafe = BuildMazeSignRoute(map, g.entry, safe, plugs);
	if (g.toSafe.valid) {
		g.safeApproach = g.toSafe.destination;
		g.toExit = BuildMazeSignRoute(map, g.safeApproach, g.entry, plugs);
	}
	return g;
}

} // namespace game::nav
