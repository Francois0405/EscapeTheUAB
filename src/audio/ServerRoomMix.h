#pragma once
#include <algorithm>
#include <cmath>

namespace audio::server {
struct Room {
    float west{}, east{}, south{}, north{}, doorX{}, doorY{}, floor{}, ceiling{};
    bool valid = false;
};
inline float Smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x*x*(3.0f-2.0f*x); }
inline constexpr float StopGain = 0.00015f;
// The only audible exterior path is the vicinity of the front door. No sound
// through the adjacent classroom or the back of the rack bank.
inline float Target(const Room& r, float x, float y, float z, bool doorOpen) {
    if (!r.valid || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        z < r.floor-0.1f || z > r.ceiling+0.1f) return 0.0f;
    if (x >= r.west && x <= r.east && y >= r.south && y <= r.north) {
        return 0.42f;
    }
    if (y < r.north || y > r.doorY+3.0f || x < r.west || x > r.east) return 0.0f;
    const float d = std::hypot(x-r.doorX, y-r.doorY);
    return (doorOpen ? 0.16f : 0.026f) * Smooth(1.0f-d/3.0f);
}
inline float Approach(float current, float target, float delta) {
    const float dt = std::isfinite(delta) ? std::clamp(delta,0.0f,0.1f) : 0.0f;
    const float seconds = target > current ? 0.75f : 1.35f;
    return current + (target-current)*(-std::expm1(-3.0f*dt/seconds));
}
} // namespace audio::server
