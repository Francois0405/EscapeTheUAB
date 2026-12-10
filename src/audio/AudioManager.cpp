#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis_compat.h>
#undef STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_INCLUDE_STB_VORBIS_H
#define MINIAUDIO_IMPLEMENTATION
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include "miniaudio.h"

#include "src/audio/AudioManager.h"
#include <iostream>
#include <filesystem>
#ifdef __ANDROID__
#include <android/log.h>
#endif

AudioManager::AudioManager() {}

AudioManager::~AudioManager() {
    shutdown();
}

bool AudioManager::init(bool noDevice, const std::string& audioRoot) {
    if (m_initialized) return true;
    m_engine = new ma_engine();
    ma_engine_config config = ma_engine_config_init();
    if (noDevice) {
        config.noDevice = MA_TRUE;
        config.channels = 2;
        config.sampleRate = 48000;
    }
    ma_result result = ma_engine_init(&config, m_engine);
    
    if (result != MA_SUCCESS) {
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_ERROR, "EntornVGI_quest", "Quest audio engine init failed: %d", static_cast<int>(result));
#endif
        std::cerr << "[AudioManager] Error al iniciar motor de audio. El juego continuara sin sonido.\n";
        delete m_engine;
        m_engine = nullptr;
        return false; // No cerramos el juego si no hay tarjeta de sonido
    }

#ifdef __ANDROID__
    if (!noDevice) {
        const ma_device* device = ma_engine_get_device(m_engine);
        if (!device || !device->pContext || device->pContext->backend == ma_backend_null) {
            __android_log_print(ANDROID_LOG_ERROR, "EntornVGI_quest", "Quest audio has no physical output backend");
            ma_engine_uninit(m_engine);
            delete m_engine;
            m_engine = nullptr;
            return false;
        }
        __android_log_print(ANDROID_LOG_INFO, "EntornVGI_quest", "Quest audio backend=%s",
            ma_get_backend_name(device->pContext->backend));
    }
#endif
    m_initialized = true;
    ma_engine_set_volume(m_engine, m_masterVolume);

    ma_engine_listener_set_world_up(m_engine, 0, 0.0f, 0.0f, 1.0f);
    const bool mixReady = configureAudio(audioRoot, audioeditor::Load(audioRoot), true);
    const auto humPath = (std::filesystem::path(audioRoot) / "sfx/ceiling_lamp_hum.wav").string();
    // Optional asset: the game must still start if an old package lacks it.
    if (std::filesystem::exists(humPath)) {
        for (int i = 0; i < kLampVoices; ++i) {
            const std::string id = "ceiling_lamp_hum_" + std::to_string(i);
            if (loadSound(id, humPath, true, true)) {
                auto* sound = m_sounds.at(id);
                ma_sound_set_attenuation_model(sound, ma_attenuation_model_none);
                ma_sound_set_pitch(sound, 1.0f); // no beating between detuned lamps
                ma_sound_set_volume(sound, 0.0f);
            }
        }
    }
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "EntornVGI_quest",
        "Quest audio mix: %zu sounds, footsteps=%d wind=%d doors=%d/%d music=%d, effects=%.2f ambience=%.2f musicGain=%.2f (%s)",
        m_sounds.size(), static_cast<int>(m_sounds.contains("paso_0")) + static_cast<int>(m_sounds.contains("paso_1")) + static_cast<int>(m_sounds.contains("paso_2")),
        static_cast<int>(m_sounds.contains("wind")), static_cast<int>(m_sounds.contains("door_open_0")),
        static_cast<int>(m_sounds.contains("door_close_0")), static_cast<int>(m_sounds.contains("editor_music")),
        m_editorSettings.effects, m_editorSettings.ambience, m_editorSettings.musicGain,
        mixReady ? "ready" : "some assets missing");
#else
    (void)mixReady;
#endif
    return true;
}

