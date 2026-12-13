#pragma once

#include "src/app/AppIncludes.h"

const game::hiriti::HiritiContext& hiritiBindings();
void playHiritiSoundCue(const std::string& ruta, float volumenBase = 1.0f);
void updateHiritiBehaviour(bool puedeDescubrir, bool puedeProcesarColisiones, float delta);
void updateAmbientSound(bool activo, float delta);
bool triggerHirityDialogue(const std::string& id, bool force = false);
void updateHiritiNetwork();
bool& hirityAmbientEnabled();
float& hirityVoiceVolume();
int consumeHirityAnomalyEvents();
// New run: Hirity is undiscovered again, no pending faces/behaviour, no leftover infection events.
void resetHirityForNewRun();
float& hirityAmbientInterval();
