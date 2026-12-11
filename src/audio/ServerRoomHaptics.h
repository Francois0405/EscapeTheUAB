#pragma once

#include "src/audio/ServerRoomMix.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace audio::server {

// Normalized subtle haptic level for the server bank. Room containment is
// intentional: walls and an open doorway must not extend this effect.
inline float HapticLevel(const Room& room, const glm::vec3& player,
	float nearestRackDistance, float activeRunSeconds, bool active)
{
	if (!active || !Contains(room, player.x, player.y, player.z) || !std::isfinite(nearestRackDistance) || nearestRackDistance >= 2.0f) return 0.0f;
	const float proximity = Smooth(1.0f - nearestRackDistance / 2.0f);
	const float progress = std::clamp(std::isfinite(activeRunSeconds) ? activeRunSeconds / 600.0f : 0.0f, 0.0f, 1.0f);
	return proximity * (0.18f + 0.42f * Smooth(progress));
}

} // namespace audio::server