bool AudioManager::configureAudio(const std::string& root, const audioeditor::Settings& settings, bool allowMissing) {
    if (!m_initialized || !audioeditor::Valid(settings)) return false;
    std::unordered_map<std::string, ma_sound*> staged;
    bool ok = true;
    const auto load = [&](const std::string& id, const std::string& file, bool loop, bool spatial) {
        const auto path = (std::filesystem::path(root) / file).string();
        auto* sound = new ma_sound();
        const ma_uint32 flags = spatial ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION;
        const ma_result loaded = ma_sound_init_from_file(m_engine, path.c_str(), flags, nullptr, nullptr, sound);
        if (loaded != MA_SUCCESS) {
#ifdef __ANDROID__
            __android_log_print(ANDROID_LOG_WARN, "EntornVGI_quest", "Quest audio unable to load %s (%d)", path.c_str(), static_cast<int>(loaded));
#endif
            delete sound; ok = false;
            std::cerr << "[AudioManager] No se pudo cargar " << path << '\n';
            return false;
        }
        ma_sound_set_looping(sound, loop ? MA_TRUE : MA_FALSE);
        staged.emplace(id, sound);
        return true;
    };
    for (int i = 0; i < 3; ++i) load("paso_" + std::to_string(i), settings.footsteps[i], false, false);
    load("wind", settings.wind, true, false);
    for (const char* action : {"door_open", "door_close"}) {
        const auto& file = std::string(action) == "door_open" ? settings.doorOpen : settings.doorClose;
        for (int voice = 0; voice < kDoorVoices; ++voice) {
            const std::string id = std::string(action) + "_" + std::to_string(voice);
            // A stale local editor mix must not silently remove door Foley.
            const std::string fallback = std::string("sfx/") + action + ".wav";
            const bool ready = load(id, file, false, true) ||
                (allowMissing && file != fallback && load(id, fallback, false, true));
            if (ready) {
                ma_sound_set_min_distance(staged.at(id), 2.5f);
                ma_sound_set_max_distance(staged.at(id), 8.0f);
                ma_sound_set_rolloff(staged.at(id), 0.9f);
            }
        }
    }
    if (!settings.music.empty()) load("editor_music", settings.music, true, false);
    if (!ok && !allowMissing) {
        for (auto& [id, sound] : staged) { ma_sound_uninit(sound); delete sound; }
        return false;
    }
    const bool active = m_environmentActive;
    setEnvironmentActive(false);
    for (auto& [id, sound] : staged) {
        const auto it = m_sounds.find(id);
        if (it != m_sounds.end()) { ma_sound_uninit(it->second); delete it->second; it->second = sound; }
        else m_sounds.emplace(id, sound);
    }
    m_editorSettings = settings;
    setMix(settings.effects, settings.ambience, settings.musicGain);
    setEnvironmentActive(active);
    return ok;
}

void AudioManager::setMix(float effects, float ambience, float music) {
    m_sfxVolume = m_editorSettings.effects = std::clamp(effects, 0.0f, 1.0f);
    m_ambientVolume = m_editorSettings.ambience = std::clamp(ambience, 0.0f, 1.0f);
    m_editorSettings.musicGain = std::clamp(music, 0.0f, 1.0f);
    if (const auto it = m_sounds.find("wind"); it != m_sounds.end())
        ma_sound_set_volume(it->second, 0.14f * m_ambientVolume);
    if (const auto it = m_sounds.find("editor_music"); it != m_sounds.end())
        ma_sound_set_volume(it->second, m_editorSettings.musicGain);
}

