#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>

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

	// Touch exposes trigger and squeeze as scalar values. Convert them to stable
	// button edges while preserving the inactive-action reset semantics.
	inline ButtonEdges UpdateAnalogButton(bool active, float value, bool& previous, float threshold = 0.55f)
	{
		if (!std::isfinite(value)) active = false;
		if (!std::isfinite(threshold)) threshold = 0.55f;
		threshold = std::clamp(threshold, 0.0f, 1.0f);
		return UpdateButton(active, active && value >= threshold, previous);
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

	enum class TurnMode { Smooth, Snap };

	// Right-stick turning preferences. Smooth is the default; Snap is the comfort option.
	// Speed range and dead zone follow Meta's locomotion-preference guidance (continuous turn is
	// proportional to stick deflection; snap is a fixed step with recentre).
	struct TurnSettings
	{
		static constexpr float kMinSpeed = 45.0f, kMaxSpeed = 180.0f;
		TurnMode mode{TurnMode::Smooth};
		float smoothDegreesPerSecond{90.0f};
		float deadzone{0.15f};
		float snapDegrees{30.0f};
	};

	inline TurnSettings SanitizeTurnSettings(TurnSettings settings)
	{
		if (!std::isfinite(settings.smoothDegreesPerSecond)) settings.smoothDegreesPerSecond = 90.0f;
		if (!std::isfinite(settings.deadzone)) settings.deadzone = 0.15f;
		if (!std::isfinite(settings.snapDegrees)) settings.snapDegrees = 30.0f;
		settings.smoothDegreesPerSecond = std::clamp(settings.smoothDegreesPerSecond, TurnSettings::kMinSpeed, TurnSettings::kMaxSpeed);
		settings.deadzone = std::clamp(settings.deadzone, 0.05f, 0.5f);
		settings.snapDegrees = std::clamp(settings.snapDegrees, 15.0f, 90.0f);
		return settings;
	}

	// Continuous yaw change in radians for one frame. Stick right (+x) turns right, which is a negative
	// yaw in the shared convention (positive yaw = counter-clockwise seen from above). Proportional to the
	// dead-zone-rescaled deflection and to dt, so it is independent of the frame rate.
	inline float SmoothTurnRadians(float horizontal, float deltaSeconds, const TurnSettings& settings)
	{
		if (!std::isfinite(horizontal) || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return 0.0f;
		const TurnSettings s = SanitizeTurnSettings(settings);
		const float magnitude = std::min(std::abs(horizontal), 1.0f);
		if (magnitude <= s.deadzone) return 0.0f;
		const float scaled = (magnitude - s.deadzone) / (1.0f - s.deadzone);
		const float radiansPerSecond = s.smoothDegreesPerSecond * 0.01745329252f;
		const float turn = scaled * radiansPerSecond * std::min(deltaSeconds, 0.1f);
		return horizontal > 0.0f ? -turn : turn;
	}

	// One entry point for both modes. `state` is only used by snap turn and is re-armed while smooth.
	inline float UpdateTurn(SnapTurnState& state, const TurnSettings& settings, bool active, float horizontal, float deltaSeconds)
	{
		if (settings.mode == TurnMode::Snap) {
			return UpdateSnapTurn(state, active, horizontal,
				SanitizeTurnSettings(settings).snapDegrees * 0.01745329252f);
		}
		state.waitingForCenter = true;
		return active ? SmoothTurnRadians(horizontal, deltaSeconds, settings) : 0.0f;
	}

	// Cycle 45 -> 90 -> 135 -> 180 -> 45 (accessible without a menu).
	inline float NextSmoothSpeed(float current)
	{
		const float steps[] = {45.0f, 90.0f, 135.0f, 180.0f};
		for (const float step : steps) if (current < step - 0.5f) return step;
		return steps[0];
	}

	inline std::string SerializeTurnSettings(const TurnSettings& settings)
	{
		std::ostringstream out;
		out << "mode=" << (settings.mode == TurnMode::Snap ? "snap" : "smooth") << '\n'
			<< "smooth_degrees_per_second=" << settings.smoothDegreesPerSecond << '\n'
			<< "deadzone=" << settings.deadzone << '\n'
			<< "snap_degrees=" << settings.snapDegrees << '\n';
		return out.str();
	}

	inline TurnSettings ParseTurnSettings(const std::string& text)
	{
		TurnSettings settings;
		std::istringstream in(text);
		for (std::string line; std::getline(in, line);) {
			const auto eq = line.find('=');
			if (eq == std::string::npos) continue;
			const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
			if (key == "mode") settings.mode = value.rfind("snap", 0) == 0 ? TurnMode::Snap : TurnMode::Smooth;
			else if (key == "smooth_degrees_per_second") settings.smoothDegreesPerSecond = std::strtof(value.c_str(), nullptr);
			else if (key == "deadzone") settings.deadzone = std::strtof(value.c_str(), nullptr);
			else if (key == "snap_degrees") settings.snapDegrees = std::strtof(value.c_str(), nullptr);
		}
		return SanitizeTurnSettings(settings);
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
