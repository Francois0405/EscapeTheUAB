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
// Damaged UAB sign in the classroom: not a light, only its emission and halo falter.
inline constexpr std::string_view SignId = "obj_logo_uab_aula";
// Lamps whose level changes over time. They are guaranteed a Phong slot (see BuildSceneLights).
inline constexpr bool IsDynamicLamp(std::string_view id) { return id == FixtureId || id == BoardLampId; }
using LedLevels = std::array<float, 3>;
inline constexpr LedLevels Steady{1.0f, 1.0f, 1.0f};
inline double visualSeconds = 0.0; // render thread only, not the bake worker
inline void SetTime(double seconds) {
    visualSeconds = std::isfinite(seconds) && seconds >= 0.0 ? seconds : 0.0;
}
inline double Time() { return visualSeconds; }
// The rack bank of the current scene, east to west. Explicit ids: other scene models with "rack" in their
// name (test tube racks) are not servers. tools/hirity_infection/config.json lists the same ids.
inline constexpr std::array<std::string_view, 8> RackIds{"obj_servers_1_copy", "obj_servers_1", "obj_servers_2",
    "obj_servers_3", "obj_servers_4", "obj_servers_5", "obj_servers_6", "obj_servers_1_copy_copy"};
inline constexpr int RackCount = static_cast<int>(RackIds.size());
inline bool IsRack(std::string_view id) {
    return std::find(RackIds.begin(), RackIds.end(), id) != RackIds.end();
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
    if (id == SignId && std::isfinite(seconds) && seconds >= 0.0) {
        // A tired sign: slow breathing plus a few soft, uneven sags. Never below 0.4, never a strobe.
        const double t = std::fmod(seconds, 17.0);
        const float breathe = 0.94f + 0.06f * static_cast<float>(std::sin(t * 6.283185307179586 * 3.0 / 17.0));
        return breathe * std::min({Dip(t,1.6,0.9,0.55f), Dip(t,2.8,0.6,0.72f), Dip(t,6.9,1.6,0.45f),
            Dip(t,11.2,0.6,0.62f), Dip(t,12.1,0.8,0.48f), Dip(t,15.0,1.1,0.74f)});
    }
    if (id != FixtureId || !std::isfinite(seconds) || seconds < 0.0) return 1.0f;
    const double t = std::fmod(seconds, 31.0);
    return std::min({Dip(t,3.8,0.75,0.24f), Dip(t,11.1,0.95,0.36f),
        Dip(t,19.5,0.62,0.18f), Dip(t,27.0,1.1,0.30f)});
}
inline std::uint32_t Hash(std::string_view text) {
    std::uint32_t h=2166136261u; for (unsigned char c : text) { h ^= c; h *= 16777619u; } return h;
}
// V7.5: apagado progresivo de los racks en la secuencia final (1 = normal). Hilo de render.
inline std::array<float, RackCount>& Shutdown() { static std::array<float, RackCount> v = [] { std::array<float, RackCount> a{}; a.fill(1.0f); return a; }(); return v; }
inline void SetShutdown(const std::array<float, RackCount>& v) { for (int i = 0; i < RackCount; ++i) Shutdown()[static_cast<std::size_t>(i)] = std::clamp(std::isfinite(v[static_cast<std::size_t>(i)]) ? v[static_cast<std::size_t>(i)] : 1.0f, 0.0f, 1.0f); }
inline float ShutdownOf(std::string_view id) {
    for (int i = 0; i < RackCount; ++i) if (RackIds[static_cast<std::size_t>(i)] == id) return Shutdown()[static_cast<std::size_t>(i)];
    return 1.0f;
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
    const float shutdown = ShutdownOf(id);
    if (shutdown < 1.0f) for (float& level : out) level *= shutdown;
    return out;
}
inline float MaterialScale(std::string_view name, const LedLevels& levels) {
    if (name=="led_mint") return levels[0];
    if (name=="led_sky") return levels[1];
    if (name=="led_butter") return levels[2];
    return 1.0f;
}
} // namespace rendering::server_activity
