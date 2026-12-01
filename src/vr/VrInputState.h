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

	// ---- Comfort (VR-COMFORT-01) -------------------------------------------------------------------
	// Profiles follow Meta's locomotion guidance: comfort = snap turn + strong vignette, balanced = smooth
	// turn + moderate vignette, free = faster smooth turn without vignette. Changing a single value in the
	// preferences menu marks the profile as Custom.
	enum class ComfortProfile { Comfort, Balanced, Free, Custom };
	enum class LocomotionMode { Continuous, Teleport };

	// Walking speed range for the VR client (desktop speeds are untouched): comfort 1.2, balanced 1.4,
	// free 2.4 m/s (the previous fixed Quest speed).
	constexpr float kMinMoveSpeed = 0.8f, kMaxMoveSpeed = 2.4f;

	struct ComfortSettings
	{
		ComfortProfile profile{ComfortProfile::Balanced};
		TurnSettings turn{};
		float vignette{0.45f};   // 0 = off, 1 = strongest
		float moveSpeed{1.4f};   // m/s
		// Independent of the profile: how the player sits and how they move.
		bool seated{true};
		LocomotionMode locomotion{LocomotionMode::Continuous};
	};

	inline ComfortSettings ProfileSettings(ComfortProfile profile)
	{
		ComfortSettings settings;
		settings.profile = profile;
		switch (profile) {
		case ComfortProfile::Comfort:
			settings.turn.mode = TurnMode::Snap; settings.turn.smoothDegreesPerSecond = 90.0f; settings.vignette = 0.75f; settings.moveSpeed = 1.2f; break;
		case ComfortProfile::Free:
			settings.turn.mode = TurnMode::Smooth; settings.turn.smoothDegreesPerSecond = 120.0f; settings.vignette = 0.0f; settings.moveSpeed = 2.4f; break;
		case ComfortProfile::Balanced:
		case ComfortProfile::Custom:
		default:
			settings.turn.mode = TurnMode::Smooth; settings.turn.smoothDegreesPerSecond = 90.0f; settings.vignette = 0.45f; settings.moveSpeed = 1.4f; break;
		}
		return settings;
	}

	inline ComfortSettings SanitizeComfortSettings(ComfortSettings settings)
	{
		settings.turn = SanitizeTurnSettings(settings.turn);
		if (!std::isfinite(settings.vignette)) settings.vignette = 0.45f;
		settings.vignette = std::clamp(settings.vignette, 0.0f, 1.0f);
		if (!std::isfinite(settings.moveSpeed)) settings.moveSpeed = 1.4f;
		settings.moveSpeed = std::clamp(settings.moveSpeed, kMinMoveSpeed, kMaxMoveSpeed);
		return settings;
	}

	inline std::string SerializeComfortSettings(const ComfortSettings& settings)
	{
		const char* profile = settings.profile == ComfortProfile::Comfort ? "comfort"
			: settings.profile == ComfortProfile::Free ? "free" : settings.profile == ComfortProfile::Custom ? "custom" : "balanced";
		std::ostringstream out;
		out << "profile=" << profile << '\n' << SerializeTurnSettings(settings.turn) << "vignette=" << settings.vignette << '\n'
			<< "move_speed=" << settings.moveSpeed << '\n' << "seated=" << (settings.seated ? 1 : 0) << '\n'
			<< "locomotion=" << (settings.locomotion == LocomotionMode::Teleport ? "teleport" : "continuous") << '\n';
		return out.str();
	}

	// Files written before profiles existed (no "profile=" line) hold values that may come from accidental
	// stick clicks, so they are ignored and the balanced defaults apply.
	inline ComfortSettings ParseComfortSettings(const std::string& text)
	{
		const auto position = text.find("profile=");
		if (position == std::string::npos) return ProfileSettings(ComfortProfile::Balanced);
		ComfortSettings settings;
		const std::string value = text.substr(position + 8, text.find('\n', position) == std::string::npos ? std::string::npos : text.find('\n', position) - position - 8);
		settings.profile = value.rfind("comfort", 0) == 0 ? ComfortProfile::Comfort : value.rfind("free", 0) == 0 ? ComfortProfile::Free
			: value.rfind("custom", 0) == 0 ? ComfortProfile::Custom : ComfortProfile::Balanced;
		settings.turn = ParseTurnSettings(text);
		const auto vignette = text.find("vignette=");
		settings.vignette = vignette == std::string::npos ? 0.45f : std::strtof(text.c_str() + vignette + 9, nullptr);
		const auto speed = text.find("move_speed=");
		settings.moveSpeed = speed == std::string::npos ? ProfileSettings(settings.profile).moveSpeed : std::strtof(text.c_str() + speed + 11, nullptr);
		const auto seated = text.find("seated=");
		settings.seated = seated == std::string::npos ? true : text[seated + 7] != '0';
		settings.locomotion = text.find("locomotion=teleport") != std::string::npos ? LocomotionMode::Teleport : LocomotionMode::Continuous;
		return SanitizeComfortSettings(settings);
	}

	// Edge-triggered stick for menus: +1 / -1 once per deflection, re-armed when the stick returns near centre.
	struct StickStepper
	{
		bool waitingForCenter{true};
		int Update(bool active, float value)
		{
			if (!active || !std::isfinite(value)) { waitingForCenter = true; return 0; }
			if (waitingForCenter) { if (std::abs(value) <= 0.3f) waitingForCenter = false; return 0; }
			if (std::abs(value) < 0.7f) return 0;
			waitingForCenter = true;
			return value > 0.0f ? 1 : -1;
		}
	};

	// How "artificial" the current motion is, 0..1: stick translation or virtual turning only. Physical head
	// motion never contributes, so the vignette does not react to the player moving their own head.
	inline float ArtificialMotion01(float stickMagnitude, float virtualYawRadiansPerSecond)
	{
		const float move = std::isfinite(stickMagnitude) ? std::clamp(stickMagnitude, 0.0f, 1.0f) : 0.0f;
		const float turn = std::isfinite(virtualYawRadiansPerSecond)
			? std::clamp(std::abs(virtualYawRadiansPerSecond) / 1.5707963f, 0.0f, 1.0f) : 0.0f;  // 90 deg/s = full
		return std::max(move, turn);
	}

	// Smooth fade: quick in (~0.15 s), slow out (~0.7 s) so it disappears progressively after stopping.
	struct VignetteState { float value{0.0f}; };
	inline float UpdateVignette(VignetteState& state, float strength, float motion01, float deltaSeconds)
	{
		const float target = std::clamp(strength, 0.0f, 1.0f) * std::clamp(motion01, 0.0f, 1.0f);
		if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return state.value;
		const float tau = target > state.value ? 0.15f : 0.7f;
		state.value += (target - state.value) * (1.0f - std::exp(-std::min(deltaSeconds, 0.1f) / tau));
		if (state.value < 5.0e-3f && target == 0.0f) state.value = 0.0f;
		return state.value;
	}

	// Optical centre of an asymmetric OpenXR frustum in NDC (the vignette must be centred on each eye's axis).
	inline void VignetteCenterNdc(float angleLeft, float angleRight, float angleUp, float angleDown, float& x, float& y)
	{
		const float tl = std::tan(angleLeft), tr = std::tan(angleRight), tu = std::tan(angleUp), td = std::tan(angleDown);
		x = (tr - tl) != 0.0f ? -(tr + tl) / (tr - tl) : 0.0f;
		y = (tu - td) != 0.0f ? -(tu + td) / (tu - td) : 0.0f;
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
