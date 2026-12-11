#include "src/app/input/GamepadImGui.h"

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

void FeedImGuiGamepad(const UiPadState& pad, bool uiActive, bool imguiNavigation) {
	ImGuiIO& io = ImGui::GetIO();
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
	// NavEnableGamepad only for screens built from plain ImGui widgets. HasGamepad must NOT be cleared while a pad
	// is connected: ImGui would wipe the key state above before any widget could read it.
	if (pad.connected) io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
	else io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
	if (active && imguiNavigation) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
	else io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
}
}
