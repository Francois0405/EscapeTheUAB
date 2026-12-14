#include "src/gameplay/interaction/HelpTimers.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* name)
	{
		if (!ok) { std::printf("FAIL: %s\n", name); ++failures; }
	}

	template <class Step> float Run(double seconds, Step step)
	{
		float value = 0.0f;
		for (int i = 0; i < static_cast<int>(std::lround(seconds * 10.0)); ++i) value = step(0.1f);
		return value;
	}
}

int main()
{
	{
		game::help::PieceHelp help;
		const auto search = [&](float dt) { return help.Update(true, 0, true, dt); };
		Check(Run(59.9, search) == 0.0f, "no help before the minute");
		Check(Run(0.1, search) > 0.0f, "help at 60 s");
		Check(Run(3.0, search) == 1.0f, "help fades in fully");
		Check(help.Update(true, 0, false, 0.1f) == 1.0f, "a pause keeps the state");
		Check(help.Update(true, 1, true, 0.1f) == 0.0f, "a confirmed find removes the help at once");
		const auto second = [&](float dt) { return help.Update(true, 1, true, dt); };
		Check(Run(59.8, second) == 0.0f, "the wait restarts for the remaining piece");
		Check(Run(1.0, second) > 0.0f, "help returns after another minute");
		Check(help.Update(false, 2, true, 0.1f) == 0.0f, "objective complete cancels");
	}
	{
		game::help::PieceHelp help;
		Run(120.0, [&](float dt) { return help.Update(true, 0, false, dt); });
		Check(Run(59.0, [&](float dt) { return help.Update(true, 0, true, dt); }) == 0.0f, "inactive time does not count");
		help.Reset();
		Check(Run(59.0, [&](float dt) { return help.Update(true, 0, true, dt); }) == 0.0f, "reset starts over");
		// Late joiner: one piece already confirmed, own search starts from zero.
		game::help::PieceHelp late;
		Check(late.Update(true, 1, true, 0.1f) == 0.0f, "late client starts its own search");
		// Looking or failed pickups never change the confirmed count, so the same value cannot restart the wait.
		Check(Run(60.0, [&](float dt) { return late.Update(true, 1, true, dt); }) > 0.0f, "repeated state does not restart");
	}
	{
		game::help::ExitHint hint;
		const auto inside = [&](float dt) { return hint.Update(true, true, true, dt); };
		Check(Run(44.9, inside) == 0.0f, "exit hint waits");
		Check(Run(6.0, inside) == 1.0f, "exit hint ramps up");
		Check(Run(5.0, [&](float dt) { return hint.Update(true, false, true, dt); }) == 0.0f, "opening the door removes it");
		Check(Run(60.0, inside) == 0.0f, "it does not return once the exit was found");
		hint.Reset();
		Check(Run(51.0, inside) == 1.0f, "a new game can show it again");
	}
	{
		const glm::mat4 model(1.0f);
		const glm::vec3 lo(-0.1f, -0.1f, -0.01f), hi(0.1f, 0.1f, 0.01f);
		const glm::mat4 outline = game::help::OutlineMatrix(model, lo, hi, glm::vec3(0, 0, 2));
		const glm::vec3 corner(outline * glm::vec4(hi, 1.0f));
		Check(corner.x > 0.11f && corner.y > 0.11f, "outline is wider than the piece");
		Check(corner.z < -0.0085f && corner.z >= -0.01001f, "outline lies on the far face");
	}
	{
		game::help::ChemistryHelp help;
		const auto Wait = [&](double seconds, bool solved, bool near) {
			int last = 0;
			for (int i = 0; i < static_cast<int>(seconds * 10.0); ++i)
				if (const int event = help.Update(solved, near, true, 0.1f)) last = event;
			return last;
		};
		Check(Wait(400.0, false, false) == 0, "no hints away from the bench");
		Check(Wait(74.0, false, true) == 0 && Wait(2.0, false, true) == 1, "first hint after lingering");
		Check(Wait(76.0, false, true) == 2 && Wait(76.0, false, true) == 3, "one at a time");
		Check(Wait(200.0, false, true) == 0, "no more than three");
		Check(Wait(1.0, true, false) == game::help::ChemistryHelp::kSolved && Wait(5.0, true, false) == 0, "solved once");
		help.Reset();
		Check(Wait(5.0, true, true) == 0, "a late snapshot already solved says nothing");
		for (int event = 1; event <= 3; ++event)
			Check(std::string(game::help::ChemistryHelp::Text(event)).find_first_of("0123456789") == std::string::npos, "hints give no amounts");
	}
	if (failures) return 1;
	std::puts("HelpTimers: OK");
	return 0;
}
