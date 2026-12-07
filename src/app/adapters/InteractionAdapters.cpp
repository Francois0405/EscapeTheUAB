#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/app/adapters/GrabTrace.h"

namespace
{
	game::tutorial::State tutorialState;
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

void resetGameplayTutorial() { tutorialState.Reset(); movementOriginSet = false; subtitleManager.ResetDialoguePrefix("tutorial."); subtitleManager.ResetDialoguePrefix("progress."); }
void finishGameplayRun()
{
	if (!runClock.Running()) return;
	runClock.Finish();
	audioManager.stopSound("sanity_heartbeat");
	triggerHirityDialogue("progress.escape");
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
		sceneObjects, slidingPuzzle.get(), physicsScene, physicsWorld, networkGame, animatedObjects, networkDoors,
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
		}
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
		else if (id != "obj_llave_puzle1" && id.rfind("obj_pieza", 0) != 0 && !tutorialState.Has(game::tutorial::Event::Grab))
			triggerHirityDialogue("tutorial.grab");
	}
}

void beginThrowCharge()
{
	game::interaction::StartThrowCharge(interactionBindings());
}

void performInteraction()
{
	if (desktopIntroActive()) { interactDesktopIntro(); return; }
	game::interaction::Interact(interactionBindings());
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
