#include "src/app/input/GamepadInput.h"

#include <GLFW/glfw3.h>

#include <array>
#include <cmath>
#include <sstream>
#include <string>
#include <utility>

namespace app::input {
namespace {
	GamepadSettings settings;
	GamepadFrame frame;
	bool wasConnected = false;
	bool previousInteractHeld = false;
	std::array<bool, GLFW_GAMEPAD_BUTTON_LAST + 1> previousButtons{};
	bool usedByGamepad = false;
	std::array<bool, 3> dispatched{};
	bool touchpadPressed = false;

	bool Pressed(const GLFWgamepadstate& state, int button) {
		return button >= 0 && button <= GLFW_GAMEPAD_BUTTON_LAST && state.buttons[button] == GLFW_PRESS;
	}
	float NormalizeTrigger(float axis) {
		return std::clamp((axis + 1.0f) * 0.5f, 0.0f, 1.0f);
	}
	bool HasInput(const GLFWgamepadstate& state, float deadzone) {
		const auto move = ds4::input::ApplyRadialDeadzone(state.axes[GLFW_GAMEPAD_AXIS_LEFT_X],
			state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y], deadzone);
		const auto look = ds4::input::ApplyRadialDeadzone(state.axes[GLFW_GAMEPAD_AXIS_RIGHT_X],
			state.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y], deadzone);
		if (std::abs(move.x) > 0.01f || std::abs(move.y) > 0.01f || std::abs(look.x) > 0.01f || std::abs(look.y) > 0.01f)
			return true;
		for (int i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; ++i)
			if (state.buttons[i] == GLFW_PRESS) return true;
		return NormalizeTrigger(state.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER]) > 0.1f ||
			NormalizeTrigger(state.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER]) > 0.1f;
	}
	std::size_t ActionIndex(GameplayAction action) { return static_cast<std::size_t>(action); }
}

void BeginInputFrame() { dispatched.fill(false); }

bool TryDispatchAction(GameplayAction action) {
	auto& sent = dispatched[ActionIndex(action)];
	if (sent) return false;
	sent = true;
	return true;
}

void MarkKeyboardMouseUsed() { usedByGamepad = false; }
bool LastInputWasGamepad() { return usedByGamepad; }
const char* LastInputDeviceName() { return usedByGamepad ? (frame.name.empty() ? "Mando" : frame.name.c_str()) : "Teclado y raton"; }
std::string FormatPrompt(const char* text) {
	std::string result = text ? text : "";
	if (!usedByGamepad) return result;
	const std::array<std::pair<const char*, const char*>, 17> replacements{{
		{"[E]", "[R2]"}, {"[F]", "[Triangulo]"}, {"[M]", "[Panel tactil]"}, {"[ESC]", "[Options]"},
		{"[WASD]", "[Stick izq.]"}, {"Mantén E", "Mantén R2"},
		{"Suelta E", "Suelta R2"}, {"pulsa E", "pulsa R2"}, {"Pulsa E", "Pulsa R2"},
		{"Manten E", "Manten R2"}, {"sueltala para lanzar", "sueltalo para lanzar"},
		{"Grip para agarrar", "R2 para agarrar"}, {"manten Grip", "mantén R2"},
		{"mantén Grip", "mantén R2"}, {"gatillo derecho", "R2"},
		{"pulsa F", "pulsa Triangulo"}, {"Pulsa F", "Pulsa Triangulo"}
	}};
	for (const auto& [key, replacement] : replacements) {
		std::size_t position = 0;
		while ((position = result.find(key, position)) != std::string::npos) {
			result.replace(position, std::char_traits<char>::length(key), replacement);
			position += std::char_traits<char>::length(replacement);
		}
	}
	return result;
}
const GamepadSettings& Settings() { return settings; }
GamepadSettings& MutableSettings() { return settings; }
const GamepadFrame& CurrentGamepadFrame() { return frame; }
void NotifyTouchpadPressed() { touchpadPressed = true; usedByGamepad = true; }

