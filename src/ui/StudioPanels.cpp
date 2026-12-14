#include "src/ui/StudioPanels.h"
#include "src/ui/RuntimeUi.h"
#include "src/audio/AudioManager.h"
#include "src/animation/EditorClip.h"
#include "ImSequencer.h"
#include "implot.h"
#include "imgui.h"
#include <cctype>
#include <filesystem>
#include <algorithm>
#include <utility>
#include <glm/gtc/type_ptr.hpp>

namespace runtimeui {
namespace {
namespace fs = std::filesystem;
namespace anim = animation::editor;
const fs::path kAssets = ENTORNVGI_SOURCE_ASSETS_DIR;
const fs::path kAudio = kAssets / "audio";
std::vector<std::string> catalog;
std::string selectedAudio, audioStatus;
std::vector<float> peaks;
float waveformSeconds = 0.0f;
audioeditor::Settings mix;
bool mixReady = false;
ImPlotContext* plotContext = nullptr;

void RefreshAudio() {
    catalog.clear();
    std::error_code ec;
    fs::recursive_directory_iterator it(kAudio, fs::directory_options::skip_permission_denied, ec), end;
    while (!ec && it != end) {
        if (it->is_regular_file(ec) && !it->is_symlink(ec)) {
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return std::tolower(ch); });
            if (ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac") {
                const auto rel = it->path().lexically_relative(kAudio).generic_string();
                if (audioeditor::SafeRelative(rel)) catalog.push_back(rel);
            }
        }
        it.increment(ec);
    }
    std::sort(catalog.begin(), catalog.end());
}
bool SoundCombo(const char* label, std::string& value, bool allowNone = false) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? "(Sin musica)" : value.c_str())) {
        if (allowNone && ImGui::Selectable("(Sin musica)", value.empty())) { value.clear(); changed = true; }
        for (const auto& file : catalog)
            if (ImGui::Selectable(file.c_str(), file == value)) { value = file; changed = true; }
        ImGui::EndCombo();
    }
    return changed;
}

struct Timeline : ImSequencer::SequenceInterface {
    const anim::Clip* clip = nullptr;
    int total = 90;
    int GetFrameMin() const override { return 0; }
    int GetFrameMax() const override { return total; }
    int GetItemCount() const override { return static_cast<int>(clip->keys.size()); }
    const char* GetItemLabel(int index) const override {
        static std::string label;
        label = "Clave " + std::to_string(clip->keys[index].frame);
        return label.c_str();
    }
    void Get(int index, int** start, int** end, int* type, unsigned int* color) override {
        // ImSequencer requires editable pointers; expose copies because this view uses scrub-only mode.
        begin = clip->keys[index].frame; finish = begin;
        if (start) *start = &begin;
        if (end) *end = &finish;
        if (type) *type = 0;
        if (color) *color = 0xffc69448;
    }
    int begin = 0, finish = 0;
};
struct Draft {
    std::string object, scene;
    anim::Clip clip;
    anim::Key value;
    int frame = 0, total = 90, first = 0, selected = -1;
    bool expanded = true, playing = false, preview = false;
    float cursor = 0;
    std::string status;
};
Draft draft;

void LoadDraft(const DebugPanelsContext& context, const glb::AnimatedObject& object, bool loadSaved) {
    draft = Draft{};
    draft.object = object.id;
    draft.scene = context.studioSceneName;
    if (!object.modelo || object.modelo->nodos.empty()) return;
    if (loadSaved && anim::Load(anim::ClipPath(kAssets, draft.scene, draft.object), *object.modelo, draft.clip)) {
        draft.total = std::max(90, draft.clip.keys.back().frame);
        draft.value = draft.clip.keys.front();
    } else {
        const auto* original = glb::ActiveAnimation(object);
        draft.clip.node = original && !original->canales.empty() ? original->canales.front().nodeIndex : 0;
        if (draft.clip.node < 0 || draft.clip.node >= static_cast<int>(object.modelo->nodos.size())) draft.clip.node = 0;
        draft.value = anim::FromPose(0, object.modelo->nodos[draft.clip.node].reposo);
        if (original) {
            auto pose = glb::CreateRestPose(*object.modelo);
            glb::ApplyAnimation(pose, *original, 0.0f);
            draft.value = anim::FromPose(0, pose.nodos[draft.clip.node]);
        }
        draft.clip.keys = {draft.value};
    }
}
void SampleDraft(const glb::GlbModel& model) {
    auto pose = glb::CreateRestPose(model);
    glb::GlbAnimation clip;
    if (anim::Build(model, draft.clip, clip))
        glb::ApplyAnimation(pose, clip, draft.frame / float(anim::kFps));
    else if (!draft.clip.keys.empty()) { draft.value = draft.clip.keys.front(); draft.value.frame = draft.frame; return; }
    draft.value = anim::FromPose(draft.frame, pose.nodos[draft.clip.node]);
}
}

