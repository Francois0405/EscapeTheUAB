#pragma once

#include "src/app/AppIncludes.h"
#include "src/app/state/GameplayState.h"
#include "src/gameplay/interaction/DesktopObjectives.h"
#include "src/gameplay/interaction/FeedbackMessages.h"

game::interaction::InteractionContext interactionBindings();
bool playerHoldsObject();
InteractionTarget findCurrentInteractionTarget();
void updateCurrentInteractionTarget(bool permitido);
void handleInteractInput();
void updateHeldObject(bool puedeJugar);
void cancelThrowChargeInput();
void throwHeldObject();
void updateThrowChargeInput(GLFWwindow* window, float delta);
void updateGameplayTutorial(bool active);
const char* gameplayTutorialPrompt();
game::objectives::Snapshot gameplayObjectives();
void resetGameplayTutorial();
void resetGameplayInventory();
// Door/key messages and the Tab panel (inventory + missions). The board is advanced once per frame.
const game::feedback::MessageBoard& gameplayFeedback();
void updateGameplayFeedback(float delta, bool playing);
bool inventoryPanelAllowed(bool textInput);
void setInventoryPanelOpen(bool open);
void updateInventoryPanel();
// Windows too small for missions and inventory together show them as two pages; I switches (only when open).
bool inventoryPanelShowsInventory();
void toggleInventoryPage();
void bypassGameplayDoorLock();
std::span<const std::string_view> gameplayInventoryItems();
std::optional<game::inventory::Event> popGameplayInventoryEvent();
unsigned int takeGameplayDoorUnlockPlayback();
// End only from a validated final exit event; the exit/puzzle/lock controller owns validation.
void finishGameplayRun();
bool canUseGameplayResult();
void showGameplayOutcome();
void updateGameplayEnding(float delta);
void previewGameplayResult(bool escaped);
bool restartCompletedGameplayRun();
const std::string& gameplayRestartError();
