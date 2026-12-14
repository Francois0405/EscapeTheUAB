#include "src/app/input/GamepadInput.h"
#include "src/app/input/UiPadScript.h"
#include "src/app/input/PadBindings.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace app::input {
namespace {
	// GLFW gamepad buttons are 0..14; the extra slots hold digital triggers and the touchpad click.
	constexpr int kL2 = GLFW_GAMEPAD_BUTTON_LAST + 1;
	constexpr int kR2 = kL2 + 1;
	constexpr int kTouchpad = kR2 + 1;
	constexpr int kButtonCount = kTouchpad + 1;
	constexpr int kDs4TouchpadJoystickButton = 13; // DirectInput DS4 layout (also the DS4Windows virtual DS4)
	constexpr float kMenuStickThreshold = 0.55f;

	using ButtonSet = std::array<bool, kButtonCount>;

	GamepadSettings settings;
	GamepadFrame frame;
	UiPadState uiPad;
	ds4::selection::GamepadHint hint;
	bool hidTouchpad = false;
	std::optional<ds4::InputState> extendedPad;
	std::string controllerStatus;
	bool wasConnected = false;
	int selectedJoystick = -1;
	ButtonSet previousRaw{};
	ButtonSet previousMasked{};
	ButtonSet latched{};
	bool usedByGamepad = false;
	std::array<bool, 4> dispatched{};

	float NormalizeTrigger(float axis) { return std::clamp((axis + 1.0f) * 0.5f, 0.0f, 1.0f); }
	std::size_t ActionIndex(GameplayAction action) { return static_cast<std::size_t>(action); }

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

	int HexNibble(char c) {
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	}
	// Two little-endian bytes written as four hex characters.
	unsigned short HexWordLe(std::string_view text, std::size_t offset) {
		if (text.size() < offset + 4) return 0;
		int n[4];
		for (int i = 0; i < 4; ++i) { n[i] = HexNibble(text[offset + i]); if (n[i] < 0) return 0; }
		return static_cast<unsigned short>(((n[0] << 4) | n[1]) | (((n[2] << 4) | n[3]) << 8));
	}
	bool RisingEdge(const ButtonSet& now, const ButtonSet& before, int button) { return now[button] && !before[button]; }
}

GuidInfo ParseJoystickGuid(std::string_view guid) {
	GuidInfo info;
	// XInput pads use a synthetic GUID that spells "xinput"; DirectInput/HID pads carry VID at 8 and PID at 16.
	if (guid.size() >= 12 && guid.substr(0, 12) == "78696e707574") { info.xinput = true; return info; }
	info.vendor = HexWordLe(guid, 8);
	info.product = HexWordLe(guid, 16);
	return info;
}

void BeginInputFrame() { dispatched.fill(false); }

bool TryDispatchAction(GameplayAction action) {
	auto& sent = dispatched[ActionIndex(action)];
	if (sent) return false;
	sent = true;
	return true;
}

void MarkKeyboardMouseUsed() { usedByGamepad = false; }
void SetLastInputWasGamepadForTesting(bool value) { usedByGamepad = value; }
bool LastInputWasGamepad() { return usedByGamepad; }
const char* LastInputDeviceName() { return usedByGamepad ? (frame.name.empty() ? "Mando" : frame.name.c_str()) : "Teclado y raton"; }

