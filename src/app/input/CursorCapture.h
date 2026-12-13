#pragma once

#include "src/app/AppIncludes.h"

bool fpsModeActive();
void setCursorCapture(GLFWwindow* window, bool capturar);
void syncFpsCursor(GLFWwindow* window);
bool fpsInputActive();
// fpsInputActive() and the Tab panel closed: movement, look, interaction and throwing. Timers, sanity and
// audio keep following fpsInputActive() because the game does not pause behind the panel.
bool fpsControlActive();
