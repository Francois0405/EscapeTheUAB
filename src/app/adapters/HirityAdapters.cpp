#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/PlayerState.h"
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
	// The key of the first puzzle is the confirmed reward event; the host/offline game owns the transition.
	bool horrorKeyPrimed = false, horrorKeyWasCollected = false, horrorWasOnline = false;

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
	director().ResetHorror();
	horrorKeyPrimed = horrorKeyWasCollected = horrorWasOnline = false;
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
				(networkGame.IsActive() || app::input::LastInputWasGamepad() || openXrManager.IsSessionRunning())) return false;
			return director().PlayVoiceCue(path, volume);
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

bool triggerHirityDialogueAfterCurrent(const std::string& id)
{
	// A client's lines are decided by the host, which receives the same request as before.
	if (networkGame.IsClient()) return networkGame.RequestHirityDialogue(id);
	return director().TriggerAfterCurrent(id);
}

void cancelQueuedHirityDialogue() { director().CancelQueuedDialogue(); }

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
			if (game::hiriti::IsAmbientEffectId(id)) {
				director().PlayEffect(id, sceneObjects, game::hiriti::HiritiPosition(hiritiBindings()));
				continue;
			}
			director().Trigger(id, true);   // sequence lines arrive in order and drive this device's own effects
		}
		return;
	}
	if (!networkGame.IsHosting()) return;
	std::vector<std::string> requests;
	networkGame.TakeHirityDialogueRequests(requests);
	for (const std::string& id : requests) {
		if (game::hiriti::IsKeyboardOnlyDialogue(id) || game::hiriti::IsHorrorSequenceId(id) ||
			game::hiriti::IsAmbientEffectId(id)) continue;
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
	const bool online = networkGame.IsActive();
	// Disconnecting, losing the run or stopping the session drops the sequence (and its effects) at once.
	if ((horrorWasOnline && !online) || runClock.Finished()) director().AbortHorror();
	horrorWasOnline = online;
	// Reward event: the first puzzle's key is picked up. Sampled once first so a loaded state never fires it.
	const bool keyCollected = slidingPuzzle && slidingPuzzle->llaveRecogida();
	if (activo && !networkGame.IsClient())
	{
		if (horrorKeyPrimed && keyCollected && !horrorKeyWasCollected) director().RequestHorrorSequence();
		horrorKeyPrimed = true;
		horrorKeyWasCollected = keyCollected;
	}
	if (activo)
		director().UpdateHorror(!networkGame.IsClient(), fpsInputActive() && !desktopIntroActive() &&
			runClock.Running() && !runClock.Finished(), delta);
	director().UpdateFaces(activo, delta);
	director().UpdateSilence(activo && fpsInputActive() && !networkGame.IsClient() && !desktopIntroActive() &&
		runClock.Running() && !runClock.Finished(), gameplayTutorialComplete(), delta);
	if (!networkGame.IsClient()) {
		const std::string effect = director().UpdateEffects(activo && fpsInputActive() &&
			!desktopIntroActive() && runClock.Running() && !runClock.Finished(),
			gameplayTutorialComplete() && ambientEnabled, delta,
			sceneObjects, physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : glm::vec3(0.0f),
			game::hiriti::HiritiPosition(hiritiBindings()));
		if (!effect.empty() && networkGame.IsHosting()) networkGame.PublishHirityDialogue(effect);
	}
	game::hiriti::UpdateAmbientAudio(hiritiBindings(), activo && fpsInputActive() && ambientEnabled &&
		!director().HorrorActive() &&
		!networkGame.IsClient() && !desktopIntroActive() && runClock.Running(), delta);
}

bool hirityHorrorActive() { return director().HorrorActive(); }
unsigned int takeHirityBehindWarning() { return director().TakeBehindWarning(); }

game::hiriti::HorrorEffects hirityHorrorEffects()
{
	// Desktop presentation only: never in pause, menus, the editor, a finished run or an OpenXR session.
	if (currentGameState != GAME_STATE_PLAYING || sceneEditor.IsEnabled() || openXrManager.IsSessionRunning() ||
		!runClock.Running() || runClock.Finished()) return {};
	return director().HorrorState();
}

float hirityHorrorFovDegrees() { return 60.0f * hirityHorrorEffects().fovScale; }

glm::dvec3 hirityHorrorLookOffset()
{
	const auto fx = hirityHorrorEffects();
	if (!fx.active || (fx.lookBlend <= 0.0f && fx.shake <= 0.0f)) return glm::dvec3(0.0);
	const glm::dvec3 eye(opvN.x, opvN.y, opvN.z);
	const glm::dvec3 forward(n[0] - opvN.x, n[1] - opvN.y, n[2] - opvN.z);
	const double length = glm::length(forward);
	if (length < 1.0e-6) return glm::dvec3(0.0);
	const glm::dvec3 dir = forward / length;
	glm::dvec3 offset(0.0);
	const auto it = std::find_if(sceneObjects.begin(), sceneObjects.end(), [](const SceneObject& o) { return o.id == "hiriti"; });
	if (fx.lookBlend > 0.0f && it != sceneObjects.end() && physicsScene)
	{
		glm::vec3 pos = it->position;
		physicsScene->DynamicObjectPosition(static_cast<int>(std::distance(sceneObjects.begin(), it)), pos);
		const glm::dvec3 toHirity = glm::dvec3(pos) - eye;
		const double distance = glm::length(toHirity);
		if (distance > 0.3)
		{
			const glm::dvec3 target = toHirity / distance;
			// Never swing the view around: a Hirity behind the player is ignored, and it fades in near the sides.
			const double facing = std::clamp((glm::dot(dir, target) + 0.1) / 0.6, 0.0, 1.0);
			const double weight = std::min(static_cast<double>(fx.lookBlend), 1.0) * 0.85 * facing;
			const glm::dvec3 blended = glm::normalize(glm::mix(dir, target, weight));
			offset += (blended - dir) * length;
		}
	}
	if (fx.shake > 0.0f)
	{
		glm::dvec3 right = glm::cross(dir, glm::dvec3(0.0, 0.0, 1.0));
		const double rightLength = glm::length(right);
		if (rightLength > 1.0e-6)
		{
			right /= rightLength;
			const glm::dvec3 up = glm::cross(right, dir);
			const double t = glfwGetTime();
			const double amplitude = 0.011 * fx.shake;   // about 0.6 degrees at the peak
			const double yaw = amplitude * (0.6 * std::sin(t * 41.0) + 0.4 * std::sin(t * 23.7 + 1.3));
			const double pitch = amplitude * (0.6 * std::sin(t * 37.3 + 0.7) + 0.4 * std::sin(t * 19.1));
			offset += (right * std::tan(yaw) + up * std::tan(pitch)) * length;
		}
	}
	return offset;
}
