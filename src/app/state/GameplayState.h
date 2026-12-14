#pragma once

// Gameplay state shared by the application glue. Defined in src/app/AppState.cpp.
#include "src/app/AppIncludes.h" // types: each slice compiles on its own
#include "src/audio/AudioManager.h"
#include "src/audio/SubtitleManager.h"
#include "src/gameplay/hirity/BehindScare.h"
#include "src/gameplay/interaction/Plaques.h"
#include "src/gameplay/story/Notes.h"
#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/gameplay/run/RunClock.h"
#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/legacy_vgi/constants.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using game::interaction::InteractionAction;
using game::interaction::InteractionTarget;

inline constexpr float kMaxThrowChargeDuration = game::interaction::kMaxThrowChargeSeconds;

extern game::run::Clock runClock;
extern AudioManager audioManager;
extern subtitles::Manager subtitleManager;
extern game::HiritiAnimator hiritiAnimator;
extern bool hiritiFollowPlayerEnabled;
extern float hiritiFollowStopDistance;
extern float hiritiFollowMaxSpeed;
extern bool throwChargeActive;
// Tab panel (inventory + missions and sanity). The world keeps running; only the player controls are held.
extern bool questPanelOpen;
// Teclado numerico del dispositivo del puzle 3 (mientras esta abierto el juego no recibe entrada).
extern bool codeEntryOpen;
extern game::hiriti::BehindScare behindScare;   // «No mires detrás de ti», this player only
extern int openNote;                          // paper on screen, -1 = none
extern game::story::Journal storyJournal;     // papers this player has found
extern game::plaques::Queue plaqueQueue;      // mission plaques
extern std::string codeEntryMessage;
extern float throwChargeTime;
extern InteractionTarget currentInteractionTarget;
