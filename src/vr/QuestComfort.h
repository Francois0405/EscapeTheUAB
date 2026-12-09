#pragma once

#include "src/vr/VrInputState.h"

namespace vr::quest_comfort
{
	inline input::ComfortSettings ProfileSettings(input::ComfortProfile profile)
	{
		auto settings = input::ProfileSettings(profile);
		if (profile != input::ComfortProfile::Free) {
			settings.turn.mode = input::TurnMode::Snap;
			settings.turn.smoothDegreesPerSecond = 60.0f;
		}
		return settings;
	}

	inline input::ComfortSettings Defaults()
	{
		// Keep the familiar walking speed and moderate vignette, but use snap turning.
		return vr::quest_comfort::ProfileSettings(input::ComfortProfile::Balanced);
	}

	inline bool HasCurrentVersion(const std::string& text)
	{
		std::istringstream in(text);
		for (std::string line; std::getline(in, line);) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line == "quest_turn_v2=1") return true;
		}
		return false;
	}

	inline input::ComfortSettings Parse(const std::string& text)
	{
		auto settings = input::ParseComfortSettings(text);
		if (!HasCurrentVersion(text) && settings.turn.mode == input::TurnMode::Smooth) {
			settings.turn.mode = input::TurnMode::Snap;
			settings.turn.snapDegrees = 30.0f;
			settings.turn.smoothDegreesPerSecond = 60.0f;
			if (settings.profile == input::ComfortProfile::Free) settings.profile = input::ComfortProfile::Custom;
		}
		return settings;
	}

	inline std::string Serialize(const input::ComfortSettings& settings)
	{
		return "quest_turn_v2=1\n" + input::SerializeComfortSettings(settings);
	}

	inline void AdjustTurn(input::TurnSettings& settings, int step)
	{
		if (settings.mode == input::TurnMode::Snap)
			settings.snapDegrees = std::clamp(settings.snapDegrees + 15.0f * step, 15.0f, 90.0f);
		else
			settings.smoothDegreesPerSecond = std::clamp(settings.smoothDegreesPerSecond + 15.0f * step,
				input::TurnSettings::kMinSpeed, input::TurnSettings::kMaxSpeed);
	}

	// Brief binocular fade before the single discrete yaw step, not a camera animation.
	// Interruptions cancel any pending yaw; a held stick never produces repeat turns.
	struct SnapFade
	{
		enum class Phase { Idle, Out, In };
		Phase phase{Phase::Idle};
		float alpha{};
		float pendingYaw{};

		bool Busy() const { return phase != Phase::Idle; }
		float Step(bool active, float requestedYaw, float seconds)
		{
			if (!active) {
				pendingYaw = 0.0f;
				if (phase == Phase::Out) phase = Phase::In;
			}
			if (active && phase == Phase::Idle && requestedYaw != 0.0f && std::isfinite(requestedYaw)) {
				pendingYaw = requestedYaw;
				phase = Phase::Out;
			}
			const float dt = std::isfinite(seconds) ? std::clamp(seconds, 0.0f, 0.05f) : 0.0f;
			if (phase == Phase::Out) {
				alpha = std::min(1.0f, alpha + dt / 0.075f);
				if (alpha >= 1.0f) {
					const float yaw = pendingYaw;
					pendingYaw = 0.0f;
					phase = Phase::In;
					return yaw;
				}
			} else if (phase == Phase::In) {
				alpha = std::max(0.0f, alpha - dt / 0.125f);
				if (alpha <= 0.0f) phase = Phase::Idle;
			}
			return 0.0f;
		}
	};
}
