#pragma once

#include <algorithm>
#include <cmath>

namespace ds4::input {

struct Stick { float x = 0.0f; float y = 0.0f; };

inline Stick ApplyRadialDeadzone(float x, float y, float deadzone) {
	const float dz = std::clamp(std::isfinite(deadzone) ? deadzone : 0.18f, 0.0f, 0.95f);
	const float magnitude = std::sqrt(x * x + y * y);
	if (!std::isfinite(magnitude) || magnitude <= dz) return {};
	const float bounded = std::min(magnitude, 1.0f);
	const float scaled = (bounded - dz) / (1.0f - dz);
	return {x * (scaled / magnitude), y * (scaled / magnitude)};
}

inline float TriggerPressed(float value, float threshold = 0.45f) {
	return std::isfinite(value) && value >= threshold ? 1.0f : 0.0f;
}

inline float StickCameraDelta(float axis, float sensitivity, float deltaSeconds) {
	if (!std::isfinite(axis) || !std::isfinite(sensitivity) || !std::isfinite(deltaSeconds)) return 0.0f;
	return axis * std::clamp(sensitivity, 0.1f, 4.0f) * std::clamp(deltaSeconds, 0.0f, 0.05f);
}

} // namespace ds4::input
