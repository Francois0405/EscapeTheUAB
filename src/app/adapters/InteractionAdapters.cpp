#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/app/render/RetroCapture.h"
#include "src/app/input/CursorCapture.h"
#include "src/app/adapters/GrabTrace.h"
#include "src/rendering/NightApparition.h"
#include <filesystem>
#include <random>

namespace
{
	game::tutorial::State tutorialState;
	std::uint64_t objectivesGeneration = 0;
	std::string restartError;
	glm::vec2 defeatStartLook(0.0f), defeatTargetLook(0.0f);
	std::minstd_rand chemicalPickupPitchRng{20261213};

	void playChemicalPuzzlePickup(bool glassware)
	{
		const auto& settings = audioManager.editorSettings();
		const std::string& relativePath = glassware ? settings.glasswarePickup : settings.chemicalBottlePickup;
		if (relativePath.empty()) return;
		const std::string path = (std::filesystem::path("assets/audio") / relativePath).string();
		const float pitch = std::uniform_real_distribution<float>(0.96f, 1.04f)(chemicalPickupPitchRng);
		audioManager.playOneShot(path, settings.effects, pitch);
	}

	glm::vec2 LookAngles(const glm::vec3& direction)
	{
		return {std::atan2(direction.y, direction.x),
			std::atan2(direction.z, glm::length(glm::vec2(direction.x,direction.y)))};
	}
	void PrepareDefeatFocus()
	{
		glm::vec3 eye, direction;
		gazeOriginAndDirection(eye, direction);
		defeatStartLook = LookAngles(direction);
		defeatTargetLook = {defeatStartLook.x, 0.0f};
		if (!physicsScene) return;
		for (std::size_t i = 0; i < sceneObjects.size(); ++i)
		{
			if (sceneObjects[i].id != "hiriti") continue;
			const glm::vec3 target(physicsScene->VisualMatrixOf(static_cast<int>(i),sceneObjects[i])[3]);
			const glm::vec3 offset = target-eye;
			if (glm::length(offset) > 0.1f)
			{
				const glm::vec2 look = LookAngles(offset);
				defeatTargetLook.x = defeatStartLook.x + std::remainder(look.x-defeatStartLook.x,6.28318531f);
				defeatTargetLook.y = std::clamp(look.y,-1.3f,1.3f);
			}
			break;
		}
	}
	bool movementOriginSet = false;
	glm::vec3 movementOrigin(0.0f);
	void observeTutorial(game::tutorial::Event event)
	{
		const bool wasComplete = tutorialState.Prompt(game::tutorial::Platform::Desktop) == nullptr;
		tutorialState.Observe(event);
		if (!wasComplete && tutorialState.Prompt(game::tutorial::Platform::Desktop) == nullptr && hiritiAnimator.IsDiscovered())
			triggerHirityDialogue("tutorial.complete");
	}
}

void resetGameplayTutorial() { ++objectivesGeneration; tutorialState.Reset(); movementOriginSet = false; subtitleManager.ResetDialoguePrefix("tutorial."); subtitleManager.ResetDialoguePrefix("progress."); }
bool canUseGameplayResult()
{
	// Never end a shared session locally or discard unsaved editor work on retry.
	return currentGameState == GAME_STATE_PLAYING && fpsModeActive() && !sceneEditor.IsEnabled() &&
		!sceneEditor.HasUnsavedChanges() && sceneSerializer.IsLoaded() &&
		!networkGame.IsOnline() && !networkGame.IsActive() && !openXrManager.IsSessionRunning() &&
		!stereoTestMode && !retroCaptureEnabled();
}

void showGameplayOutcome()
{
	if (runClock.Result() == game::run::Outcome::None || currentGameState != GAME_STATE_PLAYING) return;
	if (runClock.Result() == game::run::Outcome::TimeExpired) PrepareDefeatFocus();
	currentGameState = GAME_STATE_RESULT;
	fpsPaused = true;
	showDebugPanels = false;
	showNetworkPanel = false;
	restartError.clear();
	cancelThrowChargeInput();
	currentInteractionTarget = {};
	physicsWorld.SetPlayerVelocity(glm::vec3(0.0f));
	physicsWorld.SetPaused(true);
	audioManager.stopSound("sanity_heartbeat");
	audioManager.setEnvironmentActive(false);
	audioManager.stopAllOneShots();
	audioManager.finishMusic();
	sanitySystem.SuspendHeartbeat();
	subtitleManager.Clear();
	syncFpsCursor(window);
}

