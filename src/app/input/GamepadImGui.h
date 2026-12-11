#pragma once

#include "src/app/input/UiPadState.h"

namespace app::input {
// Feeds the selected pad into ImGui's gamepad keys (D-pad, left stick, Cross, Circle). Used by the plain-ImGui
// screens (run result, multiplayer form) that rely on ImGui's own navigation; the cinematic menu reads the pad
// through ui::nav instead. Call once per frame after the backend NewFrame and before ImGui::NewFrame.
//
// ImGui (UpdateKeyboardInputs) zeroes every ImGuiKey_Gamepad* key while ImGuiBackendFlags_HasGamepad is unset, so
// that flag must stay set as long as a pad is connected; only NavEnableGamepad is switched per screen.
void FeedImGuiGamepad(const UiPadState& pad, bool uiActive, bool imguiNavigation = false);
}