void PollGamepad(GLFWwindow* window, float deltaSeconds, bool editorActive) {
	GamepadFrame next{};
	GLFWgamepadstate raw{};
	int selected = -1;
	if (window != nullptr && !glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
		for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
			if (glfwJoystickIsGamepad(jid) == GLFW_TRUE && glfwGetGamepadState(jid, &raw) == GLFW_TRUE) {
				selected = jid;
				break;
			}
		}
	}
	if (selected < 0) {
		touchpadPressed = false;
		next.justDisconnected = wasConnected;
		next.interactReleased = false; // hot-unplug cancels a charge; it must never launch unexpectedly.
		previousButtons.fill(false);
		previousInteractHeld = false;
		wasConnected = false;
		frame = std::move(next);
		return;
	}

	next.connected = true;
	const char* name = glfwGetGamepadName(selected);
	next.name = name ? name : "Mando compatible GLFW";
	const auto movement = ds4::input::ApplyRadialDeadzone(raw.axes[GLFW_GAMEPAD_AXIS_LEFT_X],
		-raw.axes[GLFW_GAMEPAD_AXIS_LEFT_Y], settings.moveDeadzone);
	const auto look = ds4::input::ApplyRadialDeadzone(raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_X],
		raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y], settings.lookDeadzone);
	next.moveX = movement.x;
	next.moveY = movement.y;
	next.lookX = look.x;
	next.lookY = look.y;
	next.crouch = ds4::input::TriggerPressed(NormalizeTrigger(raw.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER]));
	next.sprint = Pressed(raw, GLFW_GAMEPAD_BUTTON_LEFT_THUMB);
	next.interactHeld = ds4::input::TriggerPressed(NormalizeTrigger(raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER])) > 0.0f;
	const bool pause = Pressed(raw, GLFW_GAMEPAD_BUTTON_START);
	const bool flashlight = Pressed(raw, GLFW_GAMEPAD_BUTTON_Y);
	const bool interactPressed = next.interactHeld && !previousInteractHeld;
	next.interactReleased = previousInteractHeld && !next.interactHeld;
	next.pausePressed = pause && !previousButtons[GLFW_GAMEPAD_BUTTON_START] && TryDispatchAction(GameplayAction::Pause);
	next.flashlightPressed = flashlight && !previousButtons[GLFW_GAMEPAD_BUTTON_Y] && TryDispatchAction(GameplayAction::Flashlight);
	next.interactPressed = interactPressed && TryDispatchAction(GameplayAction::Interact);
	next.phonePressed = touchpadPressed;
	touchpadPressed = false;
	for (int i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; ++i) previousButtons[i] = raw.buttons[i] == GLFW_PRESS;
	previousInteractHeld = next.interactHeld;
	wasConnected = true;
	if (!editorActive && HasInput(raw, std::min(settings.moveDeadzone, settings.lookDeadzone))) usedByGamepad = true;
	frame = std::move(next);
	(void)deltaSeconds;
}

GamepadSettings ParseSettings(std::string_view text) {
	GamepadSettings parsed;
	std::istringstream input{std::string(text)};
	std::string line;
	while (std::getline(input, line)) {
		const auto equal = line.find('=');
		if (equal == std::string::npos) continue;
		const std::string key = line.substr(0, equal), value = line.substr(equal + 1);
		try {
			const float number = std::stof(value);
			if (!std::isfinite(number)) continue;
			if (key == "moveDeadzone") parsed.moveDeadzone = number;
			else if (key == "lookDeadzone") parsed.lookDeadzone = number;
			else if (key == "cameraSensitivity") parsed.cameraSensitivity = number;
			else if (key == "voiceGain") parsed.voiceGain = number;
			else if (key == "speakerVolumePercent") parsed.speakerVolumePercent = static_cast<int>(number);
			else if (key == "voiceMode") parsed.voiceMode = static_cast<int>(number);
		} catch (...) {}
	}
	parsed.moveDeadzone = std::clamp(parsed.moveDeadzone, 0.0f, 0.8f);
	parsed.lookDeadzone = std::clamp(parsed.lookDeadzone, 0.0f, 0.8f);
	parsed.cameraSensitivity = std::clamp(parsed.cameraSensitivity, 0.1f, 4.0f);
	parsed.voiceGain = std::clamp(parsed.voiceGain, 0.0f, 3.0f);
	parsed.speakerVolumePercent = std::clamp(parsed.speakerVolumePercent, 0, 100);
	parsed.voiceMode = std::clamp(parsed.voiceMode, 0, 2);
	return parsed;
}

std::string SerializeSettings(const GamepadSettings& value) {
	std::ostringstream out;
	out << "moveDeadzone=" << std::clamp(std::isfinite(value.moveDeadzone) ? value.moveDeadzone : 0.18f, 0.0f, 0.8f) << '\n'
		<< "lookDeadzone=" << std::clamp(std::isfinite(value.lookDeadzone) ? value.lookDeadzone : 0.18f, 0.0f, 0.8f) << '\n'
		<< "cameraSensitivity=" << std::clamp(std::isfinite(value.cameraSensitivity) ? value.cameraSensitivity : 1.0f, 0.1f, 4.0f) << '\n'
		<< "speakerVolumePercent=" << std::clamp(value.speakerVolumePercent, 0, 100) << '\n'
		<< "voiceGain=" << std::clamp(std::isfinite(value.voiceGain) ? value.voiceGain : 1.0f, 0.0f, 3.0f) << '\n'
		<< "voiceMode=" << std::clamp(value.voiceMode, 0, 2) << '\n';
	return out.str();
}

} // namespace app::input
