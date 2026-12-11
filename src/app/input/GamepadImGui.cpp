#include "src/app/input/GamepadImGui.h"
#include "src/app/input/GamepadInput.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>

namespace app::input {
namespace {
	void Feed(ImGuiIO& io, ImGuiKey key, bool down) { io.AddKeyEvent(key, down); }
	void FeedAnalog(ImGuiIO& io, ImGuiKey key, float value) {
		const float v = std::clamp(value, 0.0f, 1.0f);
		io.AddKeyAnalogEvent(key, v > 0.5f, v);
	}
}

void FeedImGuiGamepad(bool uiActive, bool imguiNavigation) {
	ImGuiIO& io = ImGui::GetIO();
	const UiPadState& pad = CurrentUiPadState();
	const bool active = uiActive && pad.connected;
	Feed(io, ImGuiKey_GamepadDpadUp, active && pad.dpadUp);
	Feed(io, ImGuiKey_GamepadDpadDown, active && pad.dpadDown);
	Feed(io, ImGuiKey_GamepadDpadLeft, active && pad.dpadLeft);
	Feed(io, ImGuiKey_GamepadDpadRight, active && pad.dpadRight);
	FeedAnalog(io, ImGuiKey_GamepadLStickUp, active ? -pad.stickY : 0.0f);
	FeedAnalog(io, ImGuiKey_GamepadLStickDown, active ? pad.stickY : 0.0f);
	FeedAnalog(io, ImGuiKey_GamepadLStickLeft, active ? -pad.stickX : 0.0f);
	FeedAnalog(io, ImGuiKey_GamepadLStickRight, active ? pad.stickX : 0.0f);
	Feed(io, ImGuiKey_GamepadFaceDown, active && pad.confirm);
	Feed(io, ImGuiKey_GamepadFaceRight, active && pad.back);
	// ImGui's own navigation is enabled only for screens built from plain ImGui widgets (run result, multiplayer
	// form). The cinematic menu keeps a single row selection instead, so the two never fight for focus.
	if (active && imguiNavigation) {
		io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
		io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
	} else {
		io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
		io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
	}
}

bool MenuUpPressed() {
	return ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp) ||
		ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp);
}
bool MenuDownPressed() {
	return ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown) ||
		ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown);
}
bool MenuLeftPressed() {
	return ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft) ||
		ImGui::IsKeyPressed(ImGuiKey_GamepadLStickLeft);
}
bool MenuRightPressed() {
	return ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight) ||
		ImGui::IsKeyPressed(ImGuiKey_GamepadLStickRight);
}
bool MenuConfirmPressed() {
	return ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
		ImGui::IsKeyPressed(ImGuiKey_Space, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false);
}
bool MenuBackPressed() { return ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false); }
}
