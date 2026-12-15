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
// Master trim of the fan voice, applied after the room/door curve so the proportions between inside, open door
// and closed door stay as authored; the player's "Servidores" slider still scales on top.
// V7.2: the hum was still too loud on Quest and probably on PC. 0.178 = -15 dB, i.e. a further -9 dB from
// the previous 0.5 (-6 dB). It is one shared fan voice, so the rack count cannot stack it.
inline constexpr float FanTrim = 0.178f;
inline bool Contains(const Room& room, float x, float y, float z) {
    return room.valid && std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
        x >= room.west && x <= room.east && y >= room.south && y <= room.north &&
        z >= room.floor && z <= room.ceiling;
}
inline float ExposureMultiplier(bool inside, float activeRunSeconds) {
    if (!inside) return 1.0f;
    const float progress = std::clamp(std::isfinite(activeRunSeconds) ? activeRunSeconds / 600.0f : 0.0f, 0.0f, 1.0f);
    return 3.0f + 5.0f * progress;
}
struct LoadMix { float gain = 1.0f; float pitch = 1.0f; };
// Reuses the active run clock: quiet start (-9 dB) eases to the current authored
// maximum at ten minutes. One shared fan voice keeps the eight racks from stacking.
inline LoadMix Load(float activeRunSeconds) {
    const float t = std::clamp(std::isfinite(activeRunSeconds) ? activeRunSeconds / 600.0f : 0.0f, 0.0f, 1.0f);
    const float s = Smooth(t);
    const float gain = std::pow(10.0f, (-9.0f + 9.0f * s) / 20.0f);
    return {gain, 0.95f + 0.20f * s};
}
// V6.3: the fan hum was too loud in play tests. Every level below is scaled by
// HumTrim (-12 dB); the player's server slider and the master volume are untouched.
inline constexpr float HumTrim = 0.25f;
inline constexpr float RoomGain = 0.42f * HumTrim;       // next to the racks
inline constexpr float OpenDoorGain = 0.16f * HumTrim;   // open doorway, both sides
inline constexpr float ClosedDoorGain = 0.026f * HumTrim;
inline constexpr float InsideRamp = 2.5f;   // metres from the door to the full level
inline constexpr float OutsideRange = 4.5f; // metres at which the hum is gone
// The only audible exterior path is the vicinity of the front door. No sound
// through the adjacent classroom or the back of the rack bank.
inline float Target(const Room& r, float x, float y, float z, bool doorOpen) {
    if (!r.valid || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        z < r.floor-0.1f || z > r.ceiling+0.1f || x < r.west || x > r.east) return 0.0f;
    const float d = std::hypot(x-r.doorX, y-r.doorY);
    if (y >= r.south && y <= r.north)
        return OpenDoorGain + (RoomGain-OpenDoorGain) * Smooth(d/InsideRamp);
    if (y < r.north) return 0.0f;
    // Fade near the lateral limits so walking sideways never cuts the sound off.
    const float side = Smooth(std::min(x-r.west, r.east-x) / 0.8f);
    return (doorOpen ? OpenDoorGain : ClosedDoorGain) * side * Smooth(1.0f-d/OutsideRange);
}
inline float Approach(float current, float target, float delta) {
    const float dt = std::isfinite(delta) ? std::clamp(delta,0.0f,0.1f) : 0.0f;
    const float seconds = target > current ? 0.75f : 1.35f;
    return current + (target-current)*(-std::expm1(-3.0f*dt/seconds));
}
} // namespace audio::server
