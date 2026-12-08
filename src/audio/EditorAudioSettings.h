#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <nlohmann/json.hpp>

namespace audioeditor {
struct Settings {
    std::array<std::string, 3> footsteps{"paso_1.wav", "paso_2.wav", "paso_3.wav"};
    std::string wind = "sfx/wind.wav", doorOpen = "sfx/door_open.wav", doorClose = "sfx/door_close.wav";
    std::string music;
    float effects = 1.0f, ambience = 1.0f, musicGain = 0.35f;
};
inline bool SafeRelative(const std::string& value) {
    const std::filesystem::path p(value);
    if (p.empty() || p.is_absolute() || p.has_root_path()) return false;
    for (const auto& part : p) if (part == ".." || part == ".") return false;
    return value.find('\\') == std::string::npos;
}
inline bool Valid(const Settings& s) {
    const auto gain = [](float x) { return std::isfinite(x) && x >= 0.0f && x <= 1.0f; };
    return gain(s.effects) && gain(s.ambience) && gain(s.musicGain) &&
        std::all_of(s.footsteps.begin(), s.footsteps.end(), SafeRelative) &&
        SafeRelative(s.wind) && SafeRelative(s.doorOpen) && SafeRelative(s.doorClose) &&
        (s.music.empty() || SafeRelative(s.music));
}
inline Settings Load(const std::filesystem::path& root) {
    Settings s;
    try {
        std::ifstream in(root / "editor_mix.json");
        if (!in) return s;
        const auto j = nlohmann::json::parse(in);
        s.footsteps = j.value("footsteps", s.footsteps);
        s.wind = j.value("wind", s.wind); s.doorOpen = j.value("door_open", s.doorOpen);
        s.doorClose = j.value("door_close", s.doorClose); s.music = j.value("music", s.music);
        s.effects = j.value("effects", s.effects); s.ambience = j.value("ambience", s.ambience);
        s.musicGain = j.value("music_gain", s.musicGain);
    } catch (const std::exception&) { return Settings{}; }
    return Valid(s) ? s : Settings{};
}
inline bool Save(const std::filesystem::path& root, const Settings& s) {
    if (!Valid(s)) return false;
    const nlohmann::json j = {{"footsteps", s.footsteps}, {"wind", s.wind}, {"door_open", s.doorOpen},
        {"door_close", s.doorClose}, {"music", s.music}, {"effects", s.effects}, {"ambience", s.ambience}, {"music_gain", s.musicGain}};
    std::ofstream out(root / "editor_mix.json");
    out << j.dump(2) << '\n';
    out.close();
    return bool(out);
}
}
