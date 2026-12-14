#include "src/vr/VrWatch.h"
#include "src/vr/VrWristDevices.h"
#include "src/vr/QuestAccentLighting.h"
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
	// Scene coordinates (Z up) and XR forward (-Z) agree for all spawn headings.
	const glm::vec3 feet(-3.75f, -16.7f, -3.05f);
	for (const glm::vec3 direction : {glm::vec3(0, 1, -0.85f), glm::vec3(1, 0, 0),
		glm::vec3(0, -1, 0), glm::vec3(-1, 0, 0), glm::vec3(1, 1, 0)}) {
		const glm::mat4 transform = vr::space::GameToXrAtSpawn(feet, direction);
		const glm::vec3 forward = glm::normalize(glm::mat3(transform) * glm::vec3(direction.x, direction.y, 0));
		check(glm::length(forward - glm::vec3(0, 0, -1)) < 0.0001f, "spawn look maps to OpenXR forward");
		check(glm::length(glm::vec3(transform * glm::vec4(feet, 1)) - glm::vec3(0, -1.7f, 0)) < 0.0001f, "feet retain spawn and eye height");
		check(glm::length(glm::vec3(transform * glm::vec4(feet + glm::vec3(0, 0, 1.7f), 1))) < 0.0001f, "spawn eye is origin");
		check(glm::length(glm::mat3(transform) * glm::vec3(0, 0, 1) - glm::vec3(0, 1, 0)) < 0.0001f, "world stays upright");
	}
	const glm::mat4 classroom = vr::space::GameToXrAtSpawn(feet, {0, 0.705f, -0.85f});
	const glm::vec3 board = glm::vec3(classroom * glm::vec4(-2.15f, -7.2057f, -1.57f, 1));
	check(board.z < 0 && std::abs(board.x / board.z) < 0.2f, "classroom board is in front of spawn");
	for (const float yaw : {0.0f, 1.57f, -1.57f, 3.14159f}) {
		vr::space::VirtualOriginTransform rig;
		const RigPose tracked{{0.25f, 0.13f, -0.17f}, glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(0.35f, glm::vec3(1, 0, 0))};
		const RigPose controller{{0.4f, -0.1f, -0.6f}, {1, 0, 0, 0}};
		const auto h0 = vr::space::ApplyVirtualOrigin(tracked, rig, glm::vec3(0));
		const auto c0 = vr::space::ApplyVirtualOrigin(controller, rig, glm::vec3(0));
		check(vr::space::AlignSpawnHeading(rig, tracked), "valid tracked heading aligned");
		const auto h1 = vr::space::ApplyVirtualOrigin(tracked, rig, glm::vec3(0));
		const auto c1 = vr::space::ApplyVirtualOrigin(controller, rig, glm::vec3(0));
		check(glm::length(vr::space::HorizontalHeadForward(h1.orientation) - glm::vec3(0, 0, -1)) < 0.0001f, "arbitrary initial headset yaw corrected");
		check(glm::length(h1.position - h0.position) < 0.0001f, "alignment preserves head position");
		check(std::abs(glm::length(c1.position - h1.position) - glm::length(c0.position - h0.position)) < 0.0001f, "hands retain relative distance");
		check(std::abs((h0.orientation * glm::vec3(0, 0, -1)).y - (h1.orientation * glm::vec3(0, 0, -1)).y) < 0.0001f, "physical pitch preserved");
	}
	{
		using namespace vr::accent;
		Bounds bounds({1,0,0});
		check(!bounds.Finish(true).Valid(), "empty bounds have no fixture");
		for (float x : {3.95f,4.05f}) for (float y : {5.5f,6.5f}) for (float z : {-3.0f,-.5f})
			bounds.Include({x,y,z});
		const auto door = bounds.Finish(true);
		check(door.Valid() && glm::length(door.top - glm::vec3(4,6,-.5f)) < .001f &&
			std::abs(door.height-2.5f)<.001f && std::abs(door.halfWidth-.5f)<.001f, "door wash follows frame");
		std::vector<FixtureVertex> vertices;
		AppendFixtures(vertices,door);
		check(vertices.size()==144, "door has two small physical lights");
		bool front=false, back=false;
		for (const auto& v : vertices) {
			front |= v.position.x > door.top.x+.1f; back |= v.position.x < door.top.x-.1f;
			check(v.position.z>door.top.z && v.board==0, "door fixtures above lintel and steady");
		}
		check(front && back,"both sides of door have fixtures");
		const auto board = bounds.Finish(false);
		vertices.clear(); AppendFixtures(vertices,board);
		check(vertices.size()==72 && std::count_if(vertices.begin(),vertices.end(),[](auto v){return v.board==1;})==36,
			"board diffuser flickers while housing stays steady");
		for (const auto& v : vertices) check(v.position.x>board.top.x && v.position.z>board.top.z,"board fixture stays above and in front");
		check(BoardIntensity(0)==1 && BoardIntensity(4.45)<.33f && BoardIntensity(10.55)<.50f &&
			BoardIntensity(13.0)==1, "two distinct gradual ballast dips");
		float prev=1;
		for (int frame=0;frame<72*26;++frame) {
			const float level=BoardIntensity(frame/72.0);
			check(level>=.309f && level<=1 && std::abs(level-prev)<.04f,"flicker remains gradual and nonzero");
			prev=level;
		}
	}
	{
		namespace w = vr::wrist;
		float trackingGrace = 0.0f;
		check(w::HudPanelVisible(true, true, true, 0.016f, trackingGrace) && trackingGrace > 0.29f,
			"wrist panel visibility suppresses the matching HUD fallback");
		check(w::HudPanelVisible(true, false, false, 0.016f, trackingGrace),
			"brief tracking loss keeps wrist/HUD mode stable");
		check(!w::HudPanelVisible(true, false, true, 0.016f, trackingGrace) && trackingGrace == 0.0f,
			"tracked but unreadable wrist immediately enables the HUD fallback");
		check(!w::HudPanelVisible(false, true, true, 0.016f, trackingGrace) && trackingGrace == 0.0f,
			"disabling wrist mode clears the grace and keeps the HUD available");
		RigPose wrist{{-.10f, 1.48f, -.55f}, glm::angleAxis(1.570796f, glm::vec3(1,0,0))};
		glm::mat4 left(1), right(1);
		check(w::Panel(head,wrist,true,w::Anchor::Joint,false,left),"dorsal wrist raised in gaze");
		check(glm::length(glm::vec3(left[3])-wrist.position)<.06f,"panel follows real wrist joint");
		auto palm=wrist; palm.orientation=glm::angleAxis(-1.570796f,glm::vec3(1,0,0));
		check(!w::Panel(head,palm,true,w::Anchor::Joint,false,right),"palm facing user does not activate");
		check(!w::Panel(head,wrist,false,w::Anchor::Joint,true,right),"lost hand never retains stale panel");
		check(w::Panel(head,palm,true,w::Anchor::Controller,false,right),"tracked controller fallback");
		auto distant=wrist; distant.position={0,1.65f,-.95f};
		check(!w::Panel(head,distant,true,w::Anchor::Joint,false,right) &&
			w::Panel(head,distant,true,w::Anchor::Joint,true,right),"distance hysteresis");
		auto other=wrist; other.position.x=.11f;
		check(w::Panel(head,other,true,w::Anchor::Joint,false,right),"right wrist available");
		bool showLeft=true,showRight=true;
		w::Separate(head,left,left,showLeft,showRight);
		check(showLeft && !showRight,"overlapping devices never stack");
		other.position.x=.20f; wrist.position.x=-.20f; wrist.position.y=other.position.y=1.55f;
		check(w::Panel(head,wrist,true,w::Anchor::Joint,false,left) &&
			w::Panel(head,other,true,w::Anchor::Joint,false,right),"both wrists can be raised");
		showLeft=showRight=true; w::Separate(head,left,right,showLeft,showRight);
		check(showLeft && showRight,"separated devices stay visible");
		const auto worldHead=vr::space::ApplyVirtualOrigin(head,origin,offset);
		const auto worldWrist=vr::space::ApplyVirtualOrigin(wrist,origin,offset);
		check(w::Panel(worldHead,worldWrist,true,w::Anchor::Joint,false,right) &&
			glm::length(glm::vec3(right[3])-(origin.orientation*glm::vec3(left[3])+origin.translation+offset))<.0001f,
			"wrist panel follows virtual turning and movement exactly once");
		using game::objectives::Id;
		game::objectives::Snapshot s;
		s.enabled = s.moved = s.doorOpened = s.puzzleAvailable = true;
		const auto mission = [&] { return w::Current(game::objectives::Build(s), false); };
		check(std::string_view(mission().title) == "Completa el puzle" && mission().tracked == 1, "puzzle is first and no later step is listed");
		s.puzzleSolved = true;
		check(mission().completed == 1 && mission().tracked == 2, "reward step appears once the puzzle is solved");
		s.keyCollected = true; s.chemistryAvailable = true; s.broomAvailable = false;
		check(std::string_view(mission().title) == "Prepara la mezcla", "collected key leads to the locked chemistry room");
		s.chemistrySolved = true;
		check(std::string_view(mission().title) == "Recoge la tarjeta", "mixture reward is the next mission");
		s.keycardCollected = true; s.broomAvailable = true;
		check(std::string_view(mission().title) == "Encuentra la escoba", "broom mission waits for the card");
		check(w::Current(game::objectives::Build({}), true).tracked == 0, "no state, no fabricated steps");
		for (auto mask:w::Digits) check(mask>0 && mask<=0x7f,"seven segment mask in range");
		check(w::Digits[0]==0x3f && w::Digits[1]==6 && w::Digits[8]==0x7f,"digital glyphs correct");
	}
	if (!failures) std::cout << "VrWatchTests: PASS\n";
	return failures != 0;
}