std::string FormatPrompt(const char* text) {
	std::string result = text ? text : "";
	if (!usedByGamepad) return result;
	// Longest/most specific phrases first. PlayStation names are used even when DS4Windows emulates an Xbox pad.
	// Names come from PadBindings.h, the same table the controller guide draws.
	static const std::vector<std::pair<std::string, std::string>> replacements = [] {
		const std::string square = Binding(PadControl::Square).prompt, triangle = Binding(PadControl::Triangle).prompt,
			touchpad = Binding(PadControl::Touchpad).prompt, options = Binding(PadControl::Options).prompt,
			stick = Binding(PadControl::LeftStick).prompt, r2 = Binding(PadControl::R2).prompt;
		return std::vector<std::pair<std::string, std::string>>{
			{"Mantén E: cargar | Suelta E: lanzar", r2 + ": cargar y soltar para lanzar | " + square + ": soltar"},
			{"Manten E y sueltala para lanzar", "Manten " + r2 + " y sueltalo para lanzar"},
			{"sueltala para lanzar", "sueltalo para lanzar"},
			{"[E]", "[" + square + "]"}, {"[F]", "[" + triangle + "]"}, {"[M]", "[" + touchpad + "]"}, {"[TAB]", "[" + touchpad + "]"},
			{"[ESC]", "[" + options + "]"}, {"[WASD]", "[" + stick + "]"},
			{"Mantén E", "Mantén " + r2}, {"Suelta E", "Suelta " + r2}, {"Manten E", "Manten " + r2},
			{"pulsa E", "pulsa " + square}, {"Pulsa E", "Pulsa " + square},
			{"pulsa F", "pulsa " + triangle}, {"Pulsa F", "Pulsa " + triangle},
			{"Grip para agarrar", square + " para agarrar"}, {"manten Grip", "pulsa " + square}, {"mantén Grip", "pulsa " + square},
			{"gatillo derecho", square}, {"tecla E", square}, {"tecla F", triangle}
		};
	}();
	for (const auto& [key, replacement] : replacements) {
		std::size_t position = 0;
		while ((position = result.find(key, position)) != std::string::npos) {
			result.replace(position, key.size(), replacement);
			position += replacement.size();
		}
	}
	return result;
}

const GamepadSettings& Settings() { return settings; }
GamepadSettings& MutableSettings() { return settings; }
const GamepadFrame& CurrentGamepadFrame() { return frame; }
const UiPadState& CurrentUiPadState() { return uiPad; }
int SelectedJoystick() { return selectedJoystick; }
void SetDeviceHint(const ds4::selection::GamepadHint& value) { hint = value; }
void SetTouchpadLevel(bool down) { hidTouchpad = down; }
void SetExtendedBluetoothPad(const std::optional<ds4::InputState>& state) { extendedPad = state; }
void SetControllerStatus(const std::string& text) { controllerStatus = text; }
const std::string& ControllerStatus() { return controllerStatus; }

