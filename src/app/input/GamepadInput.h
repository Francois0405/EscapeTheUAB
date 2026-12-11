#pragma once

#include "src/platform/dualshock4/DualShock4Input.h"

#include <string>
#include <string_view>

struct GLFWwindow;

namespace app::input {

struct GamepadSettings {
	float moveDeadzone = 0.18f;
	float lookDeadzone = 0.18f;
	float cameraSensitivity = 1.0f;
	int speakerVolumePercent = 100;
	float voiceGain = 1.0f;
	int voiceMode = 0; // 0=normal, 1=immersive, 2=presentation
};

struct GamepadFrame {
	bool connected = false;
	bool justDisconnected = false;
	float moveX = 0.0f, moveY = 0.0f;
	float lookX = 0.0f, lookY = 0.0f;
	float crouch = 0.0f;
	bool sprint = false;
	bool interactPressed = false, interactHeld = false, interactReleased = false;
	bool flashlightPressed = false, phonePressed = false, pausePressed = false;
	std::string name;
};

enum class GameplayAction { Interact, Flashlight, Pause };

void BeginInputFrame();
bool TryDispatchAction(GameplayAction action);
void MarkKeyboardMouseUsed();
bool LastInputWasGamepad();
const char* LastInputDeviceName();
std::string FormatPrompt(const char* text);
const GamepadSettings& Settings();
GamepadSettings& MutableSettings();
void PollGamepad(GLFWwindow* window, float deltaSeconds, bool editorActive);
void NotifyTouchpadPressed();
const GamepadFrame& CurrentGamepadFrame();

GamepadSettings ParseSettings(std::string_view text);
std::string SerializeSettings(const GamepadSettings& settings);

} // namespace app::input
