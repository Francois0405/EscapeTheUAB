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
	std::cout << "DualShock 4 input math tests passed.\n";
	return 0;
}
