#include "src/platform/dualshock4/DualShock4Input.h"

#include <cmath>
#include <iostream>

int main() {
	const auto inside = ds4::input::ApplyRadialDeadzone(0.1f, 0.1f, 0.18f);
	if (inside.x != 0.0f || inside.y != 0.0f) { std::cerr << "FAIL: radial deadzone suppresses stick drift\n"; return 1; }
	const auto scaled = ds4::input::ApplyRadialDeadzone(0.59f, 0.0f, 0.18f);
	if (std::abs(scaled.x - 0.5f) > 0.002f || scaled.y != 0.0f) { std::cerr << "FAIL: radial deadzone remaps remaining travel\n"; return 1; }
	const auto diagonal = ds4::input::ApplyRadialDeadzone(1.0f, 1.0f, 0.18f);
	if (std::sqrt(diagonal.x * diagonal.x + diagonal.y * diagonal.y) > 1.001f) { std::cerr << "FAIL: stick diagonal is bounded\n"; return 1; }
	const auto invalidDeadzone = ds4::input::ApplyRadialDeadzone(0.5f, 0.0f, NAN);
	if (!std::isfinite(invalidDeadzone.x)) { std::cerr << "FAIL: invalid deadzone falls back safely\n"; return 1; }
	if (ds4::input::TriggerPressed(0.44f) != 0.0f || ds4::input::TriggerPressed(0.45f) != 1.0f) { std::cerr << "FAIL: trigger threshold\n"; return 1; }
	const float atThirty = ds4::input::StickCameraDelta(1.0f, 1.0f, 1.0f / 30.0f);
	const float atSixty = ds4::input::StickCameraDelta(1.0f, 1.0f, 1.0f / 60.0f);
	if (std::abs(atThirty - 2.0f * atSixty) > 0.0001f) { std::cerr << "FAIL: stick look integrates with frame time\n"; return 1; }
	ds4::InputState hid;
	hid.sticks = {128, 0, 255, 128};
	hid.hat = 1; // up-right
	hid.buttons[1] = true; // cross
	hid.triggers = {0, 255};
	float axes[6]{};
	unsigned char buttons[15]{};
	ds4::input::ApplyHidState(hid, axes, buttons);
	if (std::abs(axes[0]) > 0.01f || axes[1] != -1.0f || axes[2] != 1.0f || axes[4] != -1.0f || axes[5] != 1.0f ||
		!buttons[0] || buttons[1] || !buttons[11] || !buttons[12] || buttons[13] || buttons[14]) {
		std::cerr << "FAIL: extended Bluetooth report maps to the gamepad layout\n"; return 1; }
	std::cout << "DualShock 4 input math tests passed.\n";
	return 0;
}
