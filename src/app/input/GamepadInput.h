#pragma once

#include "src/platform/dualshock4/DualShock4DeviceSelection.h"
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
	bool forceDirectEffects = false; // write light/rumble to the physical pad even if DS4Windows is active
};

// Gameplay view of the controller. Buttons the UI consumed stay masked until they are released, so closing a
// menu with Circle never also crouches and confirming with Cross never also acts in the world.
struct GamepadFrame {
	bool connected = false;
	bool justDisconnected = false;
	float moveX = 0.0f, moveY = 0.0f;
	float lookX = 0.0f, lookY = 0.0f;
	float crouch = 0.0f;                 // Circle held
	bool sprint = false;                 // L3 held
	bool interactPressed = false;        // Square: interact, pick up, drop
	bool throwPressed = false, throwHeld = false, throwReleased = false; // R2: charge and throw a held object
	bool flashlightPressed = false;      // Triangle
	bool questsPressed = false;          // touchpad click: missions and sanity panel
	bool pausePressed = false;           // Options
	bool uiBackPressed = false;          // Circle edge, unmasked: closes overlays owned by the game loop
	std::string name;
};

// Raw, never masked state for menus. The menu reads it through ImGui keys fed by GamepadImGui.cpp.
struct UiPadState {
	bool connected = false;
	bool up = false, down = false, left = false, right = false; // D-pad or left stick
	bool confirm = false;                                       // Cross
	bool back = false;                                          // Circle
	float stickX = 0.0f, stickY = 0.0f;                         // raw left stick for ImGui analog keys
	bool dpadUp = false, dpadDown = false, dpadLeft = false, dpadRight = false;
};

enum class GameplayAction { Interact, Flashlight, Pause, Quests };

void BeginInputFrame();
bool TryDispatchAction(GameplayAction action);
void MarkKeyboardMouseUsed();
bool LastInputWasGamepad();
const char* LastInputDeviceName();
std::string FormatPrompt(const char* text);
const GamepadSettings& Settings();
GamepadSettings& MutableSettings();

// Joystick arbitration: exactly one pad feeds the game. `hint` comes from the HID layer (DS4Windows state).
void SetDeviceHint(const ds4::selection::GamepadHint& hint);
// Level of the physical touchpad click read over HID; combined with the GLFW button into a single edge.
void SetTouchpadLevel(bool down);
// One-line, user-facing description of how the pad is connected and who owns light/rumble.
void SetControllerStatus(const std::string& text);
const std::string& ControllerStatus();
// `uiCaptured`: a menu or overlay owns the pad; gameplay buttons stay masked until released.
void PollGamepad(GLFWwindow* window, float deltaSeconds, bool editorActive, bool uiCaptured = false);
const GamepadFrame& CurrentGamepadFrame();
const UiPadState& CurrentUiPadState();
// Selected joystick id (-1 if none); exposed for diagnostics and logging.
int SelectedJoystick();

// Pure helpers (also used by tests).
struct GuidInfo { unsigned short vendor = 0, product = 0; bool xinput = false; };
GuidInfo ParseJoystickGuid(std::string_view guid);

GamepadSettings ParseSettings(std::string_view text);
std::string SerializeSettings(const GamepadSettings& settings);

} // namespace app::input