bool AudioManager::readWaveform(const std::string& path, std::vector<float>& peaks, float& seconds) {
    peaks.clear(); seconds = 0.0f;
    ma_decoder decoder{};
    const auto cfg = ma_decoder_config_init(ma_format_f32, 1, 8000);
    if (ma_decoder_init_file(path.c_str(), &cfg, &decoder) != MA_SUCCESS) return false;
    ma_uint64 total = 0;
    const bool known = ma_decoder_get_length_in_pcm_frames(&decoder, &total) == MA_SUCCESS;
    if (!known || total == 0) { ma_decoder_uninit(&decoder); return false; }
    // Bound the preview to 30 minutes at 8 kHz.
    total = std::min<ma_uint64>(total, 30ull * 60 * 8000);
    constexpr size_t bins = 512;
    peaks.assign(bins, 0.0f);
    float samples[4096];
    ma_uint64 done = 0;
    while (done < total) {
        ma_uint64 read = 0;
        ma_decoder_read_pcm_frames(&decoder, samples, std::min<ma_uint64>(4096, total - done), &read);
        if (!read) break;
        for (ma_uint64 i = 0; i < read; ++i) {
            const auto idx = static_cast<size_t>((done + i) * bins / total);
            peaks[idx] = std::max(peaks[idx], std::abs(samples[i]));
        }
        done += read;
    }
    ma_decoder_uninit(&decoder);
    seconds = static_cast<float>(total) / 8000.0f;
    return done > 0;
}

void AudioManager::shutdown() {
    if (!m_initialized) return;

    for (const OneShot& oneShot : m_oneShotSounds) {
        ma_sound_uninit(oneShot.sound);
        delete oneShot.sound;
    }
    m_oneShotSounds.clear();

    // Limpiar todos los sonidos cargados
    for (auto& pair : m_sounds) {
        ma_sound_uninit(pair.second);
        delete pair.second;
    }
    m_sounds.clear();
    m_lampVoices = {};

    ma_engine_uninit(m_engine);
    delete m_engine;
    m_engine = nullptr;
    m_initialized = false;
    m_environmentActive = false;
    m_lastFootstep = -1;
}

unsigned int AudioManager::playOneShot(const std::string& filepath, float volume) {
    if (!m_initialized) {
        std::cerr << "[AudioManager] No se puede reproducir sin inicializar el motor: " << filepath << "\n";
        return 0;
    }
    if (!std::isfinite(volume) || volume < 0.0f) {
        std::cerr << "[AudioManager] Volumen no valido para " << filepath << ".\n";
        return 0;
    }
    if (!std::filesystem::exists(filepath)) {
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_WARN, "EntornVGI_quest", "Quest audio missing voice/effect: %s", filepath.c_str());
#endif
        std::cerr << "[AudioManager] Archivo no encontrado: " << filepath << "\n";
        return 0;
    }

    for (auto sound = m_oneShotSounds.begin(); sound != m_oneShotSounds.end();) {
        // Terminadas o detenidas: ambas se liberan.
        if (ma_sound_at_end(sound->sound) || !ma_sound_is_playing(sound->sound)) {
            ma_sound_uninit(sound->sound);
            delete sound->sound;
            sound = m_oneShotSounds.erase(sound);
        } else {
            ++sound;
        }
    }

    ma_sound* sound = new ma_sound();
    const ma_result initResult = ma_sound_init_from_file(m_engine, filepath.c_str(),
        MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, NULL, sound);
    if (initResult != MA_SUCCESS) {
        delete sound;
        std::cerr << "[AudioManager] Error al cargar " << filepath << " (codigo " << initResult << ").\n";
        return 0;
    }

    ma_sound_set_volume(sound, volume * m_oneShotVolume);
    const ma_result startResult = ma_sound_start(sound);
    if (startResult != MA_SUCCESS) {
        ma_sound_uninit(sound);
        delete sound;
        std::cerr << "[AudioManager] Error al reproducir " << filepath << " (codigo " << startResult << ").\n";
        return 0;
    }
    const unsigned int id = ++m_lastPlayback;
    m_oneShotSounds.push_back({ sound, id });
    if (m_playbackListener) m_playbackListener(filepath, id, volume);
    return id;
}

bool AudioManager::isPlaying(unsigned int playback) const {
    for (const OneShot& oneShot : m_oneShotSounds)
        if (oneShot.id == playback)
            return ma_sound_is_playing(oneShot.sound) && !ma_sound_at_end(oneShot.sound);
    return false;
}

float AudioManager::playbackCursorSeconds(unsigned int playback) const {
    for (const OneShot& oneShot : m_oneShotSounds)
        if (oneShot.id == playback) {
            float seconds = 0.0f;
            return ma_sound_get_cursor_in_seconds(oneShot.sound, &seconds) == MA_SUCCESS ? seconds : 0.0f;
        }
    return 0.0f;
}

