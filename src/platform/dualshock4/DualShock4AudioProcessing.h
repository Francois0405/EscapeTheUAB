#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ds4::audio {

inline float downmixFrameToMono(const std::int16_t* frame, std::size_t channels) {
	if (frame == nullptr || channels == 0) return 0.0f;
	double sum = 0.0;
	for (std::size_t channel = 0; channel < channels; ++channel)
		sum += static_cast<double>(frame[channel]) / 32768.0;
	return static_cast<float>(sum / static_cast<double>(channels));
}

inline float downmixFrameToMono(const float* frame, std::size_t channels) {
	if (frame == nullptr || channels == 0) return 0.0f;
	double sum = 0.0;
	for (std::size_t channel = 0; channel < channels; ++channel)
		sum += std::isfinite(frame[channel]) ? frame[channel] : 0.0f;
	return static_cast<float>(sum / static_cast<double>(channels));
}

inline float applyGainWithSoftLimit(float sample, float gain) {
	const float amplified = sample * gain;
	constexpr float knee = 0.80f;
	constexpr float range = 0.15f;
	const float magnitude = std::abs(amplified);
	if (magnitude <= knee) return amplified;
	const float limited = knee + range * std::tanh((magnitude - knee) / range);
	return std::copysign(std::min(limited, 0.95f), amplified);
}

} // namespace ds4::audio
