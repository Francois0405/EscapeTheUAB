// Menu navigation with a simulated controller: focus, movement, confirm/back, repeat, duplicate prevention,
// focus restoration, input mode, plus a headless ImGui regression for the gamepad-key plumbing.
#include "src/app/input/GamepadImGui.h"
#include "src/app/input/UiPadScript.h"
#include "src/ui/MenuNavigation.h"
#include "imgui.h"

#include <cmath>
#include <iostream>
#include <string>

namespace {
int failures = 0;
void Check(bool ok, const char* what) { if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; } }
constexpr float kFrame = 1.0f / 60.0f;

using namespace ui::nav;

int CountPresses(Input& input, Held held, float seconds, bool Events::*which) {
	int n = 0;
	for (float t = 0.0f; t < seconds; t += kFrame) if (input.Update(held, kFrame).*which) ++n;
	return n;
}

void TestEdgesAndRepeat() {
	Input input;
	Held down; down.down = true;
	Check(input.Update(down, kFrame).down, "first frame of a direction fires once");
	Check(!input.Update(down, kFrame).down, "held direction does not fire again immediately");
	// Hold 1.0 s total: initial press, then repeats after 0.42 s every 0.11 s -> 1 + floor((1.0-0.42)/0.11)=1+5
	Input held;
	const int n = CountPresses(held, down, 1.0f, &Events::down);
	Check(n >= 5 && n <= 8, "hold repeats at a controlled rate (not every frame)");
	Check(CountPresses(held, Held{}, 0.5f, &Events::down) == 0, "released direction stays quiet");
	Input quick;
	Check(CountPresses(quick, down, 0.30f, &Events::down) == 1, "a short hold is a single step (before the repeat delay)");
}

void TestConfirmBackNoRepeatNoDuplicates() {
	Input input;
	Held cross; cross.confirm = true;
	int presses = 0;
	for (int i = 0; i < 120; ++i) if (input.Update(cross, kFrame).confirm) ++presses;
	Check(presses == 1, "Cross held for 2 s confirms exactly once");
	input.Update(Held{}, kFrame);
	Check(input.Update(cross, kFrame).confirm, "a new Cross press confirms again");
	Held circle; circle.back = true;
	presses = 0;
	for (int i = 0; i < 120; ++i) if (input.Update(circle, kFrame).back) ++presses;
	Check(presses == 1, "Circle held cancels exactly once");
	Held both; both.up = both.down = true;
	Input cancel;
	Check(!cancel.Update(both, kFrame).up && !cancel.Update(both, kFrame).down, "opposite directions cancel out");
}

void TestSwallowOnOpen() {
	Input input;
	Held stick; stick.down = true; stick.confirm = true;
	input.Swallow(stick);
	Events e = input.Update(stick, kFrame);
	Check(!e.down && !e.confirm, "buttons already held when a menu opens do not fire");
	input.Update(Held{}, kFrame);
	Check(input.Update(stick, kFrame).confirm, "after release they work again");
}

void TestStickDigitizer() {
	StickDigitizer s;
	s.Update(0.3f, 0.0f); Check(!s.right, "small deflection below threshold is ignored");
	s.Update(0.7f, 0.1f); Check(s.right && !s.up && !s.down, "pushing right is right only");
	s.Update(0.45f, 0.0f); Check(s.right, "hysteresis keeps right until the release threshold");
	s.Update(0.30f, 0.0f); Check(!s.right, "released below the lower threshold");
	s.Update(0.8f, 0.7f); Check(s.right && !s.down, "diagonal resolves to the dominant axis only");
	s.Update(NAN, INFINITY); Check(!s.right && !s.up && !s.down && !s.left, "non-finite values are ignored");
}

