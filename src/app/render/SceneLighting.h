#pragma once

#include "src/app/AppIncludes.h"

void updateSceneLights();
void updatePhongOccluders(bool useFlashlightFallback);
void drawAmbientDust(int budget, float timeSeconds);
void releaseAmbientDust();
