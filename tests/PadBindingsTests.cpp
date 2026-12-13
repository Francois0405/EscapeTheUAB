// The controller guide, the prompts and the tests share one binding table (PadBindings.h).
#include "src/app/input/GamepadInput.h"
#include "src/app/input/PadBindings.h"
#include "src/ui/DualShockGuide.h"

#include <cmath>
#include <iostream>
#include <set>
#include <string>

namespace {
int failures = 0;
void Check(bool ok, const char* what) { if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; } }
bool Contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
}

int main() {
	using namespace app::input;
	std::set<int> controls; std::set<std::string> prompts;
	for (const PadBinding& b : Bindings()) {
		controls.insert(static_cast<int>(b.control));
		prompts.insert(b.prompt);
		Check(b.anchorX > 0.0f && b.anchorX < 1.0f && b.anchorY > 0.0f && b.anchorY < 1.0f, "anchor lies inside the picture");
		Check(b.guide && b.guide[0] != '\0' && b.prompt && b.prompt[0] != '\0', "labels are not empty");
	}
	Check(controls.size() == Bindings().size(), "every control appears exactly once");
	Check(prompts.size() == Bindings().size(), "prompt names are unique");
	// The guide text of every control the game uses starts with (or contains) the name the prompts use.
	for (const PadBinding& b : Bindings())
		if (b.used) Check(Contains(b.guide, b.prompt), "guide label mentions the prompt name");
	Check(!Binding(PadControl::ShouldersUnused).used, "L1/R1/L2 are marked unused");

	// Prompts follow the table when the pad is the last device used, and stay untouched otherwise.
	SetLastInputWasGamepadForTesting(false);
	Check(FormatPrompt("Pulsa E para interactuar") == "Pulsa E para interactuar", "keyboard prompts are unchanged");
	SetLastInputWasGamepadForTesting(true);
	const std::string use = FormatPrompt("Pulsa E para interactuar");
	Check(Contains(use, Binding(PadControl::Square).prompt), "interaction prompt names Square");
	Check(Contains(FormatPrompt("[F] linterna"), Binding(PadControl::Triangle).prompt), "flashlight prompt names Triangle");
	Check(Contains(FormatPrompt("MOVIL RECOGIDO | Pulsa F para encender la linterna"),
		Binding(PadControl::Triangle).prompt), "phone pickup notification adapts flashlight hint to DS4");
	Check(Contains(FormatPrompt("Mantén E: cargar | Suelta E: lanzar"), Binding(PadControl::R2).prompt), "throw prompt names R2");
	Check(!Contains(FormatPrompt("Mantén E: cargar | Suelta E: lanzar"), "Xbox"), "never Xbox names");

	// Label spreading keeps order and the minimum gap, inside the picture.
	std::vector<float> ys{100.0f, 105.0f, 108.0f, 300.0f};
	ui::SpreadLabels(ys, 30.0f, 50.0f, 400.0f);
	for (std::size_t i = 1; i < ys.size(); ++i) Check(ys[i] - ys[i - 1] >= 29.999f, "labels keep the minimum gap");
	Check(ys.front() >= 50.0f && ys.back() <= 400.0f, "labels stay within bounds");
	std::vector<float> crowded{390.0f, 395.0f, 399.0f};
	ui::SpreadLabels(crowded, 30.0f, 50.0f, 400.0f);
	Check(crowded.back() <= 400.0f && crowded.front() >= 50.0f && crowded[1] - crowded[0] >= 29.999f, "labels pushed up from the bottom edge");

	if (failures == 0) std::cout << "PadBindingsTests passed\n";
	return failures == 0 ? 0 : 1;
}
