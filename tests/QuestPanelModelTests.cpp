#include "src/gameplay/interaction/QuestPanelModel.h"

#include <cstring>
#include <iostream>

using namespace game::objectives;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cerr << "FAIL: " << msg << '\n'; ++failures; } } while (0)

int main() {
	Snapshot s;
	s.enabled = true; s.phoneRequired = true; s.phoneCollected = true; s.moved = true;
	QuestPanelInput in;
	in.rows = Build(s);
	auto model = BuildQuestPanelModel(in);
	CHECK(model.completed.size() == 2, "phone and movement are completed");
	CHECK(model.current && std::strstr(model.current, "puerta"), "the door is the current objective");
	CHECK(model.pending.empty(), "no exit objective is invented before an exit is available");
	CHECK(model.band == SanityBand::Stable && model.warnings.empty(), "healthy sanity raises no warning");

	s.puzzleAvailable = true;
	in.rows = Build(s);
	model = BuildQuestPanelModel(in);
	CHECK(model.pending.size() == 2, "puzzle objectives appear once the game exposes them");
	int total = static_cast<int>(model.completed.size() + model.pending.size() + (model.current ? 1 : 0));
	CHECK(total == static_cast<int>(in.rows.count), "the panel never adds or hides rows relative to the HUD");

	s.escapeAvailable = true;
	in.rows = Build(s);
	model = BuildQuestPanelModel(in);
	CHECK(model.pending.size() == 3, "the exit objective appears only when the game exposes a real exit");

	in.sanityPercent = 20.0f; in.interference = true; in.timerRunning = true; in.remainingSeconds = 42.2;
	model = BuildQuestPanelModel(in);
	CHECK(model.band == SanityBand::Critical && model.sanityPercent == 20, "critical band at 20 percent");
	CHECK(model.warnings.size() == 3, "sanity, interference and timer warnings");
	CHECK(model.warnings[2].find("43") != std::string::npos, "remaining time rounds up");

	in.sanityPercent = std::nanf("");
	CHECK(BuildQuestPanelModel(in).sanityPercent == 0, "invalid sanity is clamped to zero");
	Snapshot disabled;
	in.rows = Build(disabled);
	model = BuildQuestPanelModel(in);
	CHECK(model.current == nullptr && model.pending.empty() && model.completed.empty(), "disabled objectives show nothing");
	if (failures == 0) std::cout << "Quest panel model tests passed.\n";
	return failures == 0 ? 0 : 1;
}
