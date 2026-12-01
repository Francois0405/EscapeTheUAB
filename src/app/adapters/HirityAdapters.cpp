#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/GrabTrace.h"
#include <filesystem>

// State used only by this file.
namespace
{
	game::HiritiAudioTimer hiritiAudioTimer;
}

// Contexto prestado a src/gameplay/hirity: el estado sigue siendo de src/app.
const game::hiriti::HiritiContext& hiritiBindings()
{
	static const game::hiriti::HiritiContext contexto{
		audioManager, hiritiAnimator, hiritiAudioTimer, sceneObjects, physicsScene, physicsWorld,
		networkGame, hiritiFollowPlayerEnabled, hiritiFollowStopDistance, hiritiFollowMaxSpeed,
		[](glm::vec3& origen, glm::vec3& direccion) { gazeOriginAndDirection(origen, direccion); },
		[] { return glm::vec2(static_cast<float>(n[0] - opvN.x), static_cast<float>(n[1] - opvN.y)); },
		[] { return glfwGetTime(); },
		[] { return grabTraceEnabled(); },
		[](const std::string& registro) { emitGrabTrace(registro); },
		[](const char* evento, uint32_t id, net::PeerId peer, net::PeerId propietario,
			const glm::vec3& position, const glm::vec3& punto, const char* detalle)
			{ traceGrab(evento, id, peer, propietario, position, punto, detalle); },
		[](const std::string& path, float volume) {
			const auto id = subtitleManager.IdForAudio(path);
			if (id.empty()) return;
			subtitleManager.Trigger(id, [volume](const std::string& file) { return audioManager.playOneShot(file, volume); },
				[](unsigned int playback) { return audioManager.isPlaying(playback); },
				[](unsigned int playback) { audioManager.stopOneShot(playback); }, false,
				[](const std::string& file) { std::error_code e; return std::filesystem::is_regular_file(file, e); });
		}
	};
	return contexto;
}

void playHiritiSoundCue(const std::string& ruta, float volumenBase)
{
	game::hiriti::PlayHiritiSound(hiritiBindings(), ruta, volumenBase);
}

void updateHiritiBehaviour(bool puedeDescubrir, bool puedeProcesarColisiones, float delta)
{
	const bool descubierto = hiritiAnimator.IsDiscovered();
	game::hiriti::UpdateHiriti(hiritiBindings(), puedeDescubrir, puedeProcesarColisiones, delta);
	if (!descubierto && hiritiAnimator.IsDiscovered()) triggerHirityDialogue("intro.wakeup");
}

bool triggerHirityDialogue(const std::string& id, bool force)
{
	return subtitleManager.Trigger(id, [](const std::string& path) { return audioManager.playOneShot(path); },
		[](unsigned int playback) { return audioManager.isPlaying(playback); },
		[](unsigned int playback) { audioManager.stopOneShot(playback); }, force,
		[](const std::string& path) { std::error_code error; return std::filesystem::is_regular_file(path, error); });
}

void updateAmbientSound(bool activo, float delta)
{
	if (activo) subtitleManager.Advance(delta);
	game::hiriti::UpdateAmbientAudio(hiritiBindings(), activo, delta);
}