void updateGameplayEnding(float delta)
{
    if (currentGameState != GAME_STATE_RESULT || !runClock.EndingActive()) return;
    if (runClock.AdvanceEnding(delta, glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE)) {
        // Original recorded line already listed in the project's verified audio catalog.
        // Subtitle still appears if the recording is missing from this installation.
        const char* path = "assets/audio/hirity/searching/venaquihirity.ogg";
        if (std::filesystem::exists(path)) audioManager.playOneShot(path, hirityVoiceVolume());
    }
    if (runClock.Result() != game::run::Outcome::TimeExpired) return;
    const float t = rendering::night::Ease(0.0f,rendering::night::kStageAt,static_cast<float>(runClock.EndingTime()));
    const glm::vec2 look = glm::mix(defeatStartLook,defeatTargetLook,t);
    n[0] = opvN.x + std::cos(look.y)*std::cos(look.x);
    n[1] = opvN.y + std::cos(look.y)*std::sin(look.x);
    n[2] = opvN.z + std::sin(look.y);
}

void finishGameplayRun()
{
	if (canUseGameplayResult() && runClock.Escape()) {
		showGameplayOutcome();
		// The dawn transition is the victory cue; no overlapping gameplay dialogue.
	}
}

void previewGameplayResult(bool escaped)
{
	if (canUseGameplayResult() && runClock.Preview(escaped ? game::run::Outcome::Escaped : game::run::Outcome::TimeExpired))
		showGameplayOutcome();
}

const std::string& gameplayRestartError() { return restartError; }

bool restartCompletedGameplayRun()
{
	// Reload the saved scene, never serialize runtime transforms or delete editor changes.
	if (sceneEditor.HasUnsavedChanges() || !sceneSerializer.IsLoaded() || networkGame.IsActive() ||
		networkGame.IsOnline() || openXrManager.IsSessionRunning()) {
		restartError = "No se puede reiniciar en este modo. Guarda la escena y termina la sesion.";
		return false;
	}
	const auto path = sceneSerializer.Ruta();
	cancelThrowChargeInput();
	if (physicsScene) physicsScene->ReleaseGrab();
	// The previous capsule may be crouched underneath furniture. Recreate it at spawn.
	physicsWorld.RemovePlayerBody();
	if (!loadAndApplyScene(path) || !spawnPhysicsPlayer()) {
		restartError = "No se pudo recargar la escena. Revisa el registro y vuelve a intentarlo.";
		return false;
	}
	audioManager.stopAllOneShots();
	subtitleManager.ResetDialogue();
	subtitleManager.Clear();
	resetDesktopIntro();
	demoDoorPlayback = {};
	demoDoorAngle = 0.0f;
	currentInteractionTarget = {};
	restartError.clear();
	return true;
}
game::objectives::Snapshot gameplayObjectives()
{
    game::objectives::Snapshot s;
    const bool sharedSession = networkGame.IsActive();
    s.enabled = !networkGame.IsOnline();
    s.cinematic = desktopIntroCameraControlled();
    s.phoneCollected = desktopIntroPhoneCollected();
    s.phoneRequired = desktopIntroPhoneOnDesk() || s.phoneCollected;
    s.moved = tutorialState.Has(game::tutorial::Event::Move);
    s.doorOpened = tutorialState.Has(game::tutorial::Event::OpenDoor);
    s.puzzleAvailable = slidingPuzzle && slidingPuzzle->keyObjectIndex() >= 0;
    s.puzzleSolved = s.puzzleAvailable && slidingPuzzle->estaResuelto();
    if (broomPuzzle && broomPuzzle->hayDispositivo()) {
        s.broomTaken = broomPuzzle->escobaCogida();
        s.stainCleaned = broomPuzzle->manchaLimpia();
        s.codeSolved = broomPuzzle->codigoResuelto();
        // No se anuncia el puzle hasta que el jugador ha salido del arranque (abierto una puerta) o ya ha cogido la escoba.
        s.broomAvailable = sharedSession || s.doorOpened || s.broomTaken || s.stainCleaned;
        if (sharedSession) { s.moved = true; s.doorOpened = true; }
    }
    s.keyCollected = s.puzzleAvailable && slidingPuzzle->llaveRecogida();
    s.escaped = runClock.Result() == game::run::Outcome::Escaped && !runClock.IsPreview();
    s.generation = objectivesGeneration;
    // Do not impose the classroom objectives on arbitrary editor/custom scenes.
    s.enabled = (s.enabled || sharedSession) && (s.phoneRequired || s.puzzleAvailable || s.broomAvailable);
    return s;
}

