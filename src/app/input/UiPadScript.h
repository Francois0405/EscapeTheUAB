#pragma once

#include <string>

struct GLFWwindow;

// Simulated controller backend for automated UI checks. With ENTORNVGI_UI_PAD_SCRIPT=<file> the game ignores real
// joysticks and plays the script below; ENTORNVGI_UI_CAPTURE=<folder> receives the `shot` screenshots. Nothing is
// sent to the operating system: the input is injected in-process, so it can never reach another window.
//
// Script, one command per line ('#' starts a comment):
//   wait N                 do nothing for N frames
//   press BUTTON [N]       hold BUTTON for N frames (default 4), then release it for 3 frames
//   stick X Y [N]          hold the left stick at X,Y (-1..1) for N frames, then centre it for 3 frames
//   mouse X Y              move the in-process mouse (fractions 0..1 of the window) used by ImGui; `click` presses+releases it
//   click [N]              hold the left mouse button for N frames (default 3) at the last `mouse` position
//   shot NAME              save NAME.png after the UI of the current frame is drawn
//   tp X Y Z YAW [PITCH]   (dev) place the player's feet at X Y Z, looking at YAW degrees (0 = +X, 90 = +Y)
//   do ACTION [ARG]        (dev) game hook: skip_intro, clean_stain, nav_dest OBJECT_ID, nav_assist N, quests, keypad, ...
//   quit                   close the game
// BUTTON: up down left right cross circle square triangle options l3 r2 touchpad
namespace app::input::script {
struct SimulatedPad {
	bool up = false, down = false, left = false, right = false;
	bool cross = false, circle = false, square = false, triangle = false;
	bool options = false, l3 = false, r2 = false, touchpad = false;
	float stickX = 0.0f, stickY = 0.0f;
};
bool Active();
// In-process mouse driven by `mouse`/`click` (ImGui only; never sent to the OS). active=false when no script uses it.
struct ScriptMouse { bool active = false; float x = 0.0f, y = 0.0f; bool down = false; };
const ScriptMouse& CurrentMouse();
// Advances the script by one frame; call once per frame before reading Current().
void Advance();
const SimulatedPad& Current();
// After the UI is drawn: saves a pending screenshot and honours `quit`.
void AfterUi(GLFWwindow* window);
// Handler for `tp` and `do`; set by the application. `values` holds X Y Z YAW PITCH for `tp`.
using DebugHandler = void (*)(const std::string& command, const std::string& arg, const float values[5]);
void SetDebugHandler(DebugHandler handler);
// Pure parser used by tests: returns false and sets `error` for an unknown command or button.
bool ValidateScript(const std::string& text, std::string& error);
}
