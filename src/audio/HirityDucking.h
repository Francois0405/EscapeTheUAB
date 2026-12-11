#pragma once

#include <algorithm>
#include <cmath>

namespace audio::hirity_mix {
inline constexpr float DialogueDuckGain = 0.4216965f; // -7.5 dB
inline constexpr float AttackSeconds = 0.20f;
inline constexpr float ReleaseSeconds = 0.60f;

inline float Approach(float current, bool dialogueActive, float deltaSeconds)
{
	if (!std::isfinite(current)) current = 1.0f;
	const float target = dialogueActive ? DialogueDuckGain : 1.0f;
	const float dt = std::isfinite(deltaSeconds) ? std::clamp(deltaSeconds, 0.0f, 0.1f) : 0.0f;
	const float tau = dialogueActive ? AttackSeconds : ReleaseSeconds;
	// AttackSeconds/ReleaseSeconds describe the perceptible transition interval:
	// the exponential reaches 95% of the target in that duration.
	return current + (target - current) * (-std::expm1(-3.0f * dt / tau));
}
}
