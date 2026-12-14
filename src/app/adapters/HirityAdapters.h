#pragma once

#include "src/app/AppIncludes.h"
#include "src/gameplay/hirity/HorrorSequence.h"

const game::hiriti::HiritiContext& hiritiBindings();
void playHiritiSoundCue(const std::string& ruta, float volumenBase = 1.0f);
void updateHiritiBehaviour(bool puedeDescubrir, bool puedeProcesarColisiones, float delta);
void updateAmbientSound(bool activo, float delta);
bool triggerHirityDialogue(const std::string& id, bool force = false);
// Plays `id` once the line now playing ends (at once when nothing is playing).
bool triggerHirityDialogueAfterCurrent(const std::string& id);
void cancelQueuedHirityDialogue();
void updateHiritiNetwork();
bool& hirityAmbientEnabled();
float& hirityVoiceVolume();
int consumeHirityAnomalyEvents();
// New run: Hirity is undiscovered again, no pending faces/behaviour, no leftover infection events.
void resetHirityForNewRun();
float& hirityAmbientInterval();
// Hirity horror sequence (audios 41-43). Effects are neutral outside active desktop play (pause, menus, editor,
// finished run), so every effect is restored without any extra bookkeeping.
game::hiriti::HorrorEffects hirityHorrorEffects();
float hirityHorrorFovDegrees();
// Visual-only look offset (toward Hirity + shake) added to the sanity shake; never touches opvN/n or physics.
glm::dvec3 hirityHorrorLookOffset();
bool hirityHorrorActive();
unsigned int takeHirityBehindWarning();
