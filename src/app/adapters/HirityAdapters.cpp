#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/GrabTrace.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/gameplay/hirity/HiritiDirector.h"
#include "src/app/input/GamepadInput.h"
#include "src/app/input/CursorCapture.h"
#include <filesystem>

// State used only by this file.
namespace
{
	game::HiritiAudioTimer hiritiAudioTimer;
	bool ambientEnabled = true;
	float ambientInterval = 135.0f;

	// Dialogos, caras y avisos de comportamiento: logica compartida con Quest (src/gameplay/hirity).
	game::hiriti::HiritiDirector& director()
	{
		static game::hiriti::HiritiDirector instance(subtitleManager, audioManager, hiritiAnimator);
		instance.SetAcceptedDialogueCallback([](const std::string& id) {
			if (networkGame.IsHosting()) networkGame.PublishHirityDialogue(id);
		});
		return instance;
	}
}

bool& hirityAmbientEnabled() { return ambientEnabled; }
int consumeHirityAnomalyEvents() { return director().ConsumeAnomalyEvents(); }
void resetHirityForNewRun()
{
	hiritiAnimator.Reset();
	hiritiFollowPlayerEnabled = false;
	director().ResetBehaviour();
	director().ResetFaceSequence();
	director().ConsumeAnomalyEvents();
}
float& hirityVoiceVolume() { return director().VoiceVolume(); }
float& hirityAmbientInterval() { return ambientInterval; }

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
			// The approved old take says "tecla E". Keep it for keyboard users,
			// but never give that spoken instruction to a pad or OpenXR player.
			if (path == "assets/audio/hirity/dialogue/story/grab_me_keyboard_52.ogg" &&
				(networkGame.IsActive() || app::input::LastInputWasGamepad() || openXrManager.IsSessionRunning())) return;
			director().PlayVoiceCue(path, volume);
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
	if (networkGame.IsClient()) {
		game::hiriti::UpdateHiriti(hiritiBindings(), false, false, delta);
		return;
	}
	director().UpdateBehaviour(hiritiBindings(), puedeDescubrir, puedeProcesarColisiones, delta);
}

bool triggerHirityDialogue(const std::string& id, bool force)
{
	if (game::hiriti::IsKeyboardOnlyDialogue(id) &&
		(networkGame.IsActive() || app::input::LastInputWasGamepad() || openXrManager.IsSessionRunning())) return false;
	if (networkGame.IsClient()) return networkGame.RequestHirityDialogue(id);
	return director().Trigger(id, force);
}

void updateHiritiNetwork()
{
	if (networkGame.IsClient()) {
		netgame::HirityPresentationState state;
		if (networkGame.TakeHirityPresentation(state)) {
			hiritiAnimator.ApplyNetworkDiscovery((state.flags & 1u) != 0);
			if (hiritiAnimator.FaceVariant() != state.faceVariant) hiritiAnimator.SetFaceVariant(state.faceVariant);
			hiritiAnimator.SetGazeTargetPeer(state.gazeTargetPeer);
		}
		std::vector<std::string> dialogues;
		networkGame.TakeHirityDialogues(dialogues);
		for (const std::string& id : dialogues) {
			if (game::hiriti::IsKeyboardOnlyDialogue(id)) continue;
			director().Trigger(id, true);
		}
		return;
	}
	if (!networkGame.IsHosting()) return;
	std::vector<std::string> requests;
	networkGame.TakeHirityDialogueRequests(requests);
	for (const std::string& id : requests) {
		if (game::hiriti::IsKeyboardOnlyDialogue(id)) continue;
		if (id == "interaction.grab") hiritiAnimator.ApplyNetworkDiscovery(true), hiritiAnimator.MarkGrabbed();
		else if (id == "interaction.throw") hiritiAnimator.MarkThrownByPlayer(1.0f);
		director().Trigger(id);
	}
	netgame::HirityPresentationState state;
	state.flags = hiritiAnimator.IsDiscovered() ? 1u : 0u;
	state.faceVariant = static_cast<uint8_t>(hiritiAnimator.FaceVariant());
	state.gazeTargetPeer = hiritiAnimator.GazeTargetPeer();
	networkGame.PublishHirityPresentation(state);
}

void updateAmbientSound(bool activo, float delta)
{
	hiritiAudioTimer.SetInterval(ambientInterval);
	director().UpdateFaces(activo, delta);
	director().UpdateSilence(activo && fpsInputActive() && !networkGame.IsClient() && !desktopIntroActive() &&
		runClock.Running() && !runClock.Finished(), gameplayTutorialComplete(), delta);
	game::hiriti::UpdateAmbientAudio(hiritiBindings(), activo && fpsInputActive() && ambientEnabled &&
		!networkGame.IsClient() && !desktopIntroActive() && runClock.Running(), delta);
}
