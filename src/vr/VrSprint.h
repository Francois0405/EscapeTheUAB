#pragma once

// Voluntary sprint of the Quest client: the left stick click (L3) held while the stick is pushed. No stamina,
// no camera effect (no bobbing, tilt or FOV change); only the walking speed is scaled, with a short ramp so
// the speed change is not a jolt. Releasing, leaving continuous locomotion, opening a menu, losing tracking or
// ending the match drops it at once, so it can never stay latched.
#include <algorithm>

namespace vr::sprint
{
	// PC walks at 3.4 m/s and runs at 5.2 m/s (about 1.5x); in VR a smaller factor is more comfortable.
	inline constexpr float kMultiplier = 1.45f;
	inline constexpr float kRampSeconds = 0.25f;
	inline constexpr float kStickThreshold = 0.18f;

	struct State { float blend{0.0f}; };

	// Returns the speed multiplier for this frame (1 = walking).
	inline float Step(State& state, bool clickHeld, bool allowed, float deltaSeconds)
	{
		if (!allowed) { state.blend = 0.0f; return 1.0f; }
		const float step = kRampSeconds > 0.0f ? std::clamp(deltaSeconds, 0.0f, 0.1f) / kRampSeconds : 1.0f;
		state.blend = clickHeld ? std::min(1.0f, state.blend + step) : std::max(0.0f, state.blend - step);
		return 1.0f + (kMultiplier - 1.0f) * state.blend;
	}
}
