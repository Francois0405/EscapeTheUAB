#pragma once

#include <algorithm>
#include <cmath>

namespace vr::input
{
	struct ButtonEdges
	{
		bool down{};
		bool pressed{};
		bool released{};
	};

	// An inactive action is a tracking/focus reset, not a user release gesture.
	inline ButtonEdges UpdateButton(bool active, bool value, bool& previous)
	{
		if (!active) {
			previous = false;
			return {};
		}
		const ButtonEdges edges{ value, value && !previous, !value && previous };
		previous = value;
		return edges;
	}

	struct Stick
	{
		float x{};
		float y{};
	};

	struct SnapTurnState { bool waitingForCenter{ true }; };

	// One 30-degree turn per deflection; require recentering after focus/tracking loss.
	inline float UpdateSnapTurn(SnapTurnState& state, bool active, float horizontal,
		float snapRadians = 0.5235987756f)
	{
		if (!active || !std::isfinite(horizontal)) {
			state.waitingForCenter = true;
			return 0.0f;
		}
		if (state.waitingForCenter) {
			if (std::abs(horizontal) <= 0.25f) state.waitingForCenter = false;
			return 0.0f;
		}
		if (std::abs(horizontal) < 0.75f) return 0.0f;
		state.waitingForCenter = true;
		return horizontal > 0.0f ? -snapRadians : snapRadians;
	}

	inline Stick ApplyRadialDeadzone(float x, float y, float deadzone)
	{
		if (!std::isfinite(x) || !std::isfinite(y)) return {};
		x = std::clamp(x, -1.0f, 1.0f);
		y = std::clamp(y, -1.0f, 1.0f);
		if (!std::isfinite(deadzone)) deadzone = 0.15f;
		deadzone = std::clamp(deadzone, 0.0f, 0.99f);
		const float magnitude = std::sqrt(x * x + y * y);
		if (!(magnitude > deadzone)) return {};
		const float scaled = (std::min(magnitude, 1.0f) - deadzone) / (1.0f - deadzone);
		const float factor = scaled / magnitude;
		return { x * factor, y * factor };
	}
}
