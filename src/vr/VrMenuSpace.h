#pragma once
#include "VrSpaceTransforms.h"

namespace vr::menu::space
{
	// A separate rigid title-camera origin, with natural physical head motion.
	// No pitch or per-eye offset is injected by the cinematic camera.
	inline bool EstablishTitle(vr::space::VirtualOriginTransform& origin, const vr::space::RigPose& head,
		const glm::vec3& eye, const glm::vec3& heading)
	{
		if (!vr::space::IsUsablePose(head.position, head.orientation) || !vr::space::IsFinite(eye) ||
			!vr::space::IsFinite(heading) || std::hypot(heading.x, heading.z) < 1e-5f) return false;
		const auto forward = vr::space::HorizontalHeadForward(head.orientation);
		const float yaw = std::atan2(-heading.x, -heading.z) - std::atan2(-forward.x, -forward.z);
		origin.orientation = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
		origin.translation = eye - origin.orientation * head.position;
		return true;
	}

	// Capture once (open/recenter), never use this to follow a moving head.
	inline glm::mat4 Place(const vr::space::RigPose& head, float distance = 1.35f)
	{
		const auto forward = vr::space::HorizontalHeadForward(head.orientation);
		const float yaw = std::atan2(-forward.x, -forward.z);
		return glm::rotate(glm::translate(glm::mat4(1), head.position + forward * distance - glm::vec3(0, .06f, 0)),
			yaw, glm::vec3(0, 1, 0));
	}

	inline bool FrontSide(const glm::mat4& panel, const glm::vec3& eye)
	{
		return glm::dot(glm::vec3(panel[2]), eye - glm::vec3(panel[3])) > 0.02f;
	}
}
