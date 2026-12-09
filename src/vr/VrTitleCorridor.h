#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace vr::menu::corridor
{
	// Game-space metres, Z up. The static passage is between the partition
	// at X=7.82 and the external east wall at X=12.15. Floor top is Z=-3.05.
	// Keep the initial eye at normal standing eye height, well away from walls.
	inline constexpr glm::vec3 Eye{9.95f, -13.0f, -1.35f};
	inline constexpr glm::vec3 Heading{0.0f, 1.0f, 0.0f};
	// A conservative view-only room-scale envelope inside the corridor. Its
	// margins include wall cladding, windows and the stereo near plane.
	inline constexpr glm::vec3 Min{8.25f, -19.0f, -2.72f};
	inline constexpr glm::vec3 Max{11.55f, -7.0f, -0.55f};
	inline constexpr float FadeWidth = 0.45f;
	inline constexpr float MenuDistance = 1.55f;

	// Same full-field fade for both eyes, before either can see through a wall.
	// No clamping, artificial head translation or gameplay collision changes.
	inline float BoundaryFade(const glm::vec3& head)
	{
		if (!std::isfinite(head.x) || !std::isfinite(head.y) || !std::isfinite(head.z)) return 1.0f;
		const glm::vec3 d = glm::min(head - Min, Max - head);
		const float clearance = std::min({d.x, d.y, d.z});
		const float t = std::clamp(1.0f - clearance / FadeWidth, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
}
