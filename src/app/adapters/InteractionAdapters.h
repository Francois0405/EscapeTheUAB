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
// DualShock 4: Square interacts or drops; R2 charges a throw of the held object.
void handleGamepadInteractInput();
void startGamepadThrowCharge();
void updateHeldObject(bool puedeJugar);
void cancelThrowChargeInput();
void throwHeldObject();
void updateThrowChargeInput(GLFWwindow* window, float delta, bool controllerHeld = false);
void updateGameplayTutorial(bool active);
const char* gameplayTutorialPrompt();
bool gameplayTutorialComplete();
game::objectives::Snapshot gameplayObjectives();
// Puzle 3: teclado numerico del dispositivo. Solo existe sin red (no hay sincronizacion multijugador del puzle).
void openCodeEntry();
void closeCodeEntry();
void codeEntryPress(char digit);
void codeEntryBackspace();
void codeEntrySubmit();
// Centro del dispositivo si hay que senalarlo (codigo legible y sin resolver), para el marcador del HUD.
bool puzzle3DeviceMarkerTarget(glm::vec3& out);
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
// True while the door still needs its key (navigation never routes through it).
bool gameplayDoorLocked(std::string_view doorId);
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
