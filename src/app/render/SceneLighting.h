#pragma once

#include "src/app/AppIncludes.h"
#include <cstddef>

void updateSceneLights();
void updateMenuStorm(bool active, double deltaSeconds);
float menuStormStrength();
void updatePhongOccluders(bool useFlashlightFallback);
void updateBakedLightVisibility(std::size_t staticOccluderSignature);
void drawAmbientDust(int budget, float timeSeconds);
void releaseAmbientDust();
