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

	struct RigPose
	{
		glm::vec3 position{0.0f};
		glm::quat orientation{1.0f, 0.0f, 0.0f, 0.0f};
	};

	// Virtual locomotion: the world turns about the player's current head position (pivot, in raw
	// tracking space) and the physics body offset is added afterwards. Applied exactly once to anything
	// that lives in the game world (eyes, hands, controller rays, network poses). The compositor must be
	// given the RAW eye poses, never these, or its reprojection treats the virtual yaw as head motion.
	inline RigPose ApplyVirtualRig(const RigPose& raw, const glm::vec3& pivot, float yawRadians, const glm::vec3& offset)
	{
		return { RotatePositionAroundYaw(raw.position, pivot, yawRadians) + offset,
			RotateOrientationByYaw(raw.orientation, yawRadians) };
	}

	// Horizontal forward of a head orientation in a Y-up tracking space (unit XZ vector, y = 0).
	// Looking straight up or down falls back to the head's up axis so the direction never flips or jumps.
	inline glm::vec3 HorizontalHeadForward(const glm::quat& orientation)
	{
		const glm::quat q = glm::normalize(orientation);
		const glm::vec3 forward = q * glm::vec3(0.0f, 0.0f, -1.0f);
		glm::vec3 flat(forward.x, 0.0f, forward.z);
		if (glm::dot(flat, flat) < 0.04f) {
			const glm::vec3 up = q * glm::vec3(0.0f, 1.0f, 0.0f);
			flat = glm::vec3(up.x, 0.0f, up.z) * (forward.y < 0.0f ? 1.0f : -1.0f);
		}
		const float length = glm::length(flat);
		if (!std::isfinite(length) || length < 1.0e-5f) return glm::vec3(0.0f, 0.0f, -1.0f);
		return flat / length;
	}
}
