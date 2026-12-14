#pragma once

#include "src/platform/dualshock4/DualShock4Protocol.h"

#include <algorithm>
#include <cmath>

namespace ds4::input {

struct Stick { float x = 0.0f; float y = 0.0f; };

inline Stick ApplyRadialDeadzone(float x, float y, float deadzone) {
	const float dz = std::clamp(std::isfinite(deadzone) ? deadzone : 0.18f, 0.0f, 0.95f);
	const float magnitude = std::sqrt(x * x + y * y);
	if (!std::isfinite(magnitude) || magnitude <= dz) return {};
	const float bounded = std::min(magnitude, 1.0f);
	const float scaled = (bounded - dz) / (1.0f - dz);
	return {x * (scaled / magnitude), y * (scaled / magnitude)};
}

inline float TriggerPressed(float value, float threshold = 0.45f) {
	return std::isfinite(value) && value >= threshold ? 1.0f : 0.0f;
}

inline float StickCameraDelta(float axis, float sensitivity, float deltaSeconds) {
	if (!std::isfinite(axis) || !std::isfinite(sensitivity) || !std::isfinite(deltaSeconds)) return 0.0f;
	return axis * std::clamp(sensitivity, 0.1f, 4.0f) * std::clamp(deltaSeconds, 0.0f, 0.05f);
}

// A Bluetooth DualShock 4 switches to the extended 0x11 report as soon as the game writes its lightbar or rumble.
// The OS joystick driver behind GLFW does not parse that report, so sticks and buttons freeze there while the
// keyboard keeps working. In that mode the pad is read from HID instead, in GLFW gamepad order.
inline void ApplyHidState(const InputState& hid, float (&axes)[6], unsigned char (&buttons)[15]) {
	const auto stick = [](std::uint8_t v) { return std::clamp((static_cast<float>(v) - 127.5f) / 127.5f, -1.0f, 1.0f); };
	for (int i = 0; i < 4; ++i) axes[i] = stick(hid.sticks[static_cast<std::size_t>(i)]);
	for (int i = 0; i < 2; ++i) axes[4 + i] = static_cast<float>(hid.triggers[static_cast<std::size_t>(i)]) / 127.5f - 1.0f;
	// HID order: square cross circle triangle L1 R1 L2 R2 share options L3 R3 PS touchpad.
	// GLFW order: A B X Y LB RB BACK START GUIDE LTHUMB RTHUMB UP RIGHT DOWN LEFT.
	constexpr int source[11] = {1, 2, 0, 3, 4, 5, 8, 9, 12, 10, 11};
	for (int i = 0; i < 11; ++i) buttons[i] = hid.buttons[static_cast<std::size_t>(source[i])] ? 1 : 0;
	const int hat = hid.hat > 7 ? -1 : hid.hat; // 0 = up, clockwise
	buttons[11] = hat == 7 || hat == 0 || hat == 1;
	buttons[12] = hat >= 1 && hat <= 3;
	buttons[13] = hat >= 3 && hat <= 5;
	buttons[14] = hat >= 5 && hat <= 7;
}

} // namespace ds4::input