const char* gameplayTutorialPrompt()
{
	if (const char* prompt = desktopIntroPrompt()) return prompt;
	if (slidingPuzzle && !networkGame.IsActive() && slidingPuzzle->keyObjectIndex() >= 0) {
		if (slidingPuzzle->llaveDisponible()) return "OBJETIVO: Recoge la llave del tablero [E]";
		if (slidingPuzzle->llaveRecogida()) return "LLAVE CONSEGUIDA | Explora el laboratorio y el laberinto";
		if (tutorialState.Has(game::tutorial::Event::Move)) return "OBJETIVO: Completa el puzle del laboratorio";
	}
	return tutorialState.Prompt(game::tutorial::Platform::Desktop);
}
void updateGameplayTutorial(bool active)
{
	if (!active || !physicsWorld.HasPlayerBody()) return;
	const glm::vec3 feet = physicsWorld.PlayerFeetPosition();
	if (!movementOriginSet) { movementOrigin = feet; movementOriginSet = true; }
	if (mainWindow && movementKeyPressed(mainWindow) &&
		glm::length(glm::vec2(feet.x - movementOrigin.x, feet.y - movementOrigin.y)) >= 1.5f)
		observeTutorial(game::tutorial::Event::Move);
	if (networkGame.IsClient() && playerHoldsObject()) observeTutorial(game::tutorial::Event::Grab);
}

// Contexto prestado a src/gameplay/interaction: el estado sigue siendo de src/app.
game::interaction::InteractionContext interactionBindings()
{
	const game::interaction::InteractionContext contexto{
		sceneObjects, slidingPuzzle.get(), chemicalPuzzle.get(), physicsScene, physicsWorld, networkGame, animatedObjects, networkDoors,
		currentInteractionTarget, throwChargeActive, throwChargeTime, showDebugPanels,
		[] { return fpsInputActive(); },
		[] { return sceneEditor.IsEnabled(); },
		[] { return openXrManager.IsSessionRunning(); },
		[](glm::vec3& origen, glm::vec3& direccion) { gazeOriginAndDirection(origen, direccion); },
		[] { return glfwGetTime(); },
		[](const char* evento, uint32_t id, net::PeerId peer, net::PeerId propietario,
			const glm::vec3& position, const glm::vec3& punto, const char* detalle)
			{ traceGrab(evento, id, peer, propietario, position, punto, detalle); },
		[]
		{
			if (!networkGame.IsClient()) {
				hiritiAnimator.DiscoverByInteraction();
				hiritiAnimator.MarkGrabbed();
			}
			triggerHirityDialogue("interaction.grab");
		},
		[](float carga) { if (!networkGame.IsClient()) hiritiAnimator.MarkThrownByPlayer(carga); triggerHirityDialogue("interaction.throw"); },
		[](game::tutorial::Event event)
		{
			observeTutorial(event);
			if (event == game::tutorial::Event::PuzzleKey) {
				runClock.MarkKey();
				triggerHirityDialogue("progress.key");
			}
			if (event == game::tutorial::Event::PuzzleMove && slidingPuzzle && slidingPuzzle->estaResuelto() && hiritiAnimator.IsDiscovered())
				triggerHirityDialogue("progress.puzzle_complete");
		},
		broomPuzzle.get(),
		[] { openCodeEntry(); },
		[](bool glassware) { playChemicalPuzzlePickup(glassware); }
	};
	return contexto;
}

