#include "src/vr/VrImmersiveUi.h"
#include "src/vr/VrWatch.h"
#include "src/vr/VrWatchModel.h"
#include "src/vr/VrWristDevices.h"
#include "src/vr/QuestAccentLighting.h"
#include "src/gameplay/run/RunClock.h"

#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>

namespace {
int failures{};
void check(bool condition, const char* message) {
	if (!condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
}

// Offline preview input for tools/quest_watch_preview.py: the same mesh and screen the headset draws.
void Dump(const char* path) {
	using namespace vr::watch;
	std::ofstream out(path);
	for (const auto& v : BuildMesh()) out << "v " << v.position.x << ' ' << v.position.y << ' ' << v.position.z << ' '
		<< v.normal.x << ' ' << v.normal.y << ' ' << v.normal.z << ' ' << v.color.r << ' ' << v.color.g << ' ' << v.color.b << ' ' << v.color.a << '\n';
	for (const auto& q : ScreenQuads({2, 437, false, 68, 84, false, true})) {
		const float x[]{q.x0 * kScreenPixelToMeter, q.x1 * kScreenPixelToMeter}, y[]{-q.y0 * kScreenPixelToMeter, -q.y1 * kScreenPixelToMeter};
		out << "q " << x[0] << ' ' << y[0] << ' ' << x[1] << ' ' << y[1] << ' ' << kScreenZ << ' '
			<< q.color.r << ' ' << q.color.g << ' ' << q.color.b << '\n';
	}
}

int main(int argc, char** argv) {
	if (argc == 3 && std::strcmp(argv[1], "--dump") == 0) { Dump(argv[2]); return 0; }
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
		RigPose wrist{{-.10f, 1.48f, -.55f}, glm::angleAxis(1.570796f, glm::vec3(1,0,0))};
		glm::mat4 left(1), right(1);
		check(w::Panel(head,wrist,true,w::Anchor::Joint,false,left),"dorsal wrist raised in gaze");
		{
			// V7.2: hand-fixed panel. Parallel to the back of the hand, clear of the hand, same frame at any tilt.
			const glm::quat g = glm::normalize(wrist.orientation);
			const glm::vec3 dorsal = g * glm::vec3(0,1,0);
			check(std::abs(glm::dot(glm::vec3(left[2]), dorsal) - 1.0f) < 1e-4f, "panel lies parallel to the back of the hand");
			check(std::abs(glm::dot(glm::vec3(left[3]) - wrist.position, dorsal) - w::kPanelDorsalOffset) < 1e-4f,
				"panel floats the authored distance above the wrist");
			check(w::kPanelDorsalOffset >= .08f && w::kPanelDorsalOffset <= .12f, "panel is separated from the hand but not far away");
			// Tilt the hand upwards and sideways: the panel moves rigidly with it (never a head billboard).
			for (const float degrees : {0.0f, 15.0f, 30.0f, 45.0f, 60.0f, 90.0f}) {
				for (const glm::vec3 axis : {glm::vec3(1,0,0), glm::vec3(0,0,1), glm::normalize(glm::vec3(1,0,1))}) {
					RigPose tilted = wrist;
					tilted.orientation = glm::angleAxis(glm::radians(degrees), axis) * wrist.orientation;
					// Reach it from the eyes: put the head where it looks straight at the tilted panel's face.
					const glm::quat t = glm::normalize(tilted.orientation);
					const glm::vec3 d = t * glm::vec3(0,1,0);
					glm::mat4 panel(1);
					RigPose eye{tilted.position + d * .45f, glm::quatLookAt(-d, t * glm::vec3(0,0,-1))};
					if (!w::Panel(eye,tilted,true,w::Anchor::Joint,false,panel)) continue;   // not facing the eyes: no panel
					check(std::abs(glm::dot(glm::vec3(panel[2]), d) - 1.0f) < 1e-4f, "panel stays parallel to the back of the hand when tilted");
					// Hand envelope in hand space: palm and fingers on the distal side (-Z), thin box around the joint.
					const glm::mat4 toHand = glm::inverse(glm::mat4(glm::vec4(t * glm::vec3(1,0,0),0), glm::vec4(d,0),
						glm::vec4(t * glm::vec3(0,0,1),0), glm::vec4(tilted.position,1)));
					for (const glm::vec2 corner : {glm::vec2(-.067f,-.03f), glm::vec2(.067f,-.03f), glm::vec2(-.067f,.03f), glm::vec2(.067f,.03f), glm::vec2(0,0)}) {
						const glm::vec3 p = glm::vec3(toHand * (panel * glm::vec4(corner.x, corner.y, 0, 1)));
						check(p.y > .06f, "panel stays above the knuckles and fingers at every wrist tilt");
					}
				}
			}
			// Forearm (radius 4 cm, axis leaving the wrist towards the elbow) for the usual wrist extension range.
			for (const float degrees : {0.0f, 15.0f, 30.0f, 45.0f}) {
				const float a = glm::radians(degrees);
				const glm::vec3 f(0, std::sin(a), std::cos(a));
				for (const glm::vec2 corner : {glm::vec2(-.03f,0.0f), glm::vec2(.03f,0.0f), glm::vec2(0,.03f), glm::vec2(0,-.03f)}) {
					// panel point in hand space: (x across, y dorsal offset, z along the forearm; up = -z)
					const glm::vec3 p(corner.x, w::kPanelDorsalOffset, w::kPanelProximalOffset - corner.y);
					const float along = std::max(0.0f, glm::dot(p, f));
					check(glm::length(p - f * along) > .04f, "the forearm does not reach the panel up to 45 degrees of wrist extension");
				}
			}
		}
		auto palm=wrist; palm.orientation=glm::angleAxis(-1.570796f,glm::vec3(1,0,0));
		check(!w::Panel(head,palm,true,w::Anchor::Joint,false,right),"palm facing user does not activate");
		check(!w::Panel(head,wrist,false,w::Anchor::Joint,true,right),"lost hand never retains stale panel");
		// Right grip pose: back of the hand is +X. Held to aim (identity) it must stay closed.
		RigPose controller{{.12f, 1.50f, -.50f}, {1,0,0,0}};
		check(!w::Panel(head,controller,true,w::Anchor::Controller,false,right),"aiming controller never opens the mission");
		controller.orientation = glm::angleAxis(-1.570796f, glm::vec3(0,1,0));   // +X towards the eyes
		check(w::Panel(head,controller,true,w::Anchor::Controller,false,right),"rolled controller wrist opens the mission");
		auto distant=wrist; distant.position={0,1.65f,-.95f};
		check(!w::Panel(head,distant,true,w::Anchor::Joint,false,right) &&
			w::Panel(head,distant,true,w::Anchor::Joint,true,right),"distance hysteresis");
		const auto worldHead=vr::space::ApplyVirtualOrigin(head,origin,offset);
		const auto worldWrist=vr::space::ApplyVirtualOrigin(wrist,origin,offset);
		check(w::Panel(worldHead,worldWrist,true,w::Anchor::Joint,false,right) &&
			glm::length(glm::vec3(right[3])-(origin.orientation*glm::vec3(left[3])+origin.translation+offset))<.0001f,
			"wrist panel follows virtual turning and movement exactly once");
		using game::objectives::Id;
		game::objectives::Snapshot s;
		s.enabled = s.moved = s.doorOpened = s.puzzleAvailable = true;
		s.hiddenPieces = 2; s.foundPieces = 1;
		check(w::Current(s).id == Id::Pieces && w::Current(s).progress == "Encontradas: 1/2", "counted mission shows its progress");
		s.foundPieces = 2;
		check(std::string_view(w::Current(s).title) == "Completa el puzle" && w::Current(s).progress.empty(), "only the active mission");
		s.puzzleSolved = true;
		check(w::Current(s).id == Id::Key, "reward step appears once the puzzle is solved");
		s.keyCollected = true; s.chemistryAvailable = true; s.broomAvailable = false;
		check(std::string_view(w::Current(s).title) == "Prepara la mezcla", "collected key leads to the locked chemistry room");
		s.chemistrySolved = true;
		check(std::string_view(w::Current(s).title) == "Recoge la tarjeta", "mixture reward is the next mission");
		s.keycardCollected = true; s.broomAvailable = true;
		check(std::string_view(w::Current(s).title) == "Encuentra la escoba", "broom mission waits for the card");
	}
	{
		// Physical watch mesh: light, closed around the wrist, right size, sound normals.
		const auto mesh = BuildMesh();
		check(!mesh.empty() && mesh.size() % 3 == 0 && mesh.size() / 3 < 2000, "watch stays under 2000 triangles");
		glm::vec3 lo(1), hi(-1);
		bool sound = true;
		for (const auto& v : mesh) {
			lo = glm::min(lo, v.position); hi = glm::max(hi, v.position);
			sound = sound && std::abs(glm::length(v.normal) - 1.0f) < 1e-3f && v.color.a >= 0 && v.color.a <= 1;
		}
		check(sound, "unit normals and bounded self light");
		const glm::vec3 size = hi - lo;
		check(size.x > .040f && size.x < .060f && size.y > .055f && size.y < .070f && size.z > .050f && size.z < .065f,
			"realistic wrist watch dimensions");
		check(lo.z < -kWristHalfDepth && hi.y > kWristHalfWidth, "strap goes all the way round the wrist");
		check(kScreenZ > kGlassZ && kScreenZ < kBezelZ, "screen sits above the glass and inside the bezel");
		std::size_t covering = 0;   // nothing of the body may stick out over the screen
		for (const auto& v : mesh) covering += v.position.z > kScreenZ && std::abs(v.position.x) < kScreenHalfX - 1e-4f &&
			std::abs(v.position.y) < kScreenHalfY - .002f;
		check(covering == 0, "screen is not occluded by the case");

		// Mounting: the model follows the wrist rigidly and never turns towards the head.
		const RigPose wrist{{-.15f, 1.3f, -.4f}, glm::angleAxis(.7f, glm::normalize(glm::vec3(.3f, 1, .2f)))};
		for (const bool joint : {true, false}) {
			glm::mat4 world(1), moved(1);
			check(Mount(wrist, joint, world), "mounts on a tracked pose");
			check(std::abs(glm::determinant(glm::mat3(world)) - 1.0f) < 1e-4f, "rigid right handed transform");
			check(glm::length(glm::vec3(world[3]) - wrist.position) < .11f, "never floats away from the hand");
			const glm::quat turn = glm::angleAxis(1.9f, glm::normalize(glm::vec3(1, .4f, -.6f)));
			RigPose turned = wrist; turned.orientation = turn * wrist.orientation;
			check(Mount(turned, joint, moved), "mounts after a wrist turn");
			check(glm::length(glm::vec3(moved[2]) - turn * glm::vec3(world[2])) < 1e-4f &&
				glm::length(glm::vec3(moved[0]) - turn * glm::vec3(world[0])) < 1e-4f, "screen turns exactly with the wrist");
			RigPose broken = wrist; broken.orientation = {0, 0, 0, 0};
			check(!Mount(broken, joint, moved), "no pose, no watch");
		}
		glm::mat4 jointWorld(1);
		Mount({{0, 0, 0}, {1, 0, 0, 0}}, true, jointWorld);
		check(glm::vec3(jointWorld[2]).y > .99f && glm::vec3(jointWorld[0]).z < -.99f && jointWorld[3].z > 0,
			"hand joint: screen on the back of the hand, reading towards the fingers, behind the joint");

		// Left grip pose per the OpenXR specification: +X is normal to the palm, away from it on the left hand,
		// so the back of the left hand (where the screen goes) is -X.
		glm::mat4 gripWorld(1);
		Mount({{0, 0, 0}, {1, 0, 0, 0}}, false, gripWorld);
		check(glm::vec3(gripWorld[2]).x < -.99f && gripWorld[3].y > 0 && gripWorld[3].z > 0,
			"left grip: screen on the back of the hand, watch towards the forearm");

		// Backlight only when actually consulted.
		glm::mat4 world(1);
		const RigPose raised{{-.05f, 1.50f, -.40f}, glm::angleAxis(1.570796f, glm::vec3(1, 0, 0))};
		Mount(raised, true, world);
		check(Consulting(head, world, false), "screen lights when looked at");
		Mount({raised.position, glm::angleAxis(-1.570796f, glm::vec3(1, 0, 0))}, true, world);
		check(!Consulting(head, world, true), "palm up: screen not consulted");
		Mount({{-.3f, 1.0f, .2f}, raised.orientation}, true, world);
		check(!Consulting(head, world, true), "hands lowered: not consulted");

		// Screen contents stay inside the glass and follow the authoritative values.
		const ScreenState base{2, 437, false, 68, 84, false, true};
		const auto quads = ScreenQuads(base);
		bool inside = !quads.empty();
		for (const auto& q : quads) inside = inside && q.x1 > q.x0 && q.y1 > q.y0 && q.x0 >= -kScreenPixelsX / 2 - .01f &&
			q.x1 <= kScreenPixelsX / 2 + .01f && q.y0 >= -kScreenPixelsY / 2 - .01f && q.y1 <= kScreenPixelsY / 2 + .01f;
		check(inside, "every screen element inside the screen");
		const auto differs = [&](ScreenState other) {
			const auto b = ScreenQuads(other);
			if (b.size() != quads.size()) return true;
			for (std::size_t i = 0; i < b.size(); ++i)
				if (b[i].color != quads[i].color || b[i].x1 != quads[i].x1) return true;
			return false;
		};
		for (ScreenState other : {ScreenState{3, 437, false, 68, 84, false, true}, ScreenState{2, 436, false, 68, 84, false, true},
			ScreenState{2, 437, false, 68, 43, false, true}, ScreenState{2, 437, false, 68, 84, true, true},
			ScreenState{2, 437, false, 68, 84, false, false}, ScreenState{2, 437, true, 68, 84, false, true}})
			check(differs(other), "a changed value changes the screen");
		check(base == base && !(base == ScreenState{}), "rebuild only on change");
	}
	{
		using namespace vr::immersive;
		const auto old = ResolveTextPrefs(false, true, true);
		check(!old.subtitles && !old.captions, "defaults written by older builds do not bring text back");
		const auto chosen = ResolveTextPrefs(true, true, false);
		check(chosen.subtitles && !chosen.captions, "an explicit choice is kept");
		const auto none = ResolveTextPrefs(true, {}, {});
		check(!none.subtitles && !none.captions, "immersive by default");
	}
	if (!failures) std::cout << "VrWatchTests: PASS\n";
	return failures != 0;
}
