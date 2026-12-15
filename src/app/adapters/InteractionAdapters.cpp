#include "src/app/AppIncludes.h"
#include "src/app/GameplayRun.h"
#include "src/gameplay/interaction/InventoryPanelRules.h"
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

void resetGameplayTutorial() { ++objectivesGeneration; tutorialState.Reset(); movementOriginSet = false; subtitleManager.ResetDialoguePrefix("tutorial."); subtitleManager.ResetDialoguePrefix("progress."); storyJournal.Reset(); openNote = -1; behindScare.Reset(); }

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

bool gameplayDoorLocked(std::string_view doorId) { return keyInventory.Access(doorId) != game::inventory::DoorAccess::Normal; }

std::span<const std::string_view> gameplayInventoryItems() { return keyInventory.Items(); }
std::optional<game::inventory::Event> popGameplayInventoryEvent() { return keyInventory.PopEvent(); }
unsigned int takeGameplayDoorUnlockPlayback() { return std::exchange(doorUnlockPlayback, 0); }

bool canUseGameplayResult()
{
	// Never end a shared session locally or discard unsaved editor work on retry.
	return currentGameState == GAME_STATE_PLAYING && (fpsModeActive() || networkGame.IsHosting()) &&
		(!networkGame.IsHosting() || networkGame.CurrentSessionPhase() == netgame::SessionPhase::Active) &&
		!sceneEditor.IsEnabled() &&
		(!sceneEditor.HasUnsavedChanges() || networkGame.IsHosting()) && sceneSerializer.IsLoaded() &&
		!networkGame.IsClient() && !openXrManager.IsSessionRunning() &&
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
	if (physicsScene && physicsScene->HasGrab()) physicsScene->ReleaseGrab();
	if (networkGame.IsHosting())
		networkGame.SetDynamicOwner(netgame::HashId("obj_water"), netgame::kSinDueno);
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
        const char* path = "assets/audio/hirity/dialogue/search/come_55.ogg";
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
	audioManager.resetMusicCursor();
	resetHirityForNewRun();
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
    const bool sharedSession = networkGame.IsActive();
    s.enabled = !networkGame.IsOnline();
    s.cinematic = desktopIntroCameraControlled();
    s.phoneCollected = desktopIntroPhoneCollected();
    s.phoneRequired = desktopIntroPhoneOnDesk() || s.phoneCollected;
    s.moved = tutorialState.Has(game::tutorial::Event::Move);
    s.doorOpened = tutorialState.Has(game::tutorial::Event::OpenDoor);
    s.puzzleAvailable = slidingPuzzle && slidingPuzzle->keyObjectIndex() >= 0;
    s.puzzleSolved = s.puzzleAvailable && slidingPuzzle->estaResuelto();
    if (s.puzzleAvailable) {
        s.hiddenPieces = slidingPuzzle->piezasEscondidas();
        s.foundPieces = slidingPuzzle->piezasEncontradas();
    }
    if (broomPuzzle && broomPuzzle->hayCajaFuerte()) {
        s.broomTaken = broomPuzzle->escobaCogida();
        s.stainCleaned = broomPuzzle->manchaLimpia();
        s.codeSolved = broomPuzzle->codigoResuelto();
		const int held = physicsScene && physicsScene->HasGrab() ? physicsScene->GrabbedObject() : -1;
		s.waterHeld = (held >= 0 && held < static_cast<int>(sceneObjects.size()) &&
			sceneObjects[static_cast<std::size_t>(held)].id == "obj_water") ||
			(networkGame.IsActive() && networkGame.DynamicOwner(netgame::HashId("obj_water")) != netgame::kSinDueno) ||
			broomPuzzle->vasoGuardado();
        // No se anuncia el puzle hasta que el jugador ha salido del arranque (abierto una puerta) o ya ha cogido la escoba.
        s.broomAvailable = sharedSession || s.doorOpened || s.broomTaken || s.stainCleaned;
        if (sharedSession) { s.moved = true; s.doorOpened = true; }
    }
    s.keyCollected = s.puzzleAvailable && slidingPuzzle->llaveRecogida();
    // Same rule as the door lock (KeyInventory::SyncKeycard): with a keycard reward, the broom waits for the card.
    if (chemicalPuzzle && chemicalPuzzle->usaValidacionEnTelevision()) {
        s.keycardCollected = chemicalPuzzle->tarjetaVerdeRecogida();
        s.chemistrySolved = s.keycardCollected ||
            chemicalPuzzle->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto;
        s.chemistryAvailable = !s.puzzleAvailable || s.keyCollected || s.chemistrySolved;
        if (broomPuzzle && broomPuzzle->hayCajaFuerte())
            s.broomAvailable = s.keycardCollected || s.broomTaken || s.stainCleaned;
    }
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
		if (tutorialState.Has(game::tutorial::Event::Move)) {
			if (!slidingPuzzle->todasLasPiezasEncontradas())
				return slidingPuzzle->piezasEncontradas() > 0 ? "OBJETIVO: Encuentra la otra pieza escondida (1/2)"
					: "OBJETIVO: Encuentra las 2 piezas escondidas del puzle (0/2)";
			return "OBJETIVO: Completa el puzle de la mesa del profesor";
		}
	}
	return tutorialState.Prompt(game::tutorial::Platform::Desktop);
}
bool gameplayTutorialComplete()
{
	return tutorialState.Prompt(game::tutorial::Platform::Desktop) == nullptr;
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
		&keyInventory,
		[](game::inventory::EventType event)
		{
			if (event == game::inventory::EventType::DoorDenied || event == game::inventory::EventType::CardDenied)
				audioManager.playOneShot("assets/audio/sfx/door_locked.wav", audioManager.editorSettings().effects);
			else if (event == game::inventory::EventType::DoorUnlocked)
				doorUnlockPlayback = audioManager.playOneShot("assets/audio/sfx/door_unlock.wav", audioManager.editorSettings().effects);
		},
		[](const glm::vec3& hit) { doorHitPoint = hit; },
		[](bool glassware) { playChemicalPuzzlePickup(glassware); },
		[](int note)
		{
			openNote = note;
			cancelThrowChargeInput();
			if (storyJournal.Add(note))
				plaqueQueue.Push({game::plaques::Kind::Note, game::story::kNotes[static_cast<std::size_t>(note)].title});
		},
		[] { finishGameplayRun(); }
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
		// La frase del puzle es para el tablero: una pieza escondida no la gasta.
		if (game::puzzle::IsHiddenPiece(id)) return;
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
				(flags & 0x08u) != 0, (flags & 0x10u) != 0, (flags & 0x20u) != 0);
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
		if (broomPuzzle && broomPuzzle->hayCajaFuerte() && hiritiAnimator.IsDiscovered()) {
			triggerHirityDialogue("puzzle3.code_found", true);
		}
	}
	// V7.5: el vaso de agua pasa a objeto de mision en cuanto alguien lo coge (host/local); todos lo ven replicado.
	if (broomPuzzle) {
		static bool waterStoredAnnounced = false;
		game::interaction::UpdateWaterStorage(interactionBindings());
		if (broomPuzzle->vasoGuardado() && !waterStoredAnnounced)
			plaqueQueue.Push({game::plaques::Kind::Completed, "Vaso de agua obtenido"});
		waterStoredAnnounced = broomPuzzle->vasoGuardado();
	}
	// V7.5: el codigo del puzle se anota en el diario cuando la mancha esta limpia (tambien para quien se une tarde:
	// el estado limpio llega replicado). Nunca antes y sin duplicar la constante del puzle.
	if (broomPuzzle && broomPuzzle->manchaLimpia() && storyJournal.Add(game::story::kCodeNote))
		plaqueQueue.Push({game::plaques::Kind::Note, game::story::kNotes[game::story::kCodeNote].title});
	if (broomPuzzle && networkGame.IsHosting()) {
		std::vector<netgame::NetworkGame::BroomPuzzleCodeRequest> requests;
		networkGame.TakeBroomPuzzleCodeRequests(requests);
		for (const auto& request : requests) {
			if (!broomPuzzle->cajaFuerteAbierta() || broomPuzzle->codigoResuelto()) continue;
			net::PoseEntry peerPose;
			glm::vec3 safePosition(0.0f);
			if (!networkGame.PoseOfPeer(request.peer, peerPose) || !broomPuzzle->posicionCajaFuerte(safePosition) ||
				glm::distance(netgame::PositionOfPose(peerPose.head), safePosition) > 3.0f) continue;
			broomPuzzle->cerradura().Clear();
			for (char digit : request.code) broomPuzzle->cerradura().Press(digit);
			const auto result = broomPuzzle->cerradura().Submit();
			if (result == game::puzzle3::CodeLock::Result::Correct) {
				if (!broomPuzzle->actualizarCajaFuerte()) {
					broomPuzzle->cerradura().ApplyAuthoritativeResult(false, broomPuzzle->cerradura().Failures());
					std::cerr << "No se pudo abrir la caja fuerte del puzle 3\n";
					continue;
				}
				if (hiritiAnimator.IsDiscovered()) triggerHirityDialogue("puzzle3.solved", true);
			}
		}
		const auto& lock = broomPuzzle->cerradura();
		netgame::BroomPuzzleState state;
		state.cleanPermille = static_cast<uint16_t>(std::lround(broomPuzzle->progresoLimpieza() * 1000.0f));
		state.flags = (broomPuzzle->escobaCogida() ? 0x01u : 0u) |
			(broomPuzzle->manchaLimpia() ? 0x02u : 0u) | (lock.Solved() ? 0x04u : 0u) |
			(broomPuzzle->llaveDisponible() ? 0x08u : 0u) | (broomPuzzle->llaveRecogida() ? 0x10u : 0u) |
			(broomPuzzle->vasoGuardado() ? 0x20u : 0u);
		state.failedAttempts = static_cast<uint8_t>(std::clamp(lock.Failures(), 0, 255));
		networkGame.PublishBroomPuzzleState(state);
	}
	if (chemicalPuzzle && networkGame.IsClient()) {
		netgame::ChemicalPuzzleState state;
		if (networkGame.TakeChemicalPuzzleState(state)) {
			ChemicalPuzzleObj::State local;
			for (std::size_t i = 0; i < state.doses.size(); ++i) local.actuales[i] = state.doses[i];
			local.resultado = state.result == 1 ? ChemicalPuzzleObj::ResultadoValidacion::Correcto :
				state.result == 2 ? ChemicalPuzzleObj::ResultadoValidacion::Incorrecto : ChemicalPuzzleObj::ResultadoValidacion::Ninguno;
			local.tarjetaDisponible = (state.flags & 0x01u) != 0;
			local.tarjetaRecogida = (state.flags & 0x02u) != 0;
			if (!chemicalPuzzle->aplicarEstado(local))
				std::cerr << "Chemical puzzle snapshot rejected: local scene or reward physics state is incompatible\n";
		}
	}
	if (chemicalPuzzle && networkGame.IsHosting()) {
		const auto findObject = [](const std::string& id) {
			for (std::size_t i = 0; i < sceneObjects.size(); ++i) if (sceneObjects[i].id == id) return static_cast<int>(i);
			return -1;
		};
		const int vesselIndex = findObject("obj_Glassware");
		const auto inRange = [&](net::PeerId peer, int targetIndex) {
			net::PoseEntry pose;
			if (targetIndex < 0 || targetIndex >= static_cast<int>(sceneObjects.size()) || !networkGame.PoseOfPeer(peer, pose)) return false;
			glm::vec3 targetPosition = sceneObjects[static_cast<std::size_t>(targetIndex)].position;
			if (physicsScene) physicsScene->DynamicObjectPosition(targetIndex, targetPosition);
			return glm::distance(netgame::PositionOfPose(pose.head), targetPosition) <= 3.0f;
		};
		std::vector<netgame::NetworkGame::ChemicalPuzzleActionRequest> requests;
		networkGame.TakeChemicalPuzzleActionRequests(requests);
		for (const auto& request : requests) {
			const auto currentState = chemicalPuzzle->estado();
			if (currentState.resultado == ChemicalPuzzleObj::ResultadoValidacion::Correcto && request.action != 3) continue;
			if (!runClock.Running() || currentGameState != GAME_STATE_PLAYING || sceneEditor.IsEnabled()) continue;
			bool applied = false;
			if (request.action == 1 && request.ingredient < ChemicalPuzzle::NUM_QUIMICOS) {
				SceneObject* bottle = chemicalPuzzle->objetoFrasco(request.ingredient);
				if (vesselIndex < 0 || !inRange(request.peer, vesselIndex) || !bottle ||
					networkGame.DynamicOwner(netgame::HashId(bottle->id)) != request.peer) continue;
				applied = chemicalPuzzle->verterQuimico(request.ingredient);
			} else if (request.action == 2) {
				const int validationTarget = chemicalPuzzle->usaValidacionEnTelevision()
					? findObject("obj_televisionVintage") : vesselIndex;
				if (!inRange(request.peer, validationTarget)) continue;
				if (chemicalPuzzle->usaValidacionEnTelevision() &&
					networkGame.DynamicOwner(netgame::HashId("obj_Glassware")) != request.peer) continue;
				applied = chemicalPuzzle->validarMezcla();
			} else if (request.action == 3) {
				const int keyIndex = findObject("obj_keycard");
				if (!inRange(request.peer, keyIndex)) continue;
				const bool wasCollected = chemicalPuzzle->tarjetaVerdeRecogida();
				applied = chemicalPuzzle->tarjetaVerdeRecogida() ||
					(keyIndex >= 0 && chemicalPuzzle->recogerTarjetaVerde(keyIndex));
				if (applied && !wasCollected && chemicalPuzzle->tarjetaVerdeRecogida())
					observeTutorial(game::tutorial::Event::PuzzleKey);
			}
			if (!applied) continue;
		}
		const auto local = chemicalPuzzle->estado();
		netgame::ChemicalPuzzleState state;
		for (std::size_t i = 0; i < state.doses.size(); ++i)
			state.doses[i] = static_cast<uint16_t>(std::clamp(local.actuales[i], 0, 1000));
		state.result = local.resultado == ChemicalPuzzleObj::ResultadoValidacion::Correcto ? 1 :
			local.resultado == ChemicalPuzzleObj::ResultadoValidacion::Incorrecto ? 2 : 0;
		state.flags = (local.tarjetaDisponible ? 0x01u : 0u) | (local.tarjetaRecogida ? 0x02u : 0u);
		networkGame.PublishChemicalPuzzleState(state);
	}
}

void openCodeEntry()
{
	if (!broomPuzzle || !broomPuzzle->cajaFuerteAbierta()) return;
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
		if (!broomPuzzle->actualizarCajaFuerte()) {
			broomPuzzle->cerradura().ApplyAuthoritativeResult(false, broomPuzzle->cerradura().Failures());
			codeEntryMessage = "No se pudo abrir la caja fuerte";
			break;
		}
		codeEntryOpen = false;
		codeEntryMessage.clear();
		if (hiritiAnimator.IsDiscovered()) triggerHirityDialogue("puzzle3.solved", true);
		break;
	}
}
