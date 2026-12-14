#include "src/animation/EditorClip.h"
#include "src/audio/EditorAudioSettings.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <chrono>
#include <iostream>

int main() {
    namespace ed = animation::editor;
    namespace fs = std::filesystem;
    const auto temp = fs::temp_directory_path() / ("escape-studio-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(temp);
    glb::GlbModel model;
    model.nodos.resize(2); model.nodos[1].nombre = "Door";
    model.animaciones.push_back({"Original", 2.0f, {}});
    ed::Clip clip;
    clip.node = 1;
    clip.keys = {{0, {0,0,0}, {0,0,0}, {1,1,1}}, {30, {2,0,0}, {0,90,0}, {1,1,1}}};
    glb::GlbAnimation animation;
    assert(ed::Build(model, clip, animation) && animation.duracion == 1.0f);
    const auto file = ed::ClipPath(temp, "scene", "door");
    assert(ed::Save(file, model, clip));
    ed::Clip loaded;
    assert(ed::Load(file, model, loaded) && ed::Build(model, loaded, animation));
    glb::AnimatedScene scene;
    scene.objetos.resize(2);
    for (auto& obj : scene.objetos) {
        obj.modelo = &model; obj.pose = glb::CreateRestPose(model);
        obj.reproductor.duracion = 2.0f;
    }
    auto& object = scene.objetos[0];
    glb::SetEditorAnimation(object, animation);
    glb::ToggleDoor(object);
    glb::UpdateAnimatedObjects(scene, 0.5f);
    assert(std::abs(object.pose.nodos[1].position.x - 1.0f) < 0.001f);
    assert(scene.objetos[1].pose.nodos[1].position.x == 0.0f && model.animaciones[0].nombre == "Original");
    glb::UpdateAnimatedObjects(scene, 0.5f);
    assert(object.estado == glb::DoorState::Open);
    glb::ToggleDoor(object); glb::UpdateAnimatedObjects(scene, 1.0f);
    assert(object.estado == glb::DoorState::Closed);
    glb::SetEditorAnimation(object, std::nullopt);
    assert(glb::ActiveAnimation(object)->nombre == "Original");
    loaded.keys[1].frame = 0;
    assert(!ed::Build(model, loaded, animation));
    audioeditor::Settings mix;
    mix.musicStart = "music/start.ogg";
    mix.musicMiddle = "music/middle.ogg";
    mix.musicEnd = "music/end.ogg";
    mix.chemicalBottlePickup = "chemical/bottle.ogg";
    mix.glasswarePickup = "chemical/glassware.ogg";
    mix.effects = 0.5f;
    assert(audioeditor::Save(temp, mix));
    auto reloaded = audioeditor::Load(temp);
    assert(reloaded.musicStart == mix.musicStart && reloaded.musicMiddle == mix.musicMiddle &&
        reloaded.musicEnd == mix.musicEnd && reloaded.music == mix.musicMiddle &&
        reloaded.chemicalBottlePickup == mix.chemicalBottlePickup &&
        reloaded.glasswarePickup == mix.glasswarePickup &&
        reloaded.effects == mix.effects);
    audioeditor::Settings legacyMix;
    legacyMix.music = "music/legacy.ogg";
    assert(audioeditor::Save(temp, legacyMix));
    const auto legacyReloaded = audioeditor::Load(temp);
    assert(legacyReloaded.music == legacyMix.music && legacyReloaded.musicMiddle == legacyMix.music);
    mix.musicEnd = "../outside.ogg";
    assert(!audioeditor::Save(temp, mix));
    fs::remove_all(temp);
    std::cout << "StudioTests: PASS (keyframes, serialization, per-instance playback, mixer settings)\n";
}
