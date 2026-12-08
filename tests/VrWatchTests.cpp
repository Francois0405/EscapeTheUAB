#include "src/vr/VrWatch.h"
#include "src/gameplay/run/RunClock.h"

#include <iostream>
#include <limits>

namespace {
int failures{};
void check(bool condition, const char* message) {
	if (!condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
}

int main() {
	using namespace vr::watch;
	ActiveDelta delta;
	game::run::Clock clock;
	clock.Start();
	check(delta.Step(99.0, true) == 0.0, "first active frame ignores prior interval");
	clock.Advance(delta.Step(99.0, true), true);
	check(clock.NightHour() == 0, "99 seconds still midnight");
	check(delta.Step(1000.0, false) == 0.0, "inactive interval ignored");
	check(delta.Step(1000.0, true) == 0.0, "resume ignores paused interval");
	int eventCount = 0;
	for (int hour = 1; hour <= 6; ++hour) {
		const int before = clock.NightHour();
		clock.Advance(delta.Step(hour == 1 ? 1.0 : 100.0, true), true);
		const int after = clock.NightHour();
		check(after == hour && CrossedHour(before, after) == hour, "one notification per hour");
		eventCount += CrossedHour(before, after) != 0;
		check(CrossedHour(after, after) == 0, "no repeated notification");
	}
	check(eventCount == 6 && clock.Elapsed() == 600.0 && clock.Overtime(), "six hours in ten active minutes");
	clock.Advance(delta.Step(200, true), true);
	check(clock.NightHour() == 6 && CrossedHour(6, clock.NightHour()) == 0, "overtime never repeats six");
	check(CrossedHour(1, 4) == 4, "only latest hour after a stall");
	delta.Reset();
	check(delta.Step(8.0, true) == 0.0, "session reset");
	check(delta.Step(-1.0, true) == 0.0 && delta.Step(std::numeric_limits<double>::quiet_NaN(), true) == 0.0, "bad time rejected");

	using vr::space::RigPose;
	const RigPose head{{0, 1.65f, 0}, {1, 0, 0, 0}};
	RigPose hand{{-0.18f, 1.43f, -0.55f}, {1, 0, 0, 0}};
	glm::mat4 panel(1), turned(1);
	check(Panel(head, hand, true, panel), "watch visible in gaze");
	check(!Panel(head, hand, false, turned), "missing controller tracking hides watch");
	check(glm::length(glm::vec3(panel[3]) - hand.position) < 0.09f, "near controller");
	check(std::abs(glm::dot(glm::vec3(panel[0]), glm::vec3(panel[1]))) < 0.0001f, "orthogonal panel basis");
	check(glm::dot(glm::vec3(panel[2]), glm::normalize(head.position - glm::vec3(panel[3]))) > 0.999f, "faces user");
	vr::space::VirtualOriginTransform origin;
	origin.orientation = glm::angleAxis(1.7f, glm::vec3(0, 1, 0));
	origin.translation = {2, 0, -5};
	const glm::vec3 offset(4, 1, 3);
	auto h = vr::space::ApplyVirtualOrigin(head, origin, offset), g = vr::space::ApplyVirtualOrigin(hand, origin, offset);
	check(Panel(h, g, true, turned), "watch still visible after artificial turn and locomotion");
	check(glm::length(glm::vec3(turned[3]) - (origin.orientation * glm::vec3(panel[3]) + origin.translation + offset)) < 0.0001f, "rig applied exactly once");
	hand.position = {0, 1.6f, 0.5f};
	check(!Panel(head, hand, true, turned), "behind user");
	hand.position = {0, 1.6f, -0.1f};
	check(!Panel(head, hand, true, turned), "too close to face");
	hand.position = {0, 1.6f, -1.5f};
	check(!Panel(head, hand, true, turned), "too far");
	hand.position = {0, 1.45f, -0.5f};
	hand.orientation = {0, 0, 0, 0};
	check(!Panel(head, hand, true, turned), "invalid pose");
	if (!failures) std::cout << "VrWatchTests: PASS\n";
	return failures != 0;
}
