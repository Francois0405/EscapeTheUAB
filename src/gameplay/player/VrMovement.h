#pragma once

#include <glm/glm.hpp>

#include <cmath>

namespace gameplay::player
{
	// Maps a normalized head-facing direction and a left-stick vector to horizontal
	// world movement. Analog magnitude is preserved up to 1; diagonals are capped.
	inline glm::vec2 VrMovementVector(const glm::vec2& stick, glm::vec2 forward)
	{
		const float length = glm::length(forward);
		if (!std::isfinite(length) || length < 1.0e-5f) forward = { 0.0f, 1.0f };
		else forward /= length;

		const glm::vec2 right(forward.y, -forward.x);
		glm::vec2 movement = forward * stick.y + right * stick.x;
		const float magnitude = glm::length(movement);
		if (!std::isfinite(magnitude)) return {};
		if (magnitude > 1.0f) movement /= magnitude;
		return movement;
	}
}