bool playerHoldsObject()
{
	return game::interaction::PlayerHasGrab(interactionBindings());
}

InteractionTarget findCurrentInteractionTarget()
{
	return game::interaction::FindInteractionTarget(interactionBindings());
}

void updateCurrentInteractionTarget(bool permitido)
{
	game::interaction::UpdateInteractionTarget(interactionBindings(), permitido);
	if (!permitido || !fpsInputActive() || sceneEditor.IsEnabled() || openXrManager.IsSessionRunning() ||
		!hiritiAnimator.IsDiscovered() || showDebugPanels) return;
	if (currentInteractionTarget.accion == InteractionAction::Open && !tutorialState.Has(game::tutorial::Event::OpenDoor))
		triggerHirityDialogue("tutorial.door");
	else if (currentInteractionTarget.accion == InteractionAction::PickUp && currentInteractionTarget.indiceDinamico >= 0 &&
		currentInteractionTarget.indiceDinamico < static_cast<int>(sceneObjects.size()))
	{
		const auto& id = sceneObjects[currentInteractionTarget.indiceDinamico].id;
		if (id.rfind("obj_pieza", 0) == 0 && !tutorialState.Has(game::tutorial::Event::PuzzleMove))
			triggerHirityDialogue("tutorial.puzzle");
		else if (id != "obj_llave_puzle1" && !game::puzzle::IsBroomKey(id) && id.rfind("obj_pieza", 0) != 0 && !tutorialState.Has(game::tutorial::Event::Grab))
			triggerHirityDialogue("tutorial.grab");
	}
}

void handleInteractInput()
{
	if (desktopIntroActive()) { interactDesktopIntro(); return; }
	game::interaction::HandleInteractInput(interactionBindings());
}

void handleGamepadInteractInput()
{
	if (desktopIntroActive()) { interactDesktopIntro(); return; }
	game::interaction::HandleGamepadInteractInput(interactionBindings());
}

void startGamepadThrowCharge()
{
	if (desktopIntroActive()) return;
	game::interaction::StartThrowCharge(interactionBindings());
}

void updateHeldObject(bool puedeJugar)
{
	game::interaction::UpdatePlayerGrab(interactionBindings(), puedeJugar);
}

void cancelThrowChargeInput()
{
	game::interaction::CancelThrowCharge(interactionBindings());
}

void throwHeldObject()
{
	game::interaction::ThrowChargedObject(interactionBindings());
}