void AudioManager::stopOneShot(unsigned int playback) {
    for (const OneShot& oneShot : m_oneShotSounds)
        if (oneShot.id == playback) ma_sound_stop(oneShot.sound);
}

void AudioManager::stopAllOneShots() {
    for (const OneShot& oneShot : m_oneShotSounds) {
        ma_sound_uninit(oneShot.sound);
        delete oneShot.sound;
    }
    m_oneShotSounds.clear();
}

void AudioManager::advanceWithoutDevice(unsigned int frames) {
    if (!m_initialized) return;
    std::vector<float> descartado(1024 * 2);
    while (frames > 0) {
        const unsigned int bloque = frames < 1024u ? frames : 1024u;
        ma_engine_read_pcm_frames(m_engine, descartado.data(), bloque, NULL);
        frames -= bloque;
    }
}

void AudioManager::setPlaybackListener(std::function<void(const std::string&, unsigned int, float)> listener) {
    m_playbackListener = std::move(listener);
}

bool AudioManager::loadSound(const std::string& id, const std::string& filepath, bool loop, bool spatial) {
    if (!m_initialized) return false;

    // Criterio de aceptacion: compila y corre sin archivos de audio; fallos no cierran el juego
    if (!std::filesystem::exists(filepath)) {
        std::cerr << "[AudioManager] Archivo no encontrado: " << filepath << "\n";
        return false;
    }

    ma_sound* sound = new ma_sound();
    ma_uint32 flags = spatial ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION;

    ma_result result = ma_sound_init_from_file(m_engine, filepath.c_str(), flags, NULL, NULL, sound);
    if (result != MA_SUCCESS) {
        delete sound;
        return false;
    }

    ma_sound_set_looping(sound, loop ? MA_TRUE : MA_FALSE);
    const auto existing = m_sounds.find(id);
    if (existing != m_sounds.end()) {
        ma_sound_uninit(existing->second);
        delete existing->second;
        existing->second = sound;
    } else m_sounds.emplace(id, sound);
    return true;
}

void AudioManager::playSound(const std::string& id, float volume) {
    if (!m_initialized || m_sounds.find(id) == m_sounds.end()) return;
    
    // Reinicia el sonido al principio para evitar que se corte o no suene si ya se reprodujo antes
    ma_sound_set_volume(m_sounds[id], std::isfinite(volume) ? std::clamp(volume, 0.0f, 1.0f) : 0.0f);
    ma_sound_seek_to_pcm_frame(m_sounds[id], 0);
    ma_sound_start(m_sounds[id]);
}

void AudioManager::stopSound(const std::string& id) {
    if (!m_initialized || m_sounds.find(id) == m_sounds.end()) return;
    ma_sound_stop(m_sounds[id]);
}

void AudioManager::updateListener(float posX, float posY, float posZ, float dirX, float dirY, float dirZ) {
    if (!m_initialized) return;
    ma_engine_listener_set_position(m_engine, 0, posX, posY, posZ);
    ma_engine_listener_set_direction(m_engine, 0, dirX, dirY, dirZ);
}

void AudioManager::setMasterVolume(float volume) {
    m_masterVolume = std::clamp(volume, 0.0f, 1.0f);
    if (m_initialized) ma_engine_set_volume(m_engine, m_masterVolume);
}

void AudioManager::setOneShotVolume(float volume) {
    m_oneShotVolume = std::clamp(volume, 0.0f, 1.0f);
}

