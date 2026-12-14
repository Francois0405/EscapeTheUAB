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
#include "src/platform/dualshock4/DualShock4AudioEndpoint.h"
#include "src/audio/CeilingLampMix.h"
#include "src/platform/dualshock4/DualShock4AudioProcessing.h"
#include "src/audio/ServerRoomMix.h"
#include "src/audio/HirityDucking.h"
#include <iostream>
#include <filesystem>
#include <cctype>
#include <chrono>
#ifdef __ANDROID__
#include <android/log.h>
#endif

struct AudioManager::HirityOutput {
	ma_engine* engine = nullptr;
	std::chrono::steady_clock::time_point retryAt{};
};

namespace {
	void DestroyVoiceResources(ma_sound*& sound, void*& buffer) {
		if (sound) { ma_sound_uninit(sound); delete sound; sound = nullptr; }
		if (buffer) {
			auto* audioBuffer = static_cast<ma_audio_buffer*>(buffer);
			ma_audio_buffer_uninit(audioBuffer); delete audioBuffer; buffer = nullptr;
		}
	}

	bool InitMonoLimitedVoice(ma_engine* engine, const std::string& path, float gain,
		void*& buffer, ma_sound*& sound) {
		ma_decoder_config decoderConfig = ma_decoder_config_init(ma_format_f32, 2, 48000);
		ma_decoder decoder{};
		if (ma_decoder_init_file(path.c_str(), &decoderConfig, &decoder) != MA_SUCCESS) return false;
		ma_uint64 expected = 0;
		if (ma_decoder_get_length_in_pcm_frames(&decoder, &expected) != MA_SUCCESS) {
			ma_decoder_uninit(&decoder);
			return false;
		}
		if (expected == 0 || expected > static_cast<ma_uint64>(decoder.outputSampleRate) * 600) {
			ma_decoder_uninit(&decoder);
			return false;
		}
		std::vector<float> stereo(static_cast<std::size_t>(expected) * 2u);
		ma_uint64 framesRead = 0;
		const ma_result readResult = ma_decoder_read_pcm_frames(&decoder, stereo.data(), expected, &framesRead);
		ma_decoder_uninit(&decoder);
		if ((readResult != MA_SUCCESS && readResult != MA_AT_END) || framesRead == 0) return false;
		std::vector<float> mono(static_cast<std::size_t>(framesRead));
		for (std::size_t frame = 0; frame < mono.size(); ++frame)
			mono[frame] = ds4::audio::downmixFrameToMono(stereo.data() + frame * 2u, 2);
		for (float& sample : mono) sample = ds4::audio::applyGainWithSoftLimit(sample, gain);
		auto* stagedBuffer = new ma_audio_buffer();
		auto bufferConfig = ma_audio_buffer_config_init(ma_format_f32, 1, framesRead, mono.data(), nullptr);
		bufferConfig.sampleRate = 48000;
		if (ma_audio_buffer_init_copy(&bufferConfig, stagedBuffer) != MA_SUCCESS) { delete stagedBuffer; return false; }
		auto* stagedSound = new ma_sound();
		if (ma_sound_init_from_data_source(engine, reinterpret_cast<ma_data_source*>(&stagedBuffer->ref),
			MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, stagedSound) != MA_SUCCESS) {
			ma_audio_buffer_uninit(stagedBuffer); delete stagedBuffer; delete stagedSound; return false;
		}
		buffer = stagedBuffer;
		sound = stagedSound;
		return true;
	}
}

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
    const auto serverPath = (std::filesystem::path(audioRoot) / "sfx/server_room_fans.wav").string();
    if (std::filesystem::exists(serverPath) && loadSound("server_room_fans", serverPath, true, true)) {
        auto* sound = m_sounds.at("server_room_fans");
        ma_sound_set_attenuation_model(sound, ma_attenuation_model_none);
        ma_sound_set_volume(sound, 0.0f);
    }
    const auto humPath = (std::filesystem::path(audioRoot) / "sfx/ceiling_lamp_hum.wav").string();
    // Optional asset: the game must still start if an old package lacks it.
    if (std::filesystem::exists(humPath) && loadSound("ceiling_lamp_hum_0", humPath, true, true)) {
        auto* sound = m_sounds.at("ceiling_lamp_hum_0");
        // Attenuation is calculated once in CeilingLampMix, not a second time by miniaudio.
        ma_sound_set_attenuation_model(sound, ma_attenuation_model_none);
        ma_sound_set_pitch(sound, 1.0f);
        ma_sound_set_volume(sound, 0.0f);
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
    const bool segmentedMusic = !settings.musicStart.empty() || !settings.musicEnd.empty();
    if (segmentedMusic) {
        if (!settings.musicStart.empty()) load("editor_music_start", settings.musicStart, false, false);
        const std::string& middle = settings.musicMiddle.empty() ? settings.music : settings.musicMiddle;
        if (!middle.empty()) {
            load("editor_music_middle", middle, true, false);
            load("editor_music_menu", middle, true, false); // own cursor and fades
        }
        if (!settings.musicEnd.empty()) load("editor_music_end", settings.musicEnd, false, false);
    } else {
        const std::string& music = settings.musicMiddle.empty() ? settings.music : settings.musicMiddle;
        if (!music.empty()) {
            load("editor_music", music, true, false);
            load("editor_music_menu", music, true, false);
        }
    }
    if (!ok && !allowMissing) {
        for (auto& [id, sound] : staged) { ma_sound_uninit(sound); delete sound; }
        return false;
    }
    const bool active = m_environmentActive;
    const MusicState previousMusicState = m_musicState;
    stopMusic();
    if (const auto it = m_sounds.find("editor_music_menu"); it != m_sounds.end()) ma_sound_stop(it->second);
    m_menuMusic = false; // the next frame restarts it with the new mix
    setEnvironmentActive(false);
    // Music slots the new mix leaves unassigned must not survive: startMusic() picks by the tracks that exist.
    for (const char* id : {"editor_music", "editor_music_start", "editor_music_middle", "editor_music_end",
            "editor_music_menu"}) {
        if (staged.contains(id)) continue;
        if (const auto it = m_sounds.find(id); it != m_sounds.end()) {
            ma_sound_uninit(it->second); delete it->second; m_sounds.erase(it);
        }
    }
    for (auto& [id, sound] : staged) {
        const auto it = m_sounds.find(id);
        if (it != m_sounds.end()) { ma_sound_uninit(it->second); delete it->second; it->second = sound; }
        else m_sounds.emplace(id, sound);
    }
    m_editorSettings = settings;
    setMix(settings.effects, settings.ambience, settings.musicGain);
    setEnvironmentActive(active);
    // Reassigned tracks restart from the beginning; a paused game stays silent until it resumes.
    if (!active && previousMusicState == MusicState::End) finishMusic();
    return ok;
}

