#pragma once

// Persist only explicit headset overrides; otherwise inherit editor_mix.json.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

namespace vr::audio_prefs {
struct Mix {
	std::optional<float> effects, ambience, music;
};

inline std::optional<float> ParseGain(const std::string& value)
{
	char* end = nullptr;
	const char* start = value.c_str();
	const float gain = std::strtof(start, &end);
	if (end == start || *end != '\0' || !std::isfinite(gain)) return std::nullopt;
	return std::clamp(gain, 0.0f, 1.0f);
}

inline float StepGain(float gain, int step)
{
	return std::clamp(std::round((gain + 0.1f * step) * 10.0f) / 10.0f, 0.0f, 1.0f);
}
}