void AudioManager::playFootstep(fps::StepState estado) {
    if (!m_initialized || estado == fps::StepState::Idle) return;

    std::vector<std::string> disponibles;
    for (const auto& id : {"paso_0", "paso_1", "paso_2"}) {
        if (m_sounds.find(id) != m_sounds.end()) {
            disponibles.push_back(id);
        }
    }
    
    if (disponibles.empty()) return;

    // Elegir uno distinto al del paso anterior
    int indice = std::uniform_int_distribution<int>(0, static_cast<int>(disponibles.size()) - 1)(m_footstepRng);
    if (disponibles.size() > 1 && indice == m_lastFootstep) {
        indice = (indice + 1) % static_cast<int>(disponibles.size());
    }
    m_lastFootstep = indice;

    // Ajustar volumen y pitch según si camina, corre o va agachado
    float volumen = 0.61f;
    float pitch   = 0.98f;

    switch (estado) {
        case fps::StepState::Sprint:
            volumen = 0.82f;
            pitch   = 1.04f;
            break;
        case fps::StepState::Crouched:
            volumen = 0.31f;
            pitch   = 0.94f;
            break;
        case fps::StepState::Walking:
        default:
            volumen = 0.61f;
            pitch   = 0.98f;
            break;
    }

    // Variación orgánica sutil (+/- 4% en pitch; sin exagerar el cambio de tono)
    const float variacion = std::uniform_real_distribution<float>(0.96f, 1.04f)(m_footstepRng);
    pitch *= variacion;

    ma_sound* snd = m_sounds[disponibles[indice]];
    ma_sound_set_volume(snd, volumen * m_sfxVolume * 0.78f);
    ma_sound_set_pitch(snd, pitch);
    ma_sound_seek_to_pcm_frame(snd, 0);
    ma_sound_start(snd);
}
bool AudioManager::isSoundPlaying(const std::string& id) const {
    const auto it = m_sounds.find(id);
    return m_initialized && it != m_sounds.end() &&
        ma_sound_is_playing(it->second) && !ma_sound_at_end(it->second);
}

void AudioManager::playDoorSound(bool opening, float x, float y, float z) {
    if (!m_initialized || !m_environmentActive || !std::isfinite(x) ||
        !std::isfinite(y) || !std::isfinite(z)) return;
    const std::string prefix = opening ? "door_open_" : "door_close_";
    std::string selected;
    for (int i = 0; i < kDoorVoices; ++i) {
        const std::string id = prefix + std::to_string(i);
        if (!m_sounds.contains(id)) continue;
        if (selected.empty()) selected = id;
        if (!isSoundPlaying(id)) { selected = id; break; }
    }
    if (selected.empty()) return;
    ma_sound_set_position(m_sounds.at(selected), x, y, z);
    playSound(selected, 0.88f * m_sfxVolume);
}

// EscapeUAB ceiling lamp hum v1. Independent of renderer light slots and shadows.
void AudioManager::stopLampHum() {
    for (int i = 0; i < kLampVoices; ++i) {
        const std::string id = "ceiling_lamp_hum_" + std::to_string(i);
        stopSound(id);
        m_lampVoices[i] = {};
    }
}