void AudioManager::setMusicVolume() {
    const float volume = m_editorSettings.musicGain * m_ambientDuck;
    for (const char* id : {"editor_music", "editor_music_start", "editor_music_middle", "editor_music_end"})
        if (const auto it = m_sounds.find(id); it != m_sounds.end()) ma_sound_set_volume(it->second, volume);
}

void AudioManager::setMix(float effects, float ambience, float music) {
    m_sfxVolume = m_editorSettings.effects = std::clamp(effects, 0.0f, 1.0f);
    m_ambientVolume = m_editorSettings.ambience = std::clamp(ambience, 0.0f, 1.0f);
    m_editorSettings.musicGain = std::clamp(music, 0.0f, 1.0f);
    if (const auto it = m_sounds.find("wind"); it != m_sounds.end())
        ma_sound_set_volume(it->second, 0.14f * m_ambientVolume * m_ambientDuck);
    setMusicVolume();
}

void AudioManager::updateHirityDucking(bool dialogueActive, float delta) {
    if (!m_initialized) return;
    m_ambientDuck = audio::hirity_mix::Approach(m_ambientDuck, dialogueActive, delta);
    if (const auto it = m_sounds.find("wind"); it != m_sounds.end())
        ma_sound_set_volume(it->second, 0.14f * m_ambientVolume * m_ambientDuck);
    setMusicVolume();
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
        if (oneShot.sound) { ma_sound_uninit(oneShot.sound); delete oneShot.sound; }
        if (oneShot.hiritySound) { ma_sound_uninit(oneShot.hiritySound); delete oneShot.hiritySound; }
        if (oneShot.hirityBuffer) {
			auto* audioBuffer = static_cast<ma_audio_buffer*>(oneShot.hirityBuffer);
			ma_audio_buffer_uninit(audioBuffer); delete audioBuffer;
		}
    }
    m_oneShotSounds.clear();

    // Limpiar todos los sonidos cargados
    for (auto& pair : m_sounds) {
        ma_sound_uninit(pair.second);
        delete pair.second;
    }
    m_sounds.clear();
    m_lampVoice = {};
	if (m_hirityOutput && m_hirityOutput->engine) {
		ma_engine_uninit(m_hirityOutput->engine);
		delete m_hirityOutput->engine;
	}
	m_hirityOutput.reset();
    m_serverVoice = {};

    ma_engine_uninit(m_engine);
    delete m_engine;
    m_engine = nullptr;
    m_initialized = false;
    m_environmentActive = false;
    m_lastFootstep = -1;
}

