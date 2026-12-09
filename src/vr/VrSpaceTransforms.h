#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>

#include <cmath>
#include <cstdint>

namespace vr::space
{
	inline bool IsFinite(const glm::vec3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	inline bool IsFinite(const glm::quat& value)
	{
		return std::isfinite(value.w) && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	inline bool IsUsablePose(const glm::vec3& position, const glm::quat& orientation)
	{
		if (!IsFinite(position) || !IsFinite(orientation)) return false;
		const float normSquared = glm::dot(orientation, orientation);
		return std::isfinite(normSquared) && normSquared > 1.0e-8f;
	}

	inline bool HasValidViewTracking(bool positionValid, bool orientationValid,
		std::uint32_t viewCount, std::uint32_t expectedViewCount)
	{
		return positionValid && orientationValid && viewCount == expectedViewCount;
	}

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

	// Persistent tracking-space -> virtual-world transform. Artificial turns rotate this origin
	// around the current tracked head once, then physical head translation follows that rotated basis.
	struct VirtualOriginTransform
	{
		glm::quat orientation{1.0f, 0.0f, 0.0f, 0.0f};
		glm::vec3 translation{0.0f};
	};

	inline RigPose ApplyVirtualOrigin(const RigPose& raw, const VirtualOriginTransform& origin,
		const glm::vec3& playerOffset)
	{
		return {origin.orientation * raw.position + origin.translation + playerOffset,
			glm::normalize(origin.orientation * raw.orientation)};
	}

	// Re-anchors the rigid origin at the tracked head so an artificial yaw changes orientation,
	// not the head's virtual position. Future physical translation is then rotated by the new origin.
	inline void ApplyVirtualTurn(VirtualOriginTransform& origin, const glm::vec3& rawHead,
		float yawDeltaRadians)
	{
		if (!std::isfinite(yawDeltaRadians) || !IsFinite(rawHead)) return;
		const glm::vec3 headBefore = origin.orientation * rawHead + origin.translation;
		origin.orientation = glm::normalize(glm::angleAxis(yawDeltaRadians, glm::vec3(0.0f, 1.0f, 0.0f)) * origin.orientation);
		origin.translation = headBefore - origin.orientation * rawHead;
	}

	// OpenXR reference-space recreation moves the new origin by delta in the previous space.
	// Adjust translation so the same physical point keeps the same virtual position.
	inline void RebaseVirtualOrigin(VirtualOriginTransform& origin, const glm::vec3& newOriginInPreviousSpace)
	{
		if (!IsFinite(newOriginInPreviousSpace)) return;
		origin.translation += origin.orientation * newOriginInPreviousSpace;
	}

	// Legacy per-frame pivot transform retained for tests/comparison only. Runtime poses should use the
	// persistent VirtualOriginTransform above so physical head translation follows virtual yaw.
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

	// Game uses +Z up; OpenXR uses +Y up, -Z forward. Keep the scene's
	// horizontal spawn heading, not its desktop camera pitch.
	inline glm::mat4 GameToXrAtSpawn(const glm::vec3& feet, const glm::vec3& look)
	{
		const float yaw = std::hypot(look.x, look.y) > 1.0e-5f ? std::atan2(look.y, look.x) : glm::half_pi<float>();
		const auto heading = glm::rotate(glm::mat4(1.0f), glm::half_pi<float>() - yaw, glm::vec3(0, 0, 1));
		return glm::rotate(glm::mat4(1.0f), -glm::half_pi<float>(), glm::vec3(1, 0, 0)) *
			glm::translate(heading, -(feet + glm::vec3(0, 0, 1.7f)));
	}

	// Once on entry, map the user's current physical heading to the game spawn.
	// Rotate the complete rig around the head, not individual eyes or controllers.
	inline bool AlignSpawnHeading(VirtualOriginTransform& origin, const RigPose& raw)
	{
		if (!IsUsablePose(raw.position, raw.orientation)) return false;
		const glm::vec3 forward = HorizontalHeadForward(origin.orientation * raw.orientation);
		ApplyVirtualTurn(origin, raw.position, -std::atan2(-forward.x, -forward.z));
		return true;
	}
}
