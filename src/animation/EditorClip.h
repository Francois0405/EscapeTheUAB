#pragma once
#include "src/animation/GlbAnimatedObjects.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace animation::editor {
constexpr int kFps = 30, kMaxFrame = 1800;
struct Key {
    int frame = 0;
    glm::vec3 position{0}, rotation{0}, scale{1};
};
struct Clip {
    int node = -1;
    std::vector<Key> keys;
};
inline Key FromPose(int frame, const glb::LocalTransform& p) {
    return {frame, p.position, glm::degrees(glm::eulerAngles(p.eulerRotation)), p.escala};
}
inline bool Build(const glb::GlbModel& model, const Clip& clip, glb::GlbAnimation& out) {
    if (clip.node < 0 || clip.node >= static_cast<int>(model.nodos.size()) ||
        clip.keys.size() < 2 || clip.keys.size() > 128 || clip.keys.front().frame != 0) return false;
    glb::GlbAnimation result;
    result.nombre = "Editor";
    result.canales.resize(3);
    result.canales[0].propiedad = glb::AnimatedProperty::Position;
    result.canales[1].propiedad = glb::AnimatedProperty::Rotation;
    result.canales[2].propiedad = glb::AnimatedProperty::Scale;
    for (auto& channel : result.canales) channel.nodeIndex = clip.node;
    int previous = -1;
    for (const auto& k : clip.keys) {
        if (k.frame <= previous || k.frame > kMaxFrame) return false;
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(k.position[i]) || !std::isfinite(k.rotation[i]) ||
                !std::isfinite(k.scale[i]) || std::abs(k.scale[i]) < 0.0001f) return false;
        previous = k.frame;
        const auto q = glm::quat(glm::radians(k.rotation));
        for (auto& channel : result.canales) channel.tiempos.push_back(k.frame / float(kFps));
        result.canales[0].valores.emplace_back(k.position, 0);
        result.canales[1].valores.emplace_back(q.x, q.y, q.z, q.w);
        result.canales[2].valores.emplace_back(k.scale, 0);
    }
    result.duracion = previous / float(kFps);
    out = std::move(result);
    return true;
}
inline std::string EncodeId(const std::string& value) {
    const char* hex = "0123456789abcdef";
    std::string result = "clip-";
    for (unsigned char c : value) { result += hex[c >> 4]; result += hex[c & 15]; }
    return result;
}
inline std::filesystem::path ClipPath(const std::filesystem::path& assets, const std::string& scene, const std::string& object) {
    return assets / "animations" / EncodeId(scene) / (EncodeId(object) + ".json");
}
inline bool Save(const std::filesystem::path& file, const glb::GlbModel& model, const Clip& clip) {
    glb::GlbAnimation validated;
    if (!Build(model, clip, validated)) return false;
    const auto vec = [](const glm::vec3& v) { return std::array<float, 3>{v.x, v.y, v.z}; };
    nlohmann::json j = {{"version", 1}, {"fps", kFps}, {"node", clip.node},
        {"node_name", model.nodos[clip.node].nombre}, {"keys", nlohmann::json::array()}};
    for (const auto& k : clip.keys)
        j["keys"].push_back({{"frame", k.frame}, {"position", vec(k.position)}, {"rotation", vec(k.rotation)}, {"scale", vec(k.scale)}});
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec) return false;
    std::ofstream out(file);
    out << j.dump(2) << '\n';
    out.close();
    return bool(out);
}
inline bool Load(const std::filesystem::path& file, const glb::GlbModel& model, Clip& clip) {
    try {
        std::ifstream in(file);
        if (!in) return false;
        const auto j = nlohmann::json::parse(in);
        if (j.at("version") != 1 || j.at("fps") != kFps) return false;
        Clip result;
        result.node = j.at("node").get<int>();
        if (result.node < 0 || result.node >= static_cast<int>(model.nodos.size()) ||
            j.at("node_name") != model.nodos[result.node].nombre) return false;
        const auto vec = [](const nlohmann::json& v) {
            const auto a = v.get<std::array<float, 3>>(); return glm::vec3(a[0], a[1], a[2]);
        };
        if (!j.at("keys").is_array() || j.at("keys").size() > 128) return false;
        for (const auto& k : j.at("keys"))
            result.keys.push_back({k.at("frame").get<int>(), vec(k.at("position")), vec(k.at("rotation")), vec(k.at("scale"))});
        glb::GlbAnimation validated;
        if (!Build(model, result, validated)) return false;
        clip = std::move(result);
        return true;
    } catch (const std::exception&) { return false; }
}
}