unsigned int AudioManager::playOneShot(const std::string& filepath, float volume, float pitch) {
    return startOneShot(filepath, volume, pitch, nullptr);
}

unsigned int AudioManager::playSpatialOneShot(const std::string& filepath, float volume, float x, float y, float z) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return 0;
    const float position[3] = {x, y, z};
    return startOneShot(filepath, volume, 1.0f, position);
}

unsigned int AudioManager::startOneShot(const std::string& filepath, float volume, float pitch, const float* position) {
    if (!m_initialized) {
        std::cerr << "[AudioManager] No se puede reproducir sin inicializar el motor: " << filepath << "\n";
        return 0;
    }
    if (!std::isfinite(volume) || volume < 0.0f || !std::isfinite(pitch) || pitch <= 0.0f) {
        std::cerr << "[AudioManager] Volumen o pitch no valido para " << filepath << ".\n";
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
		const bool primaryDone = !sound->sound || ma_sound_at_end(sound->sound) || !ma_sound_is_playing(sound->sound);
		const bool secondaryDone = !sound->hiritySound || ma_sound_at_end(sound->hiritySound) || !ma_sound_is_playing(sound->hiritySound);
		if (primaryDone && secondaryDone) {
			DestroyVoiceResources(sound->sound, sound->hirityBuffer);
			if (sound->hiritySound) { ma_sound_uninit(sound->hiritySound); delete sound->hiritySound; }
            sound = m_oneShotSounds.erase(sound);
        } else {
            ++sound;
        }
    }

    ma_sound* sound = new ma_sound();
    const ma_result initResult = ma_sound_init_from_file(m_engine, filepath.c_str(),
        position ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, NULL, sound);
    if (initResult != MA_SUCCESS) {
        delete sound;
        std::cerr << "[AudioManager] Error al cargar " << filepath << " (codigo " << initResult << ").\n";
        return 0;
    }

    ma_sound_set_volume(sound, volume * m_oneShotVolume);
    ma_sound_set_pitch(sound, pitch);
    if (position) {
        ma_sound_set_position(sound, position[0], position[1], position[2]);
        ma_sound_set_min_distance(sound, 2.5f);
        ma_sound_set_max_distance(sound, 14.0f);
        ma_sound_set_rolloff(sound, 0.9f);
    }
    const ma_result startResult = ma_sound_start(sound);
    if (startResult != MA_SUCCESS) {
        ma_sound_uninit(sound);
        delete sound;
        std::cerr << "[AudioManager] Error al reproducir " << filepath << " (codigo " << startResult << ").\n";
        return 0;
    }
    const unsigned int id = ++m_lastPlayback;
    m_oneShotSounds.push_back({ sound, id, nullptr, nullptr, filepath, volume });
    if (m_playbackListener) m_playbackListener(filepath, id, volume);
    return id;
}

