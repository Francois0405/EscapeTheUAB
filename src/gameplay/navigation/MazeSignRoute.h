#pragma once

#include "src/gameplay/navigation/SignPlanner.h"

#include <array>
#include <utility>

namespace game::nav {

struct MazeSignRoute {
	std::vector<glm::vec2> route;
	PlanResult plan;
	glm::vec2 destination{0.0f};
	bool valid{};
};

// Build one scene-authored, deterministic route through the maze. It is computed
// once from the shared scene geometry; player position and network role never
// affect mark placement. `plugs` are doors that stay shut (locked): the route never crosses them. Candidates match the authored maze's interior exit bays.
inline MazeSignRoute BuildMazeSignRoute(const NavMap& map, const glm::vec2& source,
	const std::vector<glm::vec2>& plugs = {})
{
	MazeSignRoute result;
	NavGrid grid;
	grid.Build(map);
	if (!grid.Valid()) return result;
	constexpr std::array<glm::vec2, 3> exits{
		glm::vec2(-6.0f, 19.4f), glm::vec2(-3.0f, 19.4f), glm::vec2(1.5f, 19.6f)
	};
	float longest = -1.0f;
	for (const glm::vec2& exit : exits) {
		if (!InsideLabyrinthFootprint(map, exit)) continue;
		auto route = grid.FindPath(source, exit, plugs);
		if (route.size() < 2) continue;
		const float length = PathLength(route);
		if (length > longest) {
			longest = length;
			result.destination = exit;
			result.route = std::move(route);
		}
	}
	if (result.route.size() < 2) return result;
	SignOptions options;
	options.height = 1.40f;
	options.standoff = 0.018f;
	options.size = 0.22f;
	result.plan = PlanSigns(map, result.route, options);
	result.valid = !result.plan.signs.empty();
	return result;
}

} // namespace game::nav