void updateThrowChargeInput(GLFWwindow* window, float delta, bool controllerHeld)
{
	game::interaction::UpdateThrowCharge(interactionBindings(), delta, [window, controllerHeld]
		{ return glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS || openXrManager.GatilloPulsado() || controllerHeld; });
	if (broomPuzzle && networkGame.IsClient()) {
		netgame::BroomPuzzleState state;
		if (networkGame.TakeBroomPuzzleState(state)) {
			const uint8_t flags = state.flags;
			broomPuzzle->aplicarEstadoReplicado(state.cleanPermille / 1000.0f,
				(flags & 0x01u) != 0, (flags & 0x04u) != 0, state.failedAttempts,
				(flags & 0x08u) != 0, (flags & 0x10u) != 0);
		}
	} else if (broomPuzzle) {
		broomPuzzle->observarEscoba();
		if (networkGame.IsHosting() && networkGame.DynamicOwner(netgame::HashId("obj_escoba")) != netgame::kSinDueno)
			broomPuzzle->marcarEscobaCogida();
		if (networkGame.IsHosting() && broomPuzzle->llaveDisponible() &&
			networkGame.DynamicOwner(netgame::HashId(broomPuzzle->keyObjectIndex() >= 0
				? sceneObjects[static_cast<std::size_t>(broomPuzzle->keyObjectIndex())].id : std::string{})) != netgame::kSinDueno)
			broomPuzzle->recogerLlave(broomPuzzle->keyObjectIndex());
	}
	if (game::interaction::UpdateBroomCleaning(interactionBindings(), delta)) {
		// La mancha acaba de quedar limpia: el codigo ya se lee. Hirity (si ya ha sido descubierto) dice donde usarlo.
		if (broomPuzzle && broomPuzzle->hayDispositivo() && hiritiAnimator.IsDiscovered()) {
			triggerHirityDialogue("puzzle3.code_found", true);
		}
	}
	if (broomPuzzle && networkGame.IsHosting()) {
		std::vector<netgame::NetworkGame::BroomPuzzleCodeRequest> requests;
		networkGame.TakeBroomPuzzleCodeRequests(requests);
		for (const auto& request : requests) {
			if (!broomPuzzle->dispositivoAbierto() || broomPuzzle->codigoResuelto()) continue;
			net::PoseEntry peerPose;
			glm::vec3 devicePosition(0.0f);
			if (!networkGame.PoseOfPeer(request.peer, peerPose) || !broomPuzzle->posicionDispositivo(devicePosition) ||
				glm::distance(netgame::PositionOfPose(peerPose.head), devicePosition) > 3.0f) continue;
			broomPuzzle->cerradura().Clear();
			for (char digit : request.code) broomPuzzle->cerradura().Press(digit);
			const auto result = broomPuzzle->cerradura().Submit();
			if (result == game::puzzle3::CodeLock::Result::Correct) {
				if (hiritiAnimator.IsDiscovered()) triggerHirityDialogue("puzzle3.solved", true);
			}
		}
		const auto& lock = broomPuzzle->cerradura();
		netgame::BroomPuzzleState state;
		state.cleanPermille = static_cast<uint16_t>(std::lround(broomPuzzle->progresoLimpieza() * 1000.0f));
		state.flags = (broomPuzzle->escobaCogida() ? 0x01u : 0u) |
			(broomPuzzle->manchaLimpia() ? 0x02u : 0u) | (lock.Solved() ? 0x04u : 0u) |
			(broomPuzzle->llaveDisponible() ? 0x08u : 0u) | (broomPuzzle->llaveRecogida() ? 0x10u : 0u);
		state.failedAttempts = static_cast<uint8_t>(std::clamp(lock.Failures(), 0, 255));
		networkGame.PublishBroomPuzzleState(state);
	}
}

void openCodeEntry()
{
	if (!broomPuzzle || !broomPuzzle->dispositivoAbierto()) return;
	codeEntryOpen = true;
	codeEntryMessage.clear();
	broomPuzzle->cerradura().Clear();
	cancelThrowChargeInput();
}

void closeCodeEntry()
{
	codeEntryOpen = false;
	codeEntryMessage.clear();
	if (broomPuzzle) broomPuzzle->cerradura().Clear();
}

void codeEntryPress(char digit)
{
	if (!codeEntryOpen || !broomPuzzle) return;
	if (broomPuzzle->cerradura().Press(digit)) codeEntryMessage.clear();
}

void codeEntryBackspace()
{
	if (!codeEntryOpen || !broomPuzzle) return;
	broomPuzzle->cerradura().Backspace();
	codeEntryMessage.clear();
}

void codeEntrySubmit()
{
	if (!codeEntryOpen || !broomPuzzle) return;
	if (networkGame.IsClient()) {
		if (networkGame.RequestBroomPuzzleCode(broomPuzzle->cerradura().Entry())) {
			codeEntryOpen = false;
			codeEntryMessage = "Codigo enviado al anfitrion";
		} else codeEntryMessage = "No se pudo enviar al anfitrion";
		return;
	}
	switch (broomPuzzle->cerradura().Submit()) {
	case game::puzzle3::CodeLock::Result::Incomplete:
		codeEntryMessage = "Faltan digitos";
		break;
	case game::puzzle3::CodeLock::Result::Wrong:
		codeEntryMessage = "Codigo incorrecto";
		break;
	case game::puzzle3::CodeLock::Result::Correct:
		codeEntryOpen = false;
		codeEntryMessage.clear();
		if (hiritiAnimator.IsDiscovered()) triggerHirityDialogue("puzzle3.solved", true);
		break;
	}
}

bool puzzle3DeviceMarkerTarget(glm::vec3& out)
{
	if (!broomPuzzle || codeEntryOpen ||
		!broomPuzzle->dispositivoAbierto()) return false;
	return broomPuzzle->posicionDispositivo(out);
}
