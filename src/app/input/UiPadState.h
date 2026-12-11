#pragma once

namespace app::input {
// Raw, never masked state of the selected pad for menus (the gameplay view masks buttons a UI consumed).
struct UiPadState {
	bool connected = false;
	bool up = false, down = false, left = false, right = false; // D-pad or left stick
	bool confirm = false;                                       // Cross
	bool back = false;                                          // Circle
	float stickX = 0.0f, stickY = 0.0f;                         // raw left stick for ImGui analog keys
	bool dpadUp = false, dpadDown = false, dpadLeft = false, dpadRight = false;
};
}