bool AudioManager::configureHirityOutput(int mode, float digitalGain, bool controllerConnected) {
	mode = std::clamp(mode, 0, 2);
	digitalGain = std::clamp(std::isfinite(digitalGain) ? digitalGain : 1.0f, 0.0f, 3.0f);
	m_hirityMode = mode;
	m_hirityDigitalGain = digitalGain;
	m_hirityControllerConnected = controllerConnected;
	if (!m_initialized || mode == 0 || !controllerConnected) {
		if (m_hirityOutput && m_hirityOutput->engine) {
			for (OneShot& shot : m_oneShotSounds) {
				if (!shot.hiritySound) continue;
				float cursor = 0.0f;
				const bool active = ma_sound_is_playing(shot.hiritySound) && !ma_sound_at_end(shot.hiritySound);
				if (active) ma_sound_get_cursor_in_seconds(shot.hiritySound, &cursor);
				if (active && !shot.sound && m_engine) {
					auto* resumed = new ma_sound();
					if (ma_sound_init_from_file(m_engine, shot.filepath.c_str(), MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr, resumed) == MA_SUCCESS) {
						ma_sound_set_volume(resumed, shot.volume * m_oneShotVolume);
						ma_sound_seek_to_pcm_frame(resumed, static_cast<ma_uint64>(cursor * m_engine->sampleRate));
						if (ma_sound_start(resumed) == MA_SUCCESS) shot.sound = resumed;
						else { ma_sound_uninit(resumed); delete resumed; }
					} else delete resumed;
				}
				DestroyVoiceResources(shot.hiritySound, shot.hirityBuffer);
			}
			ma_engine_uninit(m_hirityOutput->engine);
			delete m_hirityOutput->engine;
			m_hirityOutput->engine = nullptr;
		}
		return false;
	}
	if (!m_hirityOutput) m_hirityOutput = std::make_unique<HirityOutput>();
	if (m_hirityOutput->engine) return true;
	if (std::chrono::steady_clock::now() < m_hirityOutput->retryAt) return false;
	m_hirityOutput->retryAt = std::chrono::steady_clock::now() + std::chrono::seconds(2);
#if defined(_WIN32)
	const ma_device* primaryDevice = ma_engine_get_device(m_engine);
	if (!primaryDevice || !primaryDevice->pContext) return false;
	ma_device_info* playbackDevices = nullptr;
	ma_uint32 playbackCount = 0;
	if (ma_context_get_devices(primaryDevice->pContext, &playbackDevices, &playbackCount, nullptr, nullptr) != MA_SUCCESS) return false;
	ma_device_id selectedId{};
	bool found = false;
	{
		std::vector<std::string> names;
		for (ma_uint32 i = 0; i < playbackCount; ++i) names.emplace_back(playbackDevices[i].name);
		const auto choice = ds4::audio::ChooseEndpoint(names);
		if (choice.index >= 0) { selectedId = playbackDevices[choice.index].id; found = true; }
	}
	if (!found) return false;
	auto* secondary = new ma_engine();
	ma_engine_config config = ma_engine_config_init();
	config.pContext = primaryDevice->pContext;
	config.pPlaybackDeviceID = &selectedId;
	config.channels = 1;
	config.sampleRate = 48000;
	if (ma_engine_init(&config, secondary) != MA_SUCCESS) { delete secondary; return false; }
	ma_engine_set_volume(secondary, m_masterVolume);
	m_hirityOutput->engine = secondary;
	return true;
#else
	return false;
#endif
}

bool AudioManager::hiritySecondaryAvailable() const {
	return m_hirityOutput && m_hirityOutput->engine != nullptr;
}

