#pragma once
#include <functional>
#include <array>
#include <memory>
#include <glm/glm.hpp>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>
#include "src/gameplay/player/FpsMovement.h"
#include "src/audio/EditorAudioSettings.h"

struct ma_engine;
struct ma_sound;

struct CeilingLampSource { std::string id; glm::vec3 position; };

class AudioManager {
public:
    struct HirityOutput;
    AudioManager();
    ~AudioManager();

    // noDevice: motor sin salida de audio, avanzado a mano con advanceWithoutDevice (pruebas).
    bool init(bool noDevice = false, const std::string& audioRoot = "assets/audio");
    void advanceWithoutDevice(unsigned int frames);
    void shutdown();

    // Devuelve un identificador de la reproduccion, o 0 si no se pudo iniciar.
    unsigned int playOneShot(const std::string& filepath, float volume = 1.0f, float pitch = 1.0f);
    // Sonido del escenario en coordenadas de juego, siempre por la salida principal.
    unsigned int playSpatialOneShot(const std::string& filepath, float volume, float x, float y, float z);
    // Hirity's logical playback keeps one ID/cursor while optionally routing a mono,
    // gain-limited copy to the DS4's explicit playback endpoint.
    unsigned int playHirityVoice(const std::string& filepath, float volume = 1.0f);
    bool configureHirityOutput(int mode, float digitalGain, bool controllerConnected);
    bool hiritySecondaryAvailable() const;
    // true mientras esa reproduccion siga sonando.
    bool isPlaying(unsigned int playback) const;
    // Segundos ya reproducidos de esa reproduccion; 0 si no existe.
    float playbackCursorSeconds(unsigned int playback) const;
    void stopOneShot(unsigned int playback);
    void stopAllOneShots();
    // Se avisa cada vez que un one-shot empieza a sonar de verdad.
    void setPlaybackListener(std::function<void(const std::string&, unsigned int, float)> listener);

    bool loadSound(const std::string& id, const std::string& filepath, bool loop = false, bool spatial = false);
    void playSound(const std::string& id, float volume = 1.0f);
    void stopSound(const std::string& id);

    void updateListener(float posX, float posY, float posZ, float dirX, float dirY, float dirZ);
    
    void setMasterVolume(float volume);
    // Scale applied to every one-shot (voices, ambient cues). 1 = unchanged.
    void setOneShotVolume(float volume);
    float oneShotVolume() const { return m_oneShotVolume; }
    float masterVolume() const { return m_masterVolume; }

    void playFootstep(fps::StepState estado);
    void playDoorSound(bool opening, float x, float y, float z, unsigned int afterPlayback = 0);
    void setEnvironmentActive(bool active);
    // EscapeUAB ceiling lamp hum v1: local 3D ambience, one continuous spatial voice.
    void updateLampHum(const std::vector<CeilingLampSource>& sources, const glm::vec3& listener, float delta, bool active);
    void updateServerHum(const glm::vec3& position, float targetGain, float delta, bool active, float activeRunSeconds = 0.0f);
    void updateHirityDucking(bool dialogueActive, float delta);
    const audioeditor::Settings& editorSettings() const { return m_editorSettings; }
    bool configureAudio(const std::string& root, const audioeditor::Settings& settings, bool allowMissing = false);
    void setMix(float effects, float ambience, float music);
    void resetMusicCursor();
    void updateMusic();
    void finishMusic();
    // Looping track of the main menu, with soft entry and exit. Call every frame before setEnvironmentActive.
    void setMenuMusic(bool active);
    // Player volume levels applied over each channel's nominal gain (game music uses setMix).
    void setChannelLevels(float menuMusic, float servers, float footsteps);
    static bool readWaveform(const std::string& path, std::vector<float>& peaks, float& seconds);

    bool isSoundPlaying(const std::string& id) const;
    bool hasSound(const std::string& id) const { return m_initialized && m_sounds.contains(id); }

private:
    // Finished: the ending section already played; only a new run starts the music again.
    enum class MusicState { Stopped, Start, Middle, End, Finished, Legacy };

    ma_engine* m_engine = nullptr;
    std::unique_ptr<HirityOutput> m_hirityOutput;
    int m_hirityMode = 0;
    float m_hirityDigitalGain = 1.0f;
    bool m_hirityControllerConnected = false;
    bool m_initialized = false;
    MusicState m_musicState = MusicState::Stopped;

	float m_masterVolume = 0.5f;
    float m_oneShotVolume = 1.0f;
    float m_sfxVolume = 1.0f;
    float m_ambientVolume = 1.0f;
    float m_ambientDuck = 1.0f;
    float m_menuMusicLevel = 0.5f, m_serverLevel = 0.2f, m_footstepLevel = 0.9f;
    bool m_menuMusic = false;
    bool m_environmentActive = false;
    audioeditor::Settings m_editorSettings;
    int m_lastFootstep = -1;
    std::minstd_rand m_footstepRng{20261207};
    static constexpr int kDoorVoices = 3;
    struct LampVoice {
        bool playing = false;
        float gain = 0.0f;
        glm::vec3 position{0.0f};
    };
    LampVoice m_lampVoice{};
    void stopLampHum();
    LampVoice m_serverVoice{};
    void stopServerHum();
    
    std::unordered_map<std::string, ma_sound*> m_sounds;
    struct OneShot {
        ma_sound* sound = nullptr;
        unsigned int id = 0;
        ma_sound* hiritySound = nullptr;
        void* hirityBuffer = nullptr;
        std::string filepath;
        float volume = 1.0f;
    };
    std::vector<OneShot> m_oneShotSounds;
    unsigned int m_lastPlayback = 0;
    std::function<void(const std::string&, unsigned int, float)> m_playbackListener;
    void startMusic();
    void stopMusic();
    void pauseMusic();
    void resumeMusic();
    const char* musicTrackId() const;
    void startMusicTrack(const std::string& id, MusicState state);
    void setMusicVolume();
    unsigned int startOneShot(const std::string& filepath, float volume, float pitch, const float* position);
};