void DrawAudioStudio(const DebugPanelsContext& context) {
    if (!mixReady) { mix = context.audio.editorSettings(); RefreshAudio(); mixReady = true; }
    ImGui::TextWrapped("AUDIO | Elige, escucha y asigna sonidos sin editar C++. Los cambios se guardan en assets/audio/editor_mix.json.");
    if (ImGui::Button("Actualizar biblioteca")) RefreshAudio();
    ImGui::SameLine(); ImGui::Text("%zu archivos", catalog.size());
    if (SoundCombo("Archivo", selectedAudio)) { peaks.clear(); waveformSeconds = 0; context.audio.stopSound("__editor_preview"); }
    if (!selectedAudio.empty()) {
        const auto path = (kAudio / selectedAudio).string();
        if (ImGui::Button("Escuchar")) {
            if (context.audio.loadSound("__editor_preview", path)) { context.audio.playSound("__editor_preview", 0.7f); audioStatus = "Vista previa"; }
            else audioStatus = "No se pudo abrir el archivo.";
        }
        ImGui::SameLine(); if (ImGui::Button("Detener")) context.audio.stopSound("__editor_preview");
        ImGui::SameLine(); if (ImGui::Button("Ver onda")) {
            audioStatus = AudioManager::readWaveform(path, peaks, waveformSeconds) ? "Onda cargada" : "No se pudo leer la onda.";
        }
        if (!peaks.empty() && waveformSeconds > 0) {
            if (!plotContext) plotContext = ImPlot::CreateContext();
            ImPlot::SetCurrentContext(plotContext);
            if (ImPlot::BeginPlot("##wave", ImVec2(-1, 150), ImPlotFlags_NoLegend)) {
                ImPlot::SetupAxes("Segundos", "Pico");
                ImPlot::SetupAxesLimits(0, waveformSeconds, -1.0, 1.0, ImGuiCond_Always);
                ImPlot::PlotShaded("Onda", peaks.data(), static_cast<int>(peaks.size()), 0.0, waveformSeconds / float(peaks.size()));
                ImPlot::PlotLine("Pico", peaks.data(), static_cast<int>(peaks.size()), waveformSeconds / float(peaks.size()));
                ImPlot::EndPlot();
            }
        }
    }
    ImGui::BeginDisabled(!context.studioCanEdit());
    ImGui::SeparatorText("Mezclador");
    bool changed = ImGui::SliderFloat("Efectos", &mix.effects, 0, 1, "%.2f");
    changed |= ImGui::SliderFloat("Ambiente", &mix.ambience, 0, 1, "%.2f");
    changed |= ImGui::SliderFloat("Musica", &mix.musicGain, 0, 1, "%.2f");
    if (changed) context.audio.setMix(mix.effects, mix.ambience, mix.musicGain);
    ImGui::SeparatorText("Asignar a eventos del juego");
    SoundCombo("Musica inicial (una vez)", mix.musicStart, true);
    SoundCombo("Musica de bucle", mix.musicMiddle, true);
    SoundCombo("Musica final (resultado)", mix.musicEnd, true);
    SoundCombo("Recoger frasco quimico", mix.chemicalBottlePickup, true);
    SoundCombo("Recoger Glassware", mix.glasswarePickup, true);
    SoundCombo("Viento (loop)", mix.wind);
    SoundCombo("Abrir puerta", mix.doorOpen);
    SoundCombo("Cerrar puerta", mix.doorClose);
    for (int i = 0; i < 3; ++i) SoundCombo(("Paso " + std::to_string(i + 1)).c_str(), mix.footsteps[i]);
    if (ImGui::Button("Aplicar y guardar")) {
        bool valid = audioeditor::Valid(mix);
        auto files = std::vector<std::string>{mix.wind, mix.doorOpen, mix.doorClose};
        files.insert(files.end(), mix.footsteps.begin(), mix.footsteps.end());
        mix.music = mix.musicMiddle;
        for (const auto& track : {mix.musicStart, mix.musicMiddle, mix.musicEnd,
            mix.chemicalBottlePickup, mix.glasswarePickup})
            if (!track.empty()) files.push_back(track);
        for (const auto& file : files) {
            std::error_code ec;
            if (!fs::is_regular_file(kAudio / file, ec)) { valid = false; break; }
        }
        if (!valid) audioStatus = "Falta un archivo. Actualiza la biblioteca y revisa las asignaciones.";
        else if (!context.audio.configureAudio(kAudio.string(), mix)) audioStatus = "Error al cargar audio; revisa las asignaciones.";
        else if (!audioeditor::Save(kAudio, mix)) audioStatus = "Audio aplicado, pero no se pudo guardar.";
        else audioStatus = "Guardado. Los sonidos ya estan activos.";
    }
    ImGui::EndDisabled();
    ImGui::SameLine(); if (ImGui::Button("Recargar ajustes")) {
        mix = audioeditor::Load(kAudio);
        context.audio.setMix(mix.effects, mix.ambience, mix.musicGain);
        audioStatus = "Configuracion recargada. Pulsa Aplicar y guardar para aplicar archivos.";
    }
    ImGui::TextWrapped("%s", audioStatus.c_str());
    ImGui::TextDisabled("Para importar: copia WAV/OGG/MP3/FLAC a assets/audio y actualiza la biblioteca.");
}