void PollGamepad(GLFWwindow* window, float deltaSeconds, bool editorActive, bool uiCaptured) {
	(void)deltaSeconds;
	GamepadFrame next{};
	UiPadState nextUi{};
	GLFWgamepadstate raw{};
	int selected = -1;
	bool simulatedTouchpad = false;
	const bool simulated = script::Active();
	if (simulated) {
		// Automated UI checks: the script is the only controller; real joysticks are ignored.
		script::Advance();
		const script::SimulatedPad& s = script::Current();
		auto set = [&](int button, bool v) { raw.buttons[button] = v ? GLFW_PRESS : GLFW_RELEASE; };
		set(GLFW_GAMEPAD_BUTTON_DPAD_UP, s.up); set(GLFW_GAMEPAD_BUTTON_DPAD_DOWN, s.down);
		set(GLFW_GAMEPAD_BUTTON_DPAD_LEFT, s.left); set(GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, s.right);
		set(GLFW_GAMEPAD_BUTTON_A, s.cross); set(GLFW_GAMEPAD_BUTTON_B, s.circle);
		set(GLFW_GAMEPAD_BUTTON_X, s.square); set(GLFW_GAMEPAD_BUTTON_Y, s.triangle);
		set(GLFW_GAMEPAD_BUTTON_START, s.options); set(GLFW_GAMEPAD_BUTTON_LEFT_THUMB, s.l3);
		raw.axes[GLFW_GAMEPAD_AXIS_LEFT_X] = s.stickX; raw.axes[GLFW_GAMEPAD_AXIS_LEFT_Y] = s.stickY;
		raw.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] = -1.0f;
		raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] = s.r2 ? 1.0f : -1.0f;
		selected = 0;
		simulatedTouchpad = s.touchpad;
	} else if (window != nullptr && !glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
		std::vector<ds4::selection::JoystickCandidate> candidates;
		for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
			if (glfwJoystickPresent(jid) != GLFW_TRUE) continue;
			ds4::selection::JoystickCandidate candidate;
			candidate.id = jid;
			candidate.gamepad = glfwJoystickIsGamepad(jid) == GLFW_TRUE;
			const char* guid = glfwGetJoystickGUID(jid);
			const GuidInfo info = ParseJoystickGuid(guid ? guid : "");
			candidate.vendor = info.vendor; candidate.product = info.product; candidate.xinput = info.xinput;
			candidates.push_back(candidate);
		}
		selected = ds4::selection::ChooseGamepad(candidates, hint, selectedJoystick);
		if (selected >= 0 && glfwGetGamepadState(selected, &raw) != GLFW_TRUE) selected = -1;
		// Only the physical Sony pad: a DS4Windows/XInput virtual pad keeps feeding the game through GLFW.
		if (selected >= 0 && extendedPad && !hint.preferVirtual) {
			const char* guid = glfwGetJoystickGUID(selected);
			const GuidInfo info = ParseJoystickGuid(guid ? guid : "");
			if (info.vendor == ds4::VendorId && !info.xinput)
				ds4::input::ApplyHidState(*extendedPad, raw.axes, raw.buttons);
		}
	}
	if (selected != selectedJoystick) {
		if (selected >= 0 && !simulated) std::cout << "Mando de juego: GLFW jid=" << selected << " '" << glfwGetJoystickName(selected)
			<< "' guid=" << glfwGetJoystickGUID(selected) << '\n';
		selectedJoystick = selected;
	}
	if (selected < 0) {
		next.justDisconnected = wasConnected;
		previousRaw.fill(false);
		previousMasked.fill(false);
		latched.fill(false);
		wasConnected = false;
		frame = std::move(next);
		uiPad = nextUi;
		return;
	}

	next.connected = true;
	const char* name = simulated ? nullptr : glfwGetGamepadName(selected);
	next.name = simulated ? "Mando simulado" : (name ? name : "Mando compatible GLFW");

	ButtonSet down{};
	for (int i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; ++i) down[i] = raw.buttons[i] == GLFW_PRESS;
	const float leftTrigger = NormalizeTrigger(raw.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER]);
	const float rightTrigger = NormalizeTrigger(raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER]);
	down[kL2] = ds4::input::TriggerPressed(leftTrigger) > 0.0f;
	down[kR2] = ds4::input::TriggerPressed(rightTrigger) > 0.0f;
	// The touchpad click is not in GLFW's gamepad map; combine the raw DirectInput button with the HID reader.
	int rawButtonCount = 0;
	const unsigned char* rawButtons = simulated ? nullptr : glfwGetJoystickButtons(selected, &rawButtonCount);
	const GuidInfo guidInfo = simulated ? GuidInfo{} : ParseJoystickGuid(glfwGetJoystickGUID(selected) ? glfwGetJoystickGUID(selected) : "");
	const bool sonyLayout = guidInfo.vendor == ds4::VendorId;
	const bool glfwTouchpad = sonyLayout && rawButtons && rawButtonCount > kDs4TouchpadJoystickButton &&
		rawButtons[kDs4TouchpadJoystickButton] == GLFW_PRESS;
	down[kTouchpad] = simulated ? simulatedTouchpad : (hidTouchpad || glfwTouchpad);

	// UI view: never masked, so menus react even while a gameplay button is latched.
	const float lx = raw.axes[GLFW_GAMEPAD_AXIS_LEFT_X], ly = raw.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
	nextUi.connected = true;
	nextUi.dpadUp = down[GLFW_GAMEPAD_BUTTON_DPAD_UP]; nextUi.dpadDown = down[GLFW_GAMEPAD_BUTTON_DPAD_DOWN];
	nextUi.dpadLeft = down[GLFW_GAMEPAD_BUTTON_DPAD_LEFT]; nextUi.dpadRight = down[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT];
	nextUi.stickX = std::isfinite(lx) ? lx : 0.0f; nextUi.stickY = std::isfinite(ly) ? ly : 0.0f;
	nextUi.up = nextUi.dpadUp || nextUi.stickY < -kMenuStickThreshold;
	nextUi.down = nextUi.dpadDown || nextUi.stickY > kMenuStickThreshold;
	nextUi.left = nextUi.dpadLeft || nextUi.stickX < -kMenuStickThreshold;
	nextUi.right = nextUi.dpadRight || nextUi.stickX > kMenuStickThreshold;
	nextUi.confirm = down[GLFW_GAMEPAD_BUTTON_A];
	nextUi.back = down[GLFW_GAMEPAD_BUTTON_B];

	// Gameplay view: anything held while a UI owned the pad stays masked until it is released.
	for (int i = 0; i < kButtonCount; ++i) {
		if (uiCaptured && down[i]) latched[i] = true;
		if (!down[i]) latched[i] = false;
	}
	ButtonSet masked{};
	for (int i = 0; i < kButtonCount; ++i) masked[i] = down[i] && !latched[i] && !uiCaptured;

	const auto movement = ds4::input::ApplyRadialDeadzone(raw.axes[GLFW_GAMEPAD_AXIS_LEFT_X],
		-raw.axes[GLFW_GAMEPAD_AXIS_LEFT_Y], settings.moveDeadzone);
	const auto look = ds4::input::ApplyRadialDeadzone(raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_X],
		raw.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y], settings.lookDeadzone);
	if (!uiCaptured) {
		next.moveX = movement.x; next.moveY = movement.y;
		next.lookX = look.x; next.lookY = look.y;
	}
	next.crouch = masked[GLFW_GAMEPAD_BUTTON_B] ? 1.0f : 0.0f;
	next.sprint = masked[GLFW_GAMEPAD_BUTTON_LEFT_THUMB];
	next.throwHeld = masked[kR2];
	next.throwReleased = previousMasked[kR2] && !masked[kR2] && !uiCaptured;
	next.throwPressed = RisingEdge(masked, previousMasked, kR2);
	// Square, Triangle and the touchpad are edge actions; the keyboard shares the per-frame dispatch gate.
	next.interactPressed = RisingEdge(masked, previousMasked, GLFW_GAMEPAD_BUTTON_X) && TryDispatchAction(GameplayAction::Interact);
	next.flashlightPressed = RisingEdge(masked, previousMasked, GLFW_GAMEPAD_BUTTON_Y) && TryDispatchAction(GameplayAction::Flashlight);
	// Options and the touchpad also close their own overlays, so they use the raw (unmasked) edges.
	next.pausePressed = RisingEdge(down, previousRaw, GLFW_GAMEPAD_BUTTON_START) && TryDispatchAction(GameplayAction::Pause);
	next.questsPressed = RisingEdge(down, previousRaw, kTouchpad) && TryDispatchAction(GameplayAction::Quests);
	next.uiBackPressed = RisingEdge(down, previousRaw, GLFW_GAMEPAD_BUTTON_B);

	// Diagnostic for physical tests: first button seen from the selected pad, and what the game does with it.
	static int loggedForJoystick = -2;
	if (!simulated && loggedForJoystick != selected) {
		for (int i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; ++i)
			if (down[i]) {
				std::cout << "Mando: primera entrada recibida de jid=" << selected << " (boton GLFW " << i << "), uiCaptured="
					<< (uiCaptured ? 1 : 0) << " confirmar_menu=" << (nextUi.confirm ? 1 : 0) << '\n';
				loggedForJoystick = selected;
				break;
			}
	}
	previousRaw = down;
	previousMasked = masked;
	wasConnected = true;
	if (!editorActive && HasInput(raw, std::min(settings.moveDeadzone, settings.lookDeadzone))) usedByGamepad = true;
	if (next.questsPressed) usedByGamepad = true;
	frame = std::move(next);
	uiPad = nextUi;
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
			else if (key == "forceDirectEffects") parsed.forceDirectEffects = number != 0.0f;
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
		<< "voiceMode=" << std::clamp(value.voiceMode, 0, 2) << '\n'
		<< "forceDirectEffects=" << (value.forceDirectEffects ? 1 : 0) << '\n';
	return out.str();
}

} // namespace app::input
