#pragma once

#include "VrSpaceTransforms.h"

#include <algorithm>
#include <cmath>

namespace vr::watch
{
	// Count only intervals bracketed by active frames. Time spent in the system
	// menu, with the headset removed or in our pause menu must not drain the night.
	class ActiveDelta {
	public:
		void Reset() { previousActive_ = false; }
		double Step(double seconds, bool active) {
			const bool advance = previousActive_ && active;
			previousActive_ = active;
			return advance && std::isfinite(seconds) && seconds > 0.0 ? seconds : 0.0;
		}
	private:
		bool previousActive_{};
	};

	// If a frame crosses several boundaries (e.g. a long stall), notify the
	// current hour only. Six is the last event even in a rehearsal's overtime.
	inline int CrossedHour(int before, int after) {
		const int hour = std::clamp(after, 0, 6);
		return hour > before ? hour : 0;
	}

	// A small, readable controller-anchored panel, not a head-locked overlay.
	// Poses must be in the same space. No eye tracking or extra XR extension.
	inline bool Panel(const space::RigPose& head, const space::RigPose& grip,
		bool tracking, glm::mat4& panel) {
		if (!tracking || !space::IsUsablePose(head.position, head.orientation)
			|| !space::IsUsablePose(grip.position, grip.orientation)) return false;
		const glm::quat h = glm::normalize(head.orientation);
		const glm::quat g = glm::normalize(grip.orientation);
		const glm::vec3 center = grip.position + g * glm::vec3(0.0f, 0.045f, 0.065f);
		const glm::vec3 relative = center - head.position;
		const float distance = glm::length(relative);
		if (!std::isfinite(distance) || distance < 0.22f || distance > 0.90f) return false;
		const glm::vec3 normal = -relative / distance;
		if (glm::dot(-normal, h * glm::vec3(0, 0, -1)) < 0.88f) return false;
		const glm::vec3 right = glm::normalize(glm::cross(h * glm::vec3(0, 1, 0), normal));
		const glm::vec3 up = glm::cross(normal, right);
		panel = glm::mat4(glm::vec4(right, 0), glm::vec4(up, 0),
			glm::vec4(normal, 0), glm::vec4(center, 1));
		return true;
	}
}
