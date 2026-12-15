#include "src/vr/VrSprint.h"

#include <cmath>
#include <iostream>

namespace {
int failures{};
void check(bool condition, const char* message) {
	if (!condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
}

int main() {
	using namespace vr::sprint;
	State state;
	check(Step(state, false, true, 0.016f) == 1.0f, "stick pushed without L3: walking speed");
	check(Step(state, true, false, 0.016f) == 1.0f, "L3 without stick movement does not run");
	float multiplier = 1.0f;
	for (int i = 0; i < 6; ++i) multiplier = Step(state, true, true, 0.016f);
	check(multiplier > 1.0f && multiplier < kMultiplier, "the speed ramps up instead of jumping");
	for (int i = 0; i < 40; ++i) multiplier = Step(state, true, true, 0.016f);
	check(std::abs(multiplier - kMultiplier) < 1e-4f, "L3 held reaches the sprint multiplier");
	check(kMultiplier >= 1.3f && kMultiplier <= 1.5f, "VR sprint stays within 1.3-1.5x walking speed");
	multiplier = Step(state, false, true, 0.016f);
	check(multiplier < kMultiplier && multiplier > 1.0f, "releasing L3 ramps back down");
	for (int i = 0; i < 40; ++i) multiplier = Step(state, false, true, 0.016f);
	check(multiplier == 1.0f, "released L3 returns to walking speed");
	for (int i = 0; i < 40; ++i) Step(state, true, true, 0.016f);
	check(Step(state, true, false, 0.016f) == 1.0f && state.blend == 0.0f,
		"menu, pause, tracking loss, teleport or end of match drop the sprint at once");
	check(Step(state, true, true, 0.016f) < kMultiplier, "after being dropped the sprint ramps from zero again");
	State hitch;
	Step(hitch, true, true, 5.0f);
	check(hitch.blend <= 0.4f + 1e-4f, "a long frame cannot skip the ramp");
	if (failures) return 1;
	std::cout << "VrSprint: OK\n";
	return 0;
}