void TestFocus() {
	Focus focus;
	focus.Resize(4);
	Check(focus.index() == 0, "initial focus is the first row");
	focus.Move(-1); Check(focus.index() == 3, "up wraps to the last row");
	focus.Move(+1); Check(focus.index() == 0, "down wraps to the first row");
	focus.SetDisabled(1, true); focus.SetDisabled(2, true);
	focus.Move(+1); Check(focus.index() == 3, "disabled rows are skipped going down");
	focus.Move(+1); Check(focus.index() == 0, "wraps again");
	focus.Move(-1); Check(focus.index() == 3, "disabled rows are skipped going up");
	Focus none; none.Resize(2); none.SetDisabled(0, true); none.SetDisabled(1, true);
	none.Move(+1); Check(none.index() >= 0 && none.index() < 2, "all rows disabled does not crash or loop");
	Focus start; start.Resize(3); start.SetDisabled(0, true);
	Check(start.index() == 1, "initial focus moves off a disabled first row");
	Focus shrink; shrink.Resize(5); shrink.Set(4); shrink.Resize(2);
	Check(shrink.index() == 1, "focus is clamped when the page gets shorter");
}

void TestFocusRestoration() {
	FocusMemory<10> memory;
	Focus main; main.Resize(5); main.Set(2);              // OPCIONES
	memory.Save(0, main.index());
	Focus options; options.Resize(5); options.Move(+1);    // some row in the submenu
	memory.Save(1, options.index());
	Focus back; back.Resize(5); back.Set(memory.Restore(0));
	Check(back.index() == 2, "returning from a submenu restores the previous row");
	memory.Clear();
	Check(memory.Restore(0) == 0, "a fresh menu starts at the first row");
}

void TestModeTracker() {
	ModeTracker mode;
	mode.Open(Mode::Pad);
	Check(mode.mode() == Mode::Pad, "menu opens in the mode of the last device");
	// Cursor warp / DS4Windows touchpad-mouse noise right after opening must not hide the focus.
	mode.Frame(kFrame, 300.0f, 200.0f, false, Mode::Pad, false);
	Check(mode.mode() == Mode::Pad, "cursor jump during the grace period is ignored");
	for (int i = 0; i < 40; ++i) mode.Frame(kFrame, 0.0f, 0.0f, false, Mode::Pad, false);
	mode.Frame(kFrame, 1.0f, 0.0f, false, Mode::Pad, false);
	Check(mode.mode() == Mode::Pad, "a one-pixel jitter does not switch to the mouse");
	for (int i = 0; i < 6; ++i) mode.Frame(kFrame, 4.0f, 0.0f, false, Mode::Pad, false);
	Check(mode.mode() == Mode::Mouse, "real mouse movement switches to the mouse");
	mode.Frame(kFrame, 0.0f, 0.0f, false, Mode::Pad, true);
	Check(mode.mode() == Mode::Pad, "any pad input switches back and shows the focus");
	mode.Frame(kFrame, 0.0f, 0.0f, true, Mode::Pad, false);
	Check(mode.mode() == Mode::Mouse, "a click is mouse input");
	mode.Open(Mode::Mouse);
	Check(mode.mode() == Mode::Keyboard, "a menu never opens without a visible focus");
}

// Walks a five-row main menu exactly like the cinematic menu does, driven by simulated frames.
void TestMenuWalkthrough() {
	Input input; Focus focus; focus.Resize(5);
	auto frame = [&](Held h) { const Events e = input.Update(h, kFrame); if (e.down) focus.Move(1); if (e.up) focus.Move(-1); return e; };
	Held down; down.down = true;
	frame(down); for (int i = 0; i < 6; ++i) frame(Held{});
	Check(focus.index() == 1, "D-pad down moves to MULTIJUGADOR");
	frame(down); for (int i = 0; i < 6; ++i) frame(Held{});
	Check(focus.index() == 2, "second press moves to OPCIONES");
	Held cross; cross.confirm = true;
	Check(frame(cross).confirm, "Cross confirms OPCIONES");
	Check(!frame(cross).confirm, "holding Cross does not confirm twice");
}

