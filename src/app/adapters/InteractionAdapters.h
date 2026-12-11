#pragma once

#include "src/app/AppIncludes.h"
#include "src/app/state/GameplayState.h"
#include "src/gameplay/interaction/DesktopObjectives.h"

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
// End only from a validated final exit event; the exit/puzzle/lock controller owns validation.
void finishGameplayRun();
bool canUseGameplayResult();
void showGameplayOutcome();
void updateGameplayEnding(float delta);
void previewGameplayResult(bool escaped);
bool restartCompletedGameplayRun();
const std::string& gameplayRestartError();
