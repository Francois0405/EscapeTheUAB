#include "src/app/AppIncludes.h"
#include "src/app/GameplayRun.h"
#include "src/gameplay/interaction/InventoryPanelRules.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/app/render/RetroCapture.h"
#include "src/app/input/CursorCapture.h"
#include "src/app/adapters/GrabTrace.h"
#include "src/rendering/NightApparition.h"
#include <filesystem>
#include <utility>

namespace
{
	game::tutorial::State tutorialState;
	game::inventory::KeyInventory keyInventory;
	game::feedback::MessageBoard feedbackBoard;
	std::optional<glm::vec3> doorHitPoint;
	bool inventoryPageShown = false;
	unsigned int doorUnlockPlayback = 0;
	std::uint64_t objectivesGeneration = 0;
	std::string restartError;
	glm::vec2 defeatStartLook(0.0f), defeatTargetLook(0.0f);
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

// A new or restarted run forgets pending messages and closes the Tab panel.
void resetGameplayFeedback()
{
	feedbackBoard.Clear();
	if (questPanelOpen) setInventoryPanelOpen(false);
}

void resetGameplayInventory()
{
	keyInventory.Reset();
	doorUnlockPlayback = 0;
	resetGameplayFeedback();
}

const game::feedback::MessageBoard& gameplayFeedback() { return feedbackBoard; }

void updateGameplayFeedback(float delta, bool playing)
{
	// Always drain the queue so a paused frame never replays old events; show them only while playing.
	while (const auto event = keyInventory.PopEvent())
	{
		const bool door = event->type != game::inventory::EventType::KeyCollected;
		if (playing) feedbackBoard.Announce(*event, door && doorHitPoint ? &*doorHitPoint : nullptr);
		if (door) doorHitPoint.reset();
	}
	if (playing) feedbackBoard.Advance(std::min(delta, 0.1f));
}

namespace
{
	game::interaction::PanelSituation inventoryPanelSituation(bool textInput)
	{
		game::interaction::PanelSituation situation;
		situation.playing = currentGameState == GAME_STATE_PLAYING;
		situation.inputActive = fpsInputActive();
		situation.editor = sceneEditor.IsEnabled();
		situation.xrSession = openXrManager.IsSessionRunning();
		situation.online = networkGame.IsOnline() || networkGame.IsActive();
		situation.stereoPreview = stereoTestMode;
		situation.introCinematic = desktopIntroActive();
		situation.textInput = textInput;
		return situation;
	}
}

bool inventoryPanelAllowed(bool textInput)
{
	return game::interaction::CanOpenInventoryPanel(inventoryPanelSituation(textInput));
}

void setInventoryPanelOpen(bool open)
{
	if (questPanelOpen == open) return;
	questPanelOpen = open;
	inventoryPageShown = false;   // always opens on the missions page
	// Hand the look control back without a jump from the mouse movement made while the panel was open.
	fpsHasPreviousPosition = false;
	mouseDeltaX = mouseDeltaY = 0.0;
	if (open) cancelThrowChargeInput();
}

bool inventoryPanelShowsInventory() { return questPanelOpen && inventoryPageShown; }
void toggleInventoryPage() { if (questPanelOpen) inventoryPageShown = !inventoryPageShown; }

void updateInventoryPanel()
{
	if (questPanelOpen && game::interaction::MustCloseInventoryPanel(inventoryPanelSituation(false)))
		setInventoryPanelOpen(false);
}

void bypassGameplayDoorLock() { keyInventory.BypassLock(); }

std::span<const std::string_view> gameplayInventoryItems() { return keyInventory.Items(); }
std::optional<game::inventory::Event> popGameplayInventoryEvent() { return keyInventory.PopEvent(); }
unsigned int takeGameplayDoorUnlockPlayback() { return std::exchange(doorUnlockPlayback, 0); }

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
	if (!app::ReloadGameplayWorld(physicsWorld, keyInventory,
		[&path] { return loadAndApplyScene(path); }, spawnPhysicsPlayer)) {
		restartError = "No se pudo recargar la escena. Revisa el registro y vuelve a intentarlo.";
		return false;
	}
	audioManager.stopAllOneShots();
	subtitleManager.ResetDialogue();
	subtitleManager.Clear();
	resetDesktopIntro();
	doorUnlockPlayback = 0;
	resetGameplayFeedback();
	demoDoorPlayback = {};
	demoDoorAngle = 0.0f;
	currentInteractionTarget = {};
	restartError.clear();
	return true;
}
game::objectives::Snapshot gameplayObjectives()
{
    game::objectives::Snapshot s;
    s.enabled = !networkGame.IsActive() && !networkGame.IsOnline();
    s.cinematic = desktopIntroCameraControlled();
    s.phoneCollected = desktopIntroPhoneCollected();
    s.phoneRequired = desktopIntroPhoneOnDesk() || s.phoneCollected;
    s.moved = tutorialState.Has(game::tutorial::Event::Move);
    s.doorOpened = tutorialState.Has(game::tutorial::Event::OpenDoor);
    s.puzzleAvailable = slidingPuzzle && slidingPuzzle->keyObjectIndex() >= 0;
    s.puzzleSolved = s.puzzleAvailable && slidingPuzzle->estaResuelto();
    s.keyCollected = s.puzzleAvailable && slidingPuzzle->llaveRecogida();
    s.escaped = runClock.Result() == game::run::Outcome::Escaped && !runClock.IsPreview();
    s.generation = objectivesGeneration;
    // Do not impose the classroom objectives on arbitrary editor/custom scenes.
    s.enabled = s.enabled && (s.phoneRequired || s.puzzleAvailable);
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
	const bool replica = networkGame.IsOnline() && networkGame.IsClient();
	const game::interaction::InteractionContext contexto{
		sceneObjects, replica ? nullptr : slidingPuzzle.get(), chemicalPuzzle.get(), physicsScene, physicsWorld, networkGame, animatedObjects, networkDoors,
		currentInteractionTarget, throwChargeActive, throwChargeTime, showDebugPanels,
		[] { return fpsControlActive(); },
		[] { return sceneEditor.IsEnabled(); },
		[] { return openXrManager.IsSessionRunning(); },
		[](glm::vec3& origen, glm::vec3& direccion) { gazeOriginAndDirection(origen, direccion); },
		[] { return glfwGetTime(); },
		[](const char* evento, uint32_t id, net::PeerId peer, net::PeerId propietario,
			const glm::vec3& position, const glm::vec3& punto, const char* detalle)
			{ traceGrab(evento, id, peer, propietario, position, punto, detalle); },
		[]
		{
			hiritiAnimator.DiscoverByInteraction();
			hiritiAnimator.MarkGrabbed();
			triggerHirityDialogue("interaction.grab");
		},
		[](float carga) { hiritiAnimator.MarkThrownByPlayer(carga); triggerHirityDialogue("interaction.throw"); },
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
		&keyInventory,
		[](game::inventory::EventType event)
		{
			if (event == game::inventory::EventType::DoorDenied)
				audioManager.playOneShot("assets/audio/sfx/door_locked.wav", audioManager.editorSettings().effects);
			else if (event == game::inventory::EventType::DoorUnlocked)
				doorUnlockPlayback = audioManager.playOneShot("assets/audio/sfx/door_unlock.wav", audioManager.editorSettings().effects);
		},
		[](const glm::vec3& hit) { doorHitPoint = hit; }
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
	if (!permitido || !fpsControlActive() || sceneEditor.IsEnabled() || openXrManager.IsSessionRunning() ||
		!hiritiAnimator.IsDiscovered() || showDebugPanels) return;
	if (currentInteractionTarget.accion == InteractionAction::Open && !tutorialState.Has(game::tutorial::Event::OpenDoor))
		triggerHirityDialogue("tutorial.door");
	else if (currentInteractionTarget.accion == InteractionAction::PickUp && currentInteractionTarget.indiceDinamico >= 0 &&
		currentInteractionTarget.indiceDinamico < static_cast<int>(sceneObjects.size()))
	{
		const auto& id = sceneObjects[currentInteractionTarget.indiceDinamico].id;
		if (id.rfind("obj_pieza", 0) == 0 && !tutorialState.Has(game::tutorial::Event::PuzzleMove))
			triggerHirityDialogue("tutorial.puzzle");
		else if (id != "obj_llave_puzle1" && id.rfind("obj_pieza", 0) != 0 && !tutorialState.Has(game::tutorial::Event::Grab))
			triggerHirityDialogue("tutorial.grab");
	}
}

void handleInteractInput()
{
	if (desktopIntroActive()) { interactDesktopIntro(); return; }
	game::interaction::HandleInteractInput(interactionBindings());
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

void updateThrowChargeInput(GLFWwindow* window, float delta)
{
	game::interaction::UpdateThrowCharge(interactionBindings(), delta, [window]
		{ return glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS || openXrManager.GatilloPulsado(); });
}