// Regression for the real bug: ImGui wipes ImGuiKey_Gamepad* every frame while HasGamepad is unset, which made
// D-pad, Cross and Circle dead in every menu.
void TestImGuiGamepadKeys() {
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.DisplaySize = ImVec2(800.0f, 600.0f);
	io.DeltaTime = kFrame;
	unsigned char* pixels = nullptr; int w = 0, h = 0;
	io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
	app::input::UiPadState pad; pad.connected = true; pad.dpadDown = true; pad.confirm = true;
	app::input::FeedImGuiGamepad(pad, true, false);   // cinematic menu: ImGui navigation off
	ImGui::NewFrame();
	Check(ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown, false), "D-pad down reaches ImGui while navigation is off");
	Check(ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false), "Cross reaches ImGui while navigation is off");
	ImGui::EndFrame();
	pad.dpadDown = false; pad.confirm = false; pad.back = true;
	app::input::FeedImGuiGamepad(pad, true, false);
	ImGui::NewFrame();
	Check(ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false), "Circle reaches ImGui");
	ImGui::EndFrame();
	pad.back = false; pad.connected = false;
	app::input::FeedImGuiGamepad(pad, true, false);
	ImGui::NewFrame();
	Check(!ImGui::IsKeyDown(ImGuiKey_GamepadFaceRight), "a disconnected pad produces no keys");
	ImGui::EndFrame();
	ImGui::DestroyContext();
}


// Regression (Crear sala): the multiplayer panel drew a Selectable "CREAR SALA" and a Button "CREAR SALA" in the same
// window. Equal labels = equal ImGui ID, so the button never reported a click. Reproduces with real mouse events.
bool ClickLabelledButton(const char* selectableLabel, const char* buttonLabel) {
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.DisplaySize = ImVec2(800.0f, 600.0f);
	io.DeltaTime = kFrame;
	io.IniFilename = nullptr;
	unsigned char* pixels = nullptr; int w = 0, h = 0;
	io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
	bool clicked = false;
	ImVec2 target(0, 0);
	for (int frame = 0; frame < 8; ++frame) {
		if (frame == 3) { io.AddMousePosEvent(target.x, target.y); }
		if (frame == 4) io.AddMouseButtonEvent(0, true);
		if (frame == 5) io.AddMouseButtonEvent(0, false);
		ImGui::NewFrame();
		ImGui::SetNextWindowPos(ImVec2(0, 0));
		ImGui::SetNextWindowSize(ImVec2(500, 300));
		ImGui::Begin("w", nullptr, ImGuiWindowFlags_NoDecoration);
		ImGui::Selectable(selectableLabel, true, 0, ImVec2(90, 28));
		if (ImGui::Button(buttonLabel)) clicked = true;
		const ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
		target = ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
		ImGui::End();
		ImGui::EndFrame();
	}
	ImGui::DestroyContext();
	return clicked;
}

void TestDuplicateLabelButton() {
	Check(ClickLabelledButton("CREAR SALA##modo", "CREAR SALA##crear"), "button with its own ID receives the click");
	Check(!ClickLabelledButton("CREAR SALA", "CREAR SALA"), "documents the bug: identical labels swallow the click");
}

void TestScriptParser() {
	std::string error;
	Check(app::input::script::ValidateScript("wait 30\npress down\npress cross 6 # confirm\nshot main\nstick 0 1 5\nquit\n", error), "valid script");
	Check(app::input::script::ValidateScript("mouse 0.4 0.2\nclick\nclick 5\n", error), "mouse and click commands parse");
	Check(!app::input::script::ValidateScript("press banana\n", error), "unknown button rejected");
	Check(!app::input::script::ValidateScript("dance 4\n", error), "unknown command rejected");
}
}

int main() {
	TestEdgesAndRepeat();
	TestConfirmBackNoRepeatNoDuplicates();
	TestSwallowOnOpen();
	TestStickDigitizer();
	TestFocus();
	TestFocusRestoration();
	TestModeTracker();
	TestMenuWalkthrough();
	TestImGuiGamepadKeys();
	TestScriptParser();
	TestDuplicateLabelButton();
	if (failures == 0) std::cout << "MenuNavigationTests passed\n";
	return failures == 0 ? 0 : 1;
}