void AudioManager::updateLampHum(const std::vector<CeilingLampSource>& sources,
    const glm::vec3& listener, float delta, bool active) {
    if (!m_initialized) return;
    if (!active || !m_environmentActive || !std::isfinite(listener.x) ||
        !std::isfinite(listener.y) || !std::isfinite(listener.z)) { stopLampHum(); return; }
    struct Candidate { const CeilingLampSource* lamp; float distance; };
    std::vector<Candidate> nearbyCandidates;
    nearbyCandidates.reserve(sources.size());
    // EscapeUAB lamp proximity v2: narrow horizontal pool below each fixture.
    constexpr float range = 1.650f;
    constexpr float maxHeight = 3.2f;
    for (const auto& source : sources) {
        const glm::vec3 offset = source.position - listener;
        const float distance = glm::length(glm::vec2(offset.x, offset.y));
        if (std::isfinite(distance) && std::isfinite(offset.z) && offset.z >= -0.3f &&
            offset.z < maxHeight && distance < range) nearbyCandidates.push_back({&source, distance});
    }
    std::sort(nearbyCandidates.begin(), nearbyCandidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.distance != b.distance) return a.distance < b.distance;
        return a.lamp->id < b.lamp->id;
    });
    if (nearbyCandidates.size() > 2) nearbyCandidates.resize(2); // at most two nearby fixtures (plus fading tails)
    const float dt = std::isfinite(delta) ? std::clamp(delta, 0.0f, 0.1f) : 0.0f;
    // EscapeUAB lamp fades v3: independent exponential attack and release (about 95% in the specified time).
    constexpr float attackSeconds = 0.850f;
    constexpr float releaseSeconds = 1.600f;
    constexpr float edgeLevel = 0.300f;
    // Fade out old assignments before moving a sound to a different source.
    for (int i = 0; i < kLampVoices; ++i) {
        const std::string id = "ceiling_lamp_hum_" + std::to_string(i);
        auto it = m_sounds.find(id);
        if (it == m_sounds.end()) continue;
        auto& voice = m_lampVoices[i];
        const auto candidate = std::find_if(nearbyCandidates.begin(), nearbyCandidates.end(), [&](const Candidate& v) { return v.lamp->id == voice.source; });
        float target = 0.0f;
        if (!voice.source.empty() && candidate != nearbyCandidates.end()) {
            const auto& p = candidate->lamp->position;
            ma_sound_set_position(it->second, p.x, p.y, p.z);
            const float t = std::clamp((range - candidate->distance) / (range - 0.35f), 0.0f, 1.0f);
            const float height = std::max(0.0f, p.z - listener.z);
            const float h = std::clamp((maxHeight - height) / 0.8f, 0.0f, 1.0f);
            const float spatial = edgeLevel + (1.0f - edgeLevel) * t * t * (3.0f - 2.0f*t);
            target = 0.260f * spatial * h * m_ambientVolume;
        }
        // Release continues at the last source position even after leaving the radius.
        // Never restart a playing voice just because the listener crosses the boundary.
        const float seconds = target > voice.gain ? attackSeconds : releaseSeconds;
        const float blend = 1.0f - std::exp(-3.0f * dt / seconds);
        voice.gain += (target - voice.gain) * blend;
        ma_sound_set_volume(it->second, voice.gain);
        if (!voice.source.empty() && candidate == nearbyCandidates.end() && voice.gain < 0.00015f) {
            ma_sound_stop(it->second);
            voice = {};
        }
    }
    for (const auto& candidate : nearbyCandidates) {
        if (std::any_of(m_lampVoices.begin(), m_lampVoices.end(), [&](const LampVoice& v) { return v.source == candidate.lamp->id; })) continue;
        for (int i = 0; i < kLampVoices; ++i) {
            auto& voice = m_lampVoices[i];
            if (!voice.source.empty()) continue;
            const std::string id = "ceiling_lamp_hum_" + std::to_string(i);
            auto it = m_sounds.find(id);
            if (it == m_sounds.end()) continue;
            voice.source = candidate.lamp->id;
            voice.gain = 0.0f;
            const auto& p = candidate.lamp->position;
            ma_sound_set_position(it->second, p.x, p.y, p.z);
            ma_sound_set_volume(it->second, 0.0f);
            ma_sound_seek_to_pcm_frame(it->second, 12017u * static_cast<unsigned>(i));
            ma_sound_start(it->second);
            break;
        }
    }
}

void AudioManager::resetMusicCursor() {
    const auto it = m_sounds.find("editor_music");
    if (it != m_sounds.end()) ma_sound_seek_to_pcm_frame(it->second, 0);
}

void AudioManager::setEnvironmentActive(bool active) {
    if (!m_initialized || active == m_environmentActive) return;
    m_environmentActive = active;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "EntornVGI_quest", "Quest environmental audio %s", active ? "active" : "paused");
#endif
    if (active) {
        playSound("wind", 0.14f * m_ambientVolume);
        if (!m_editorSettings.music.empty()) {
            const auto it = m_sounds.find("editor_music");
            if (it != m_sounds.end()) ma_sound_start(it->second);
        }
    } else {
        stopLampHum();
        stopSound("wind");
        stopSound("editor_music");
        for (int i = 0; i < 3; ++i) stopSound("paso_" + std::to_string(i));
        for (int i = 0; i < kDoorVoices; ++i) {
            stopSound("door_open_" + std::to_string(i));
            stopSound("door_close_" + std::to_string(i));
        }
    }
}