void DrawAnimationStudio(const DebugPanelsContext& context) {
    ImGui::TextWrapped("ANIMACIONES | Crea una animacion de un nodo GLB a 30 FPS. Guarda para utilizarla con E en el juego. F6 activa EDIT.");
    if (!context.studioCanEdit() || !context.studioEditorActive()) {
        ImGui::TextDisabled("Solo disponible en EDIT, sin multijugador ni VR.");
        return;
    }
    if (draft.scene != context.studioSceneName) draft = Draft{};
    auto* object = glb::FindAnimatedObject(context.animatedObjects, draft.object);
    if (ImGui::BeginCombo("Objeto GLB", object ? object->id.c_str() : "Selecciona un objeto")) {
        for (auto& obj : context.animatedObjects.objetos) {
            if (obj.modelo && ImGui::Selectable(obj.id.c_str(), &obj == object)) { LoadDraft(context, obj, true); object = &obj; }
        }
        ImGui::EndCombo();
    }
    if (!object || !object->modelo || object->modelo->nodos.empty()) return;
    const auto& model = *object->modelo;
    if (draft.clip.node < 0 || draft.clip.node >= static_cast<int>(model.nodos.size())) LoadDraft(context, *object, true);
    if (ImGui::BeginCombo("Nodo", model.nodos[draft.clip.node].nombre.c_str())) {
        for (int i = 0; i < static_cast<int>(model.nodos.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(model.nodos[i].nombre.empty() ? "(Sin nombre)" : model.nodos[i].nombre.c_str(), i == draft.clip.node)) {
                draft.clip.node = i; draft.frame = 0; draft.value = anim::FromPose(0, model.nodos[i].reposo);
                draft.clip.keys = {draft.value}; draft.playing = false; draft.preview = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Frame 0 = cerrado; ultimo frame = abierto. Una pista por instancia.");
    if (ImGui::Button("Nueva / pose original")) LoadDraft(context, *object, false);
    ImGui::SameLine(); if (ImGui::Button("Cargar guardada")) LoadDraft(context, *object, true);
    if (object->animationIndex >= 0 && object->animationIndex < static_cast<int>(model.animaciones.size())) {
        if (ImGui::Button("Importar inicio y final del GLB")) {
            const auto& original = model.animaciones[object->animationIndex];
            auto pose = glb::CreateRestPose(model);
            glb::ApplyAnimation(pose, original, 0.0f);
            const auto first = anim::FromPose(0, pose.nodos[draft.clip.node]);
            glb::RestoreRestPose(model, pose);
            glb::ApplyAnimation(pose, original, original.duracion);
            const int end = std::clamp(static_cast<int>(original.duracion * anim::kFps + 0.5f), 1, anim::kMaxFrame);
            draft.clip.keys = {first, anim::FromPose(end, pose.nodos[draft.clip.node])};
            draft.total = std::max(90, end);
            draft.frame = 0; draft.value = first; draft.preview = true; draft.playing = false;
        }
    }
    ImGui::Checkbox("Previsualizar en escena", &draft.preview);
    ImGui::SameLine();
    if (ImGui::Button(draft.playing ? "Pausa" : "Reproducir")) {
        draft.playing = !draft.playing; draft.preview = true;
        draft.cursor = draft.frame >= draft.clip.keys.back().frame ? 0.0f : float(draft.frame);
    }
    if (draft.playing) {
        draft.cursor += context.frameDeltaSeconds * anim::kFps;
        if (draft.cursor >= draft.clip.keys.back().frame) { draft.cursor = float(draft.clip.keys.back().frame); draft.playing = false; }
        draft.frame = static_cast<int>(draft.cursor); SampleDraft(model);
    }
    const int minimum = std::max(30, draft.clip.keys.back().frame);
    if (ImGui::SliderInt("Longitud de timeline", &draft.total, minimum, anim::kMaxFrame)) draft.frame = std::min(draft.frame, draft.total);
    int previous = draft.frame;
    ImGui::SliderInt("Fotograma", &draft.frame, 0, draft.total);
    Timeline timeline; timeline.clip = &draft.clip; timeline.total = draft.total;
    ImGui::BeginChild("##timeline", ImVec2(0, std::min(220.0f, 72.0f + 20.0f * timeline.GetItemCount())), true);
    const bool picked = ImSequencer::Sequencer(&timeline, &draft.frame, &draft.expanded, &draft.selected, &draft.first, ImSequencer::SEQUENCER_CHANGE_FRAME);
    ImGui::EndChild();
    if (picked && draft.selected >= 0 && draft.selected < static_cast<int>(draft.clip.keys.size()))
        draft.frame = draft.clip.keys[draft.selected].frame;
    draft.frame = std::clamp(draft.frame, 0, draft.total);
    if (draft.frame != previous) { draft.playing = false; SampleDraft(model); }
    ImGui::Text("Tiempo: %.2f s  |  %zu claves", draft.frame / float(anim::kFps), draft.clip.keys.size());
    bool edit = ImGui::DragFloat3("Posicion local", glm::value_ptr(draft.value.position), 0.01f);
    edit |= ImGui::DragFloat3("Rotacion (grados)", glm::value_ptr(draft.value.rotation), 1.0f);
    edit |= ImGui::DragFloat3("Escala", glm::value_ptr(draft.value.scale), 0.01f);
    if (edit) { draft.preview = true; draft.playing = false; }
    if (ImGui::Button("Crear / actualizar clave")) {
        draft.value.frame = draft.frame;
        auto& keys = draft.clip.keys;
        const auto it = std::lower_bound(keys.begin(), keys.end(), draft.frame, [](const anim::Key& k, int f) { return k.frame < f; });
        if (it != keys.end() && it->frame == draft.frame) *it = draft.value;
        else if (keys.size() < 128) keys.insert(it, draft.value);
        else draft.status = "Maximo 128 claves.";
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(draft.frame == 0);
    if (ImGui::Button("Borrar clave")) {
        std::erase_if(draft.clip.keys, [](const anim::Key& k) { return k.frame == draft.frame; });
        draft.selected = -1; SampleDraft(model);
    }
    ImGui::EndDisabled();
    glb::GlbAnimation clip;
    const bool valid = anim::Build(model, draft.clip, clip);
    ImGui::BeginDisabled(!valid);
    if (ImGui::Button("Guardar y activar en juego")) {
        const auto file = anim::ClipPath(kAssets, draft.scene, draft.object);
        if (anim::Save(file, model, draft.clip)) {
            glb::SetEditorAnimation(*object, clip);
            draft.status = "Guardada y activa. Sal de EDIT (F6) para probar la tecla E.";
            draft.preview = false; draft.playing = false;
        } else draft.status = "No se pudo guardar la animacion.";
    }
    ImGui::EndDisabled();
    if (!valid) ImGui::TextDisabled("Necesitas una clave en 0 y otra posterior, con valores validos.");
    if (ImGui::Button("Restaurar animacion del GLB")) {
        const auto path = anim::ClipPath(kAssets, draft.scene, draft.object);
        std::error_code ec;
        fs::create_directories(path.parent_path(), ec);
        std::ofstream out(path);
        out << "{\"version\":1,\"disabled\":true}\n";
        out.close();
        if (ec || !out) draft.status = "No se pudo quitar el clip.";
        else { glb::SetEditorAnimation(*object, std::nullopt); LoadDraft(context, *object, false); draft.status = "Animacion original restaurada."; }
    }
    ImGui::TextWrapped("%s", draft.status.c_str());
    bool finitePreview = true;
    for (int axis = 0; axis < 3; ++axis)
        finitePreview &= std::isfinite(draft.value.position[axis]) && std::isfinite(draft.value.rotation[axis]) &&
            std::isfinite(draft.value.scale[axis]) && std::abs(draft.value.scale[axis]) >= 0.0001f;
    if (draft.preview && finitePreview) {
        glb::RestoreRestPose(model, object->pose);
        if (valid) glb::ApplyAnimation(object->pose, clip, draft.frame / float(anim::kFps));
        auto& p = object->pose.nodos[draft.clip.node];
        p.position = draft.value.position; p.eulerRotation = glm::quat(glm::radians(draft.value.rotation)); p.escala = draft.value.scale;
        object->editorPreview = true;
    }
}

void DrawDeveloperStudio(const DebugPanelsContext& context) {
    static bool enabled = false;
    static std::string status;
    ImGui::TextWrapped("DEVELOPER | Atajos para probar el recorrido. Solo partida local, compilacion Debug, despues de recoger el movil.");
    if (!context.studioCanSkip()) enabled = false;
    ImGui::BeginDisabled(!context.studioCanSkip());
    ImGui::Checkbox("Activar modo developer (sesion)", &enabled);
    ImGui::BeginDisabled(!enabled);
    if (ImGui::Button("Puzle 1: resolver y revelar llave"))
        status = context.studioSolvePuzzle(false) ? "Puzle 1 resuelto. Recoge la llave con E." : "Puzle 1 no disponible o no se pudo resolver.";
    if (ImGui::Button("Puzle 1: resolver y recoger llave"))
        status = context.studioSolvePuzzle(true) ? "Puzle 1 completado; llave recogida." : "Puzle 1 no disponible o no se pudo resolver.";
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    ImGui::BeginDisabled();
    ImGui::Button("Puzle 2: completar");
    ImGui::EndDisabled();
    ImGui::TextDisabled("Pendiente: todavia no existe una rutina de resolucion del segundo puzle.");
    ImGui::TextWrapped("%s", status.c_str());
    ImGui::Spacing();
    ImGui::SeparatorText("Pantallas de resultado");
    if (context.canPreviewResult && context.previewResult) {
        ImGui::BeginDisabled(!context.canPreviewResult());
        if (ImGui::Button("Probar victoria")) context.previewResult(true);
        ImGui::SameLine();
        if (ImGui::Button("Probar derrota")) context.previewResult(false);
        ImGui::EndDisabled();
        ImGui::TextWrapped("Simulacion de la interfaz, no equivale a escapar de la UAB.");
    }
}
void ShutdownStudio() {
    if (plotContext) { ImPlot::DestroyContext(plotContext); plotContext = nullptr; }
}
}
