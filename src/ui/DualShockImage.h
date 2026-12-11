#pragma once

#include "imgui.h"

namespace ui {
struct DualShockImage {
	ImTextureID texture = 0;   // 0 when the asset is missing; the guide then draws a plain plate
	int width = 0, height = 0;
};
// Loads assets/ui/ds4_front.png on first use (needs a current OpenGL context). Never throws.
const DualShockImage& GetDualShockImage();
void ReleaseDualShockImage();
}
