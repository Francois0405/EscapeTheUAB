#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis_compat.h>
#undef STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_INCLUDE_STB_VORBIS_H
#define MINIAUDIO_IMPLEMENTATION
#include <vector>
#include <cstdlib>
#include <cmath>
#include "miniaudio.h"

#include "src/audio/AudioManager.h"
#include <iostream>
#include <filesystem>

AudioManager::AudioManager() {}

AudioManager::~AudioManager() {
    shutdown();
}

bool AudioManager::init(bool noDevice) {
    m_engine = new ma_engine();
    ma_engine_config config = ma_engine_config_init();
    if (noDevice) {
        config.noDevice = MA_TRUE;
        config.channels = 2;
        config.sampleRate = 48000;
    }
    ma_result result = ma_engine_init(&config, m_engine);
    
    if (result != MA_SUCCESS) {
        std::cerr << "[AudioManager] Error al iniciar motor de audio. El juego continuara sin sonido.\n";
        delete m_engine;
        m_engine = nullptr;
        return false; // No cerramos el juego si no hay tarjeta de sonido
    }

    m_initialized = true;
    ma_engine_set_volume(m_engine, m_masterVolume);

    // Los sonidos de pasos son opcionales: el repositorio no los incluye todavia.
    // Se cargan de assets/audio/paso_1..3.wav. Nada llama todavia a playFootstep (ARCHITECTURE.md, O3).
    int pasosCargados = 0;
    for (int i = 0; i < 3; ++i) {
        const std::string ruta = "assets/audio/paso_" + std::to_string(i + 1) + ".wav";
        if (std::filesystem::exists(ruta) && loadSound("paso_" + std::to_string(i), ruta, false, false))
            ++pasosCargados;
    }
    if (pasosCargados == 0)
        std::clog << "[AudioManager] Sin sonidos de pasos en assets/audio; el juego continua sin ellos.\n";

    return true;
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

    ma_engine_uninit(m_engine);
    delete m_engine;
    m_engine = nullptr;
    m_initialized = false;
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
    m_sounds[id] = sound;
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
    static int ultimoIndice = -1;
    int indice = std::rand() % static_cast<int>(disponibles.size());
    if (disponibles.size() > 1 && indice == ultimoIndice) {
        indice = (indice + 1) % static_cast<int>(disponibles.size());
    }
    ultimoIndice = indice;

    // Ajustar volumen y pitch según si camina, corre o va agachado
    float volumen = 0.55f;
    float pitch   = 1.0f;

    switch (estado) {
        case fps::StepState::Sprint:
            volumen = 0.90f;
            pitch   = 1.15f;
            break;
        case fps::StepState::Crouched:
            volumen = 0.25f;
            pitch   = 0.85f;
            break;
        case fps::StepState::Walking:
        default:
            volumen = 0.55f;
            pitch   = 1.0f;
            break;
    }

    // Variación orgánica sutil (+/- 5% en pitch)
    float variacion = 0.95f + static_cast<float>(std::rand()) / (static_cast<float>(RAND_MAX / 0.10f));
    pitch *= variacion;

    ma_sound* snd = m_sounds[disponibles[indice]];
    ma_sound_set_volume(snd, volumen * m_masterVolume * m_sfxVolume);
    ma_sound_set_pitch(snd, pitch);
    ma_sound_seek_to_pcm_frame(snd, 0);
    ma_sound_start(snd);
}