#pragma once

#include "src/app/AppIncludes.h"

void updateSceneLights();
void updateMenuStorm(bool active, double deltaSeconds);
float menuStormStrength();
void updatePhongOccluders(bool useFlashlightFallback);
void drawAmbientDust(int budget, float timeSeconds);
void releaseAmbientDust();
