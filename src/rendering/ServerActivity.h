#pragma once
// Pure, deterministic server activity. Rendering time is supplied once per frame.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace rendering::server_activity {
inline constexpr std::string_view FixtureId = "hirity_core_violet_light";
// White fluorescent over the classroom blackboard: same dip-based flicker as the server fixture, faster and deeper.
inline constexpr std::string_view BoardLampId = "lab_v2_blackboard_light";
// Lamps whose level changes over time. They are guaranteed a Phong slot (see BuildSceneLights).
inline constexpr bool IsDynamicLamp(std::string_view id) { return id == FixtureId || id == BoardLampId; }
using LedLevels = std::array<float, 3>;
inline constexpr LedLevels Steady{1.0f, 1.0f, 1.0f};
inline double visualSeconds = 0.0; // render thread only, not the bake worker
inline void SetTime(double seconds) {
    visualSeconds = std::isfinite(seconds) && seconds >= 0.0 ? seconds : 0.0;
}
inline double Time() { return visualSeconds; }
inline constexpr int RackCount = 7; // obj_servers, obj_servers_1 .. obj_servers_6
inline bool IsRack(std::string_view id) {
    return id == "obj_servers" || (id.size() == 13 && id.substr(0,12) == "obj_servers_" && id[12] >= '1' && id[12] <= '6');
}
inline float Smooth(float x) { x = std::clamp(x,0.0f,1.0f); return x*x*(3.0f-2.0f*x); }
inline float Dip(double t, double start, double duration, float floor) {
    if (t <= start || t >= start+duration) return 1.0f;
    const float u = static_cast<float>((t-start)/duration);
    // Smooth 25% fall, 50% low interval, 25% recovery. No high-frequency strobe.
    return 1.0f-(1.0f-floor)*Smooth(std::min(u,1.0f-u)*4.0f);
}
inline float FixtureScale(std::string_view id, double seconds) {
    if (id == BoardLampId && std::isfinite(seconds) && seconds >= 0.0) {
        const double t = std::fmod(seconds, 23.0);
        return std::min({Dip(t,2.0,0.45,0.10f), Dip(t,2.7,0.30,0.35f), Dip(t,9.4,0.55,0.15f),
            Dip(t,15.8,0.40,0.08f), Dip(t,16.4,0.35,0.30f), Dip(t,20.6,0.7,0.20f)});
    }
    if (id != FixtureId || !std::isfinite(seconds) || seconds < 0.0) return 1.0f;
    const double t = std::fmod(seconds, 31.0);
    return std::min({Dip(t,3.8,0.75,0.24f), Dip(t,11.1,0.95,0.36f),
        Dip(t,19.5,0.62,0.18f), Dip(t,27.0,1.1,0.30f)});
}
inline std::uint32_t Hash(std::string_view text) {
    std::uint32_t h=2166136261u; for (unsigned char c : text) { h ^= c; h *= 16777619u; } return h;
}
inline LedLevels RackLevels(std::string_view id, double seconds) {
    if (!IsRack(id)) return Steady;
    if (!std::isfinite(seconds) || seconds < 0.0) seconds=0.0;
    const auto h=Hash(id);
    LedLevels out{};
    for (unsigned i=0; i<out.size(); ++i) {
        const double phase = static_cast<double>((h >> (i*8)) & 255u)/255.0;
        const double period = (i==0 ? 1.55 : i==1 ? 2.15 : 3.2) + phase*0.65;
        const double p=std::fmod(seconds/period+phase*2.7+i*0.23,1.0);
        const float pulse=Smooth(static_cast<float>((0.5-std::abs(p-0.5))*2.0));
        // Existing Ke values exceed one: scale before shader saturation.
        out[i]=(i==0 ? 0.12f : 0.035f)+(i==0 ? 0.54f : 0.63f)*pulse;
    }
    return out;
}
inline float MaterialScale(std::string_view name, const LedLevels& levels) {
    if (name=="led_mint") return levels[0];
    if (name=="led_sky") return levels[1];
    if (name=="led_butter") return levels[2];
    return 1.0f;
}
} // namespace rendering::server_activity
