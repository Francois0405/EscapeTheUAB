#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>

namespace vr::space
{
	// Applies the same positive-yaw convention used by the OpenXR view transform.
	// The pivot is in the caller's world space (for Quest, head position plus Bullet offset).
	inline glm::vec3 RotatePositionAroundYaw(const glm::vec3& position, const glm::vec3& pivot, float yawRadians)
	{
		if (!std::isfinite(yawRadians)) return position;
		const float c = std::cos(yawRadians), s = std::sin(yawRadians);
		const glm::vec3 relative = position - pivot;
		return pivot + glm::vec3(c * relative.x + s * relative.z, relative.y,
			-s * relative.x + c * relative.z);
	}

	inline glm::quat RotateOrientationByYaw(const glm::quat& orientation, float yawRadians)
	{
		if (!std::isfinite(yawRadians)) return orientation;
		return glm::angleAxis(yawRadians, glm::vec3(0.0f, 1.0f, 0.0f)) * orientation;
	}
}
