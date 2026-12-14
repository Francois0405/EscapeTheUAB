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

// Local unease inside the server room (0..1): starts at the door and grows towards the racks. Presentation only.
inline float Dread(const Room& room, const glm::vec3& player, float nearestRackDistance)
{
	if (!Contains(room, player.x, player.y, player.z)) return 0.0f;
	const float closeness = std::isfinite(nearestRackDistance) ? Smooth(1.0f - nearestRackDistance / 4.0f) : 0.0f;
	return std::clamp(0.35f + 0.65f * closeness, 0.0f, 1.0f);
}

// Progressive in and out; pause, menus, focus loss, disconnect, restart and run end restore at once.
inline float ApproachDread(float current, float target, bool active, float delta)
{
	if (!active) return 0.0f;
	const float step = 1.2f * std::clamp(delta, 0.0f, 0.1f);
	return current + std::clamp(target - current, -step, step);
}

} // namespace audio::server
