#pragma once

// Pure proximity mixing, shared by desktop and native Quest audio.
// One waveform, one gain, one weighted 3D position: never add copies of the loop.
#include <algorithm>
#include <cmath>

namespace audio::lamp {
inline constexpr float kRange = 1.65f;
inline constexpr float kInnerRange = 0.35f;
inline constexpr float kMaxHeight = 3.2f;
// Measured asset RMS/peak: -23.0/-16.9 dBFS. Keep this dedicated loop
// 15 dB below the former mix ceiling without changing global ambience.
inline constexpr float kMaxGain = 0.0462f;
// Times to reach about 95% of the requested change, not time constants.
inline constexpr float kAttackSeconds = 0.55f;
inline constexpr float kReleaseSeconds = 1.10f;
inline constexpr float kPositionSeconds = 0.30f;
inline constexpr float kStopGain = 0.00015f;

struct Target {
    float gain = 0.0f;
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline float SmoothStep(float value) {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float Blend(float delta, float seconds) {
    const float dt = std::isfinite(delta) ? std::clamp(delta, 0.0f, 0.1f) : 0.0f;
    return -std::expm1(-3.0f * dt / seconds);
}

inline float ApproachGain(float current, float target, float delta) {
    return current + (target - current) * Blend(delta,
        target > current ? kAttackSeconds : kReleaseSeconds);
}

// Sources have a .position field with x/y/z components. No heap allocations.
// The strongest contribution sets the gain; squared weights set direction only.
template<class Sources, class Position>
Target ComputeTarget(const Sources& sources, const Position& listener) {
    Target result;
    if (!std::isfinite(listener.x) || !std::isfinite(listener.y) || !std::isfinite(listener.z))
        return result;
    float weights = 0.0f;
    float strongest = 0.0f;
    for (const auto& source : sources) {
        const auto& p = source.position;
        const float dx = p.x - listener.x;
        const float dy = p.y - listener.y;
        const float dz = p.z - listener.z;
        const float distance = std::hypot(dx, dy);
        if (!std::isfinite(distance) || !std::isfinite(dz) ||
            dz <= -0.3f || dz >= kMaxHeight || distance >= kRange) continue;
        const float horizontal = SmoothStep((kRange - distance) / (kRange - kInnerRange));
        const float vertical = SmoothStep((kMaxHeight - dz) / 0.8f) * SmoothStep((dz + 0.3f) / 0.3f);
        const float contribution = horizontal * vertical;
        if (contribution <= 0.0f) continue;
        strongest = std::max(strongest, contribution);
        const float weight = contribution * contribution;
        weights += weight;
        result.x += weight * p.x;
        result.y += weight * p.y;
        result.z += weight * p.z;
    }
    if (weights > 0.0f) {
        result.x /= weights;
        result.y /= weights;
        result.z /= weights;
        result.gain = kMaxGain * strongest;
    }
    return result;
}
} // namespace audio::lamp