unsigned int AudioManager::playHirityVoice(const std::string& filepath, float volume) {
	if (!m_initialized || !std::isfinite(volume) || volume < 0.0f || !std::filesystem::exists(filepath))
		return playOneShot(filepath, volume);
	const bool secondary = hiritySecondaryAvailable() && m_hirityControllerConnected && m_hirityMode != 0;
	const bool primary = m_hirityMode != 1 || !secondary;
	ma_sound* mainSound = nullptr;
	if (primary) {
		mainSound = new ma_sound();
		if (ma_sound_init_from_file(m_engine, filepath.c_str(), MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr, mainSound) != MA_SUCCESS) {
			delete mainSound;
			return 0;
		}
		ma_sound_set_volume(mainSound, volume * m_oneShotVolume);
		if (ma_sound_start(mainSound) != MA_SUCCESS) { ma_sound_uninit(mainSound); delete mainSound; return 0; }
	}
	ma_sound* ds4Sound = nullptr;
	void* ds4Buffer = nullptr;
	if (secondary && !InitMonoLimitedVoice(m_hirityOutput->engine, filepath, m_hirityDigitalGain, ds4Buffer, ds4Sound))
		std::cerr << "[AudioManager] No se pudo preparar la voz mono del DS4; se mantiene la salida del ordenador.\n";
	if (secondary && !ds4Sound && !mainSound) {
		mainSound = new ma_sound();
		if (ma_sound_init_from_file(m_engine, filepath.c_str(), MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr, mainSound) != MA_SUCCESS) { delete mainSound; return 0; }
		ma_sound_set_volume(mainSound, volume * m_oneShotVolume);
		if (ma_sound_start(mainSound) != MA_SUCCESS) { ma_sound_uninit(mainSound); delete mainSound; return 0; }
	}
	if (ds4Sound) {
		ma_sound_set_volume(ds4Sound, volume * m_oneShotVolume);
		if (ma_sound_start(ds4Sound) != MA_SUCCESS) { DestroyVoiceResources(ds4Sound, ds4Buffer); }
	}
	if (!mainSound && !ds4Sound) return 0;
	const unsigned int id = ++m_lastPlayback;
	m_oneShotSounds.push_back({ mainSound, id, ds4Sound, ds4Buffer, filepath, volume });
	if (m_playbackListener) m_playbackListener(filepath, id, volume);
	return id;
}

bool AudioManager::isPlaying(unsigned int playback) const {
    for (const OneShot& oneShot : m_oneShotSounds)
        if (oneShot.id == playback)
			return (oneShot.sound && ma_sound_is_playing(oneShot.sound) && !ma_sound_at_end(oneShot.sound)) ||
				(oneShot.hiritySound && ma_sound_is_playing(oneShot.hiritySound) && !ma_sound_at_end(oneShot.hiritySound));
    return false;
}

float AudioManager::playbackCursorSeconds(unsigned int playback) const {
    for (const OneShot& oneShot : m_oneShotSounds)
        if (oneShot.id == playback) {
            float seconds = 0.0f;
			ma_sound* source = oneShot.sound ? oneShot.sound : oneShot.hiritySound;
			return source && ma_sound_get_cursor_in_seconds(source, &seconds) == MA_SUCCESS ? seconds : 0.0f;
        }
    return 0.0f;
}

void AudioManager::stopOneShot(unsigned int playback) {
    for (const OneShot& oneShot : m_oneShotSounds)
        if (oneShot.id == playback) {
			if (oneShot.sound) ma_sound_stop(oneShot.sound);
			if (oneShot.hiritySound) ma_sound_stop(oneShot.hiritySound);
		}
}

void AudioManager::stopAllOneShots() {
    for (const OneShot& oneShot : m_oneShotSounds) {
		if (oneShot.sound) { ma_sound_uninit(oneShot.sound); delete oneShot.sound; }
		if (oneShot.hiritySound) { ma_sound_uninit(oneShot.hiritySound); delete oneShot.hiritySound; }
		if (oneShot.hirityBuffer) {
			auto* audioBuffer = static_cast<ma_audio_buffer*>(oneShot.hirityBuffer);
			ma_audio_buffer_uninit(audioBuffer); delete audioBuffer;
		}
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
	if (m_hirityOutput && m_hirityOutput->engine) ma_engine_set_volume(m_hirityOutput->engine, m_masterVolume);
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
    ma_sound_set_volume(snd, volumen * m_sfxVolume * 0.78f * m_footstepLevel);
    ma_sound_set_pitch(snd, pitch);
    ma_sound_seek_to_pcm_frame(snd, 0);
    ma_sound_start(snd);
}
bool AudioManager::isSoundPlaying(const std::string& id) const {
    const auto it = m_sounds.find(id);
    return m_initialized && it != m_sounds.end() &&
        ma_sound_is_playing(it->second) && !ma_sound_at_end(it->second);
}

void AudioManager::playDoorSound(bool opening, float x, float y, float z, unsigned int afterPlayback) {
    if (!m_initialized || !m_environmentActive || !std::isfinite(x) ||
        !std::isfinite(y) || !std::isfinite(z)) return;
    const std::string prefix = opening ? "door_open_" : "door_close_";
    std::string selected;
    for (int i = 0; i < kDoorVoices; ++i) {
        const std::string id = prefix + std::to_string(i);
        const auto voice = m_sounds.find(id);
        if (voice == m_sounds.end()) continue;
        if (selected.empty()) selected = id;
        if (ma_node_get_state(voice->second) != ma_node_state_started || ma_sound_at_end(voice->second)) {
            selected = id;
            break;
        }
    }
    if (selected.empty()) return;
    ma_uint64 startFrame = 0;
    if (afterPlayback != 0) {
        const auto cue = std::find_if(m_oneShotSounds.begin(), m_oneShotSounds.end(),
            [afterPlayback](const OneShot& sound) { return sound.id == afterPlayback; });
        float duration = 0.0f;
        float cursor = 0.0f;
        if (cue != m_oneShotSounds.end() && ma_sound_is_playing(cue->sound) &&
            ma_sound_get_length_in_seconds(cue->sound, &duration) == MA_SUCCESS &&
            ma_sound_get_cursor_in_seconds(cue->sound, &cursor) == MA_SUCCESS) {
            const float remaining = std::max(0.0f, duration - cursor);
            startFrame = ma_engine_get_time_in_pcm_frames(m_engine) +
                static_cast<ma_uint64>(std::ceil(remaining * ma_engine_get_sample_rate(m_engine)));
        }
    }
    auto* sound = m_sounds.at(selected);
    ma_sound_set_position(sound, x, y, z);
    ma_sound_set_start_time_in_pcm_frames(sound, startFrame);
    playSound(selected, 0.88f * m_sfxVolume);
}

// EscapeUAB ceiling lamp hum v4: one continuous spatial voice for the whole lamp field.
void AudioManager::stopLampHum() {
    if (const auto it = m_sounds.find("ceiling_lamp_hum_0"); it != m_sounds.end()) {
        ma_sound_set_volume(it->second, 0.0f);
        ma_sound_stop(it->second);
    }
    m_lampVoice = {};
}

void AudioManager::updateLampHum(const std::vector<CeilingLampSource>& sources,
    const glm::vec3& listener, float delta, bool active) {
    if (!m_initialized) return;
    if (!active || !m_environmentActive || !std::isfinite(listener.x) ||
        !std::isfinite(listener.y) || !std::isfinite(listener.z)) { stopLampHum(); return; }
    const auto it = m_sounds.find("ceiling_lamp_hum_0");
    if (it == m_sounds.end()) return;
    auto* sound = it->second;
    auto& voice = m_lampVoice;
    const auto mix = audio::lamp::ComputeTarget(sources, listener);
    const float ambience = std::isfinite(m_ambientVolume) ? std::clamp(m_ambientVolume, 0.0f, 1.0f) : 0.0f;
    const float target = mix.gain * ambience * m_ambientDuck;
    if (target > audio::lamp::kStopGain) {
        const glm::vec3 position(mix.x, mix.y, mix.z);
        if (!voice.playing) {
            voice.position = position;
            voice.gain = 0.0f;
            ma_sound_set_position(sound, position.x, position.y, position.z);
            ma_sound_set_volume(sound, 0.0f);
            // No seek: resume the same loop cursor; never restart on a lamp change.
            if (ma_sound_start(sound) != MA_SUCCESS) return;
            voice.playing = true;
        } else {
            voice.position += (position - voice.position) * audio::lamp::Blend(delta, audio::lamp::kPositionSeconds);
            ma_sound_set_position(sound, voice.position.x, voice.position.y, voice.position.z);
        }
    }
    if (!voice.playing) return;
    // Outside the radius, keep the last world position and fade the same voice out.
    voice.gain = audio::lamp::ApproachGain(voice.gain, target, delta);
    ma_sound_set_volume(sound, voice.gain);
    if (target <= audio::lamp::kStopGain && voice.gain <= audio::lamp::kStopGain) stopLampHum();
}

void AudioManager::stopMusic() {
    for (const char* id : {"editor_music", "editor_music_start", "editor_music_middle", "editor_music_end"})
        stopSound(id);
    m_musicState = MusicState::Stopped;
}

void AudioManager::startMusicTrack(const std::string& id, MusicState state) {
    if (!m_sounds.contains(id)) { m_musicState = MusicState::Stopped; return; }
    playSound(id, m_editorSettings.musicGain * m_ambientDuck);
    m_musicState = state;
}

void AudioManager::startMusic() {
    stopMusic();
    if (m_sounds.contains("editor_music_start")) {
        startMusicTrack("editor_music_start", MusicState::Start);
    } else if (m_sounds.contains("editor_music_middle")) {
        startMusicTrack("editor_music_middle", MusicState::Middle);
    } else if (m_sounds.contains("editor_music")) {
        startMusicTrack("editor_music", MusicState::Legacy);
    }
}

const char* AudioManager::musicTrackId() const {
    switch (m_musicState) {
    case MusicState::Start: return "editor_music_start";
    case MusicState::Middle: return "editor_music_middle";
    case MusicState::Legacy: return "editor_music";
    default: return nullptr;
    }
}

// Pausing keeps both the phase and the cursor. The ending section belongs to the result screen, not to the
// environment, so it keeps playing.
void AudioManager::pauseMusic() {
    if (const char* id = musicTrackId()) stopSound(id);
}

void AudioManager::resumeMusic() {
    if (m_musicState == MusicState::Stopped) { startMusic(); return; }
    const char* id = musicTrackId();
    if (!id) return;
    const auto it = m_sounds.find(id);
    if (it == m_sounds.end()) return;
    // Starting a sound that reached its end would rewind it; updateMusic() moves on to the loop instead.
    if (m_musicState != MusicState::Start || !ma_sound_at_end(it->second)) ma_sound_start(it->second);
}

// New run: rewind. It starts now when the environment is audible, otherwise on its next activation.
void AudioManager::resetMusicCursor() {
    stopMusic();
    if (m_environmentActive) startMusic();
}

void AudioManager::setChannelLevels(float menuMusic, float servers, float footsteps) {
    const auto level = [](float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; };
    m_menuMusicLevel = level(menuMusic);
    m_serverLevel = level(servers);
    m_footstepLevel = level(footsteps);
    if (const auto it = m_sounds.find("editor_music_menu"); it != m_sounds.end())
        ma_sound_set_volume(it->second, m_menuMusicLevel);
}

void AudioManager::setMenuMusic(bool active) {
    if (!m_initialized || active == m_menuMusic) return;
    const auto it = m_sounds.find("editor_music_menu");
    if (it == m_sounds.end()) return;
    m_menuMusic = active;
    if (active) {
        stopMusic(); // the ending or game section never overlaps the menu
        ma_sound_reset_stop_time_and_fade(it->second);
        ma_sound_set_volume(it->second, m_menuMusicLevel);
        ma_sound_set_fade_in_milliseconds(it->second, 0.0f, 1.0f, 1500);
        ma_sound_start(it->second);
    } else {
        ma_sound_set_fade_in_milliseconds(it->second, -1.0f, 0.0f, 600);
    }
}

void AudioManager::updateMusic() {
    if (!m_initialized) return;
    if (!m_menuMusic)
        if (const auto it = m_sounds.find("editor_music_menu"); it != m_sounds.end() &&
            ma_sound_is_playing(it->second) && ma_sound_get_current_fade_volume(it->second) <= 0.001f)
            ma_sound_stop(it->second);
    if (m_musicState == MusicState::End) {
        const auto end = m_sounds.find("editor_music_end");
        if (end == m_sounds.end() || !ma_sound_is_playing(end->second)) m_musicState = MusicState::Finished;
        return;
    }
    if (m_musicState != MusicState::Start || !m_environmentActive) return;
    const auto start = m_sounds.find("editor_music_start");
    if (start == m_sounds.end()) { m_musicState = MusicState::Stopped; return; }
    if (ma_sound_is_playing(start->second) && !ma_sound_at_end(start->second)) return;
    if (m_sounds.contains("editor_music_middle"))
        startMusicTrack("editor_music_middle", MusicState::Middle);
    else
        m_musicState = MusicState::Stopped;
}

void AudioManager::finishMusic() {
    stopMusic();
    if (m_sounds.contains("editor_music_end"))
        startMusicTrack("editor_music_end", MusicState::End);
}

void AudioManager::stopServerHum() {
    if (const auto it = m_sounds.find("server_room_fans"); it != m_sounds.end()) {
        ma_sound_set_volume(it->second, 0.0f);
        ma_sound_stop(it->second);
    }
    m_serverVoice = {};
}

void AudioManager::updateServerHum(const glm::vec3& position, float targetGain, float delta, bool active, float activeRunSeconds) {
    if (!m_initialized) return;
    if (!active || !m_environmentActive || !std::isfinite(targetGain) ||
        !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)) {
        stopServerHum(); return;
    }
    const auto it = m_sounds.find("server_room_fans");
    if (it == m_sounds.end()) return;
    auto* sound = it->second;
    auto& voice = m_serverVoice;
    const float ambience = std::isfinite(m_ambientVolume) ? std::clamp(m_ambientVolume, 0.0f, 1.0f) : 0.0f;
    const audio::server::LoadMix load = audio::server::Load(activeRunSeconds);
<<<<<<< HEAD
    const float target = std::clamp(targetGain, 0.0f, 0.42f) * ambience * m_ambientDuck * load.gain * m_serverLevel * audio::server::FanTrim;
=======
    const float target = std::clamp(targetGain, 0.0f, audio::server::RoomGain) * ambience * m_ambientDuck * load.gain * m_serverLevel;
>>>>>>> integration/presentation-prep
    ma_sound_set_pitch(sound, load.pitch);
    if (!voice.playing && target > audio::server::StopGain) {
        voice.gain = 0.0f;
        voice.position = position;
        ma_sound_set_position(sound, position.x, position.y, position.z);
        ma_sound_set_volume(sound, 0.0f);
        // Resume the same PCM cursor; never restart on door transitions.
        if (ma_sound_start(sound) != MA_SUCCESS) return;
        voice.playing = true;
    }
    if (!voice.playing) return;
    voice.gain = audio::server::Approach(voice.gain, target, delta);
    ma_sound_set_volume(sound, voice.gain);
    if (target <= audio::server::StopGain && voice.gain <= audio::server::StopGain) stopServerHum();
}

void AudioManager::setEnvironmentActive(bool active) {
    if (!m_initialized || active == m_environmentActive) return;
    m_environmentActive = active;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "EntornVGI_quest", "Quest environmental audio %s", active ? "active" : "paused");
#endif
    if (active) {
        playSound("wind", 0.14f * m_ambientVolume * m_ambientDuck);
        resumeMusic();
    } else {
        stopLampHum();
        stopServerHum();
        stopSound("wind");
        pauseMusic();
        for (int i = 0; i < 3; ++i) stopSound("paso_" + std::to_string(i));
        for (int i = 0; i < kDoorVoices; ++i) {
            stopSound("door_open_" + std::to_string(i));
            stopSound("door_close_" + std::to_string(i));
        }
    }
}
