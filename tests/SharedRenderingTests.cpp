// Lighting and occluder data shared by desktop and Quest, checked against the REAL scene.
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/LightVisibilityBake.h"
#include "src/rendering/LightVisibilityCache.h"
#include "src/rendering/SceneLightUniforms.h"
#include "src/rendering/ServerActivity.h"
#include "src/rendering/MenuStorm.h"
#include "src/vr/QuestHeadlamp.h"
#include "src/rendering/FrustumCulling.h"
#include <algorithm>
#include <limits>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifndef ESCAPETHEUAB_SOURCE_DIR
#error "ESCAPETHEUAB_SOURCE_DIR must be defined by CMake"
#endif

namespace
{
	int failures = 0;
	void check(bool condition, const std::string& message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}
	bool near(float a, float b, float eps = 1e-4f) { return std::abs(a - b) <= eps; }
}

int main()
{
	const std::filesystem::path scenePath = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
	SceneData scene;
	std::string error;
	const bool sceneLoaded = LoadSceneDataJson(scenePath, scene, error);
	check(sceneLoaded, "load the real scene: " + error);
	if (failures) return failures;

	// Lamps: same count the desktop log reports, desktop constants, switch respected.
	std::size_t unslotted = 99;
	const auto lights = rendering::BuildSceneLights(scene.objetos, true, &unslotted);
	std::size_t declared = 0;
	for (const SceneObject& o : scene.objetos) if (o.luz.presente && o.luz.encendida) ++declared;
	std::cout << "lamps declared " << declared << ", uploaded " << lights.size() << ", without slot " << unslotted << '\n';
	check(!lights.empty(), "the classroom has scene lamps");
	check(lights.size() + unslotted == declared, "every declared lamp is either uploaded or counted as unslotted");
	check(lights.size() <= static_cast<std::size_t>(rendering::kMaxLights - rendering::kFirstSceneLightSlot), "lamps fit slots 4..16");
	for (const auto& l : lights) {
		check(l.on && near(l.position.w, 1.0f) && l.restricted && near(l.attenuation.x, 0.018f) && near(l.attenuation.y, 0.08f) && near(l.attenuation.z, 1.0f), "lamp uses the desktop point/spot/attenuation constants");
		check(near(l.spotCosCutoff, std::cos(glm::radians(68.0f))) && near(l.spotInnerCosCutoff, std::cos(glm::radians(48.0f))), "68/48 degree cone");
		check(std::abs(glm::length(l.spotDirection) - 1.0f) < 1e-3f, "unit spot direction");
	}
	// The dimmed corridor lamp must retain its authored colour and intensity scale.
	bool correctedLampFound = false;
	for (const auto& object : scene.objetos) correctedLampFound |= object.luz.presente && object.id == "obj_Prop_Light_Wide_mesa_copy_copy_copy";
	// Every uploaded lamp keeps its authored colour and brightness (looked up by id: slots follow scene order).
	for (const auto& light : lights) {
		const SceneObject* object = nullptr;
		for (const auto& candidate : scene.objetos) if (candidate.luz.presente && candidate.id == light.id) object = &candidate;
		check(object != nullptr, "an uploaded lamp belongs to a scene object: " + light.id);
		if (!object) continue;
		const bool dimmed = object->id == "obj_Prop_Light_Wide_mesa_copy_copy_copy";
		const glm::vec3 expected = object->luz.color * object->luz.intensidad * (dimmed ? .42f : 1.0f);
		check(glm::length(glm::vec3(light.diffuse) - expected) < 1e-4f,
			"authored white tint and unchanged brightness: " + object->id);
	}
	{
		// Lamps that change over time are never the ones left without a slot; the dimmest static lamps are.
		const auto has = [&](std::string_view id) { for (const auto& l : lights) if (l.id == id) return true; return false; };
		check(has("hirity_core_violet_light") && has("lab_v2_blackboard_light"), "the flickering lamps always keep a slot");
		check(!has("lab_v2_main_door_light") && !has("lab_v2_storage_door_light") && !has("lab_v2_botany_door_light"),
			"the dim warm door lights are the first to lose a slot");
		check(has("lab_v2_puzzle_light"), "the puzzle lamp keeps its slot");
	}
	check(correctedLampFound, "corrected corridor lamp present in the real scene");
	{
		// Every corridor tube lights something: slotted, or borrowing the idle general slot.
		rendering::SceneLight spill;
		const bool slotted = std::any_of(lights.begin(), lights.end(), [](const auto& l) { return l.id == rendering::kCorridorLampId; });
		check(slotted != rendering::CorridorSpillLamp(scene.objetos, true, spill), "the dimmed corridor lamp is always lit");
		check(!rendering::CorridorSpillLamp(scene.objetos, false, spill), "it follows the lamp switch");
	}

	namespace server = rendering::server_activity;
	check(near(server::FixtureScale(server::FixtureId,0),1) && near(server::FixtureScale(server::FixtureId,4.15),.24f), "SERVER fixture has isolated dimming");
	check(near(server::FixtureScale("other_lamp",4.15),1), "other lamps remain unchanged");
	{
		float lowest = 1.0f, highest = 0.0f;
		for (int i = 0; i < 4600; ++i) {
			const float level = server::FixtureScale(server::BoardLampId, i * 0.01);
			lowest = std::min(lowest, level); highest = std::max(highest, level);
			check(level >= 0.05f && level <= 1.0f, "blackboard lamp bounded");
		}
		check(lowest < 0.2f && highest == 1.0f, "the blackboard lamp visibly flickers and recovers");
		check(near(server::FixtureScale(server::BoardLampId, -1.0), 1.0f), "invalid time leaves the blackboard lamp steady");
	}
	check(server::RackLevels("obj_servers_1_copy",.5) != server::RackLevels("obj_servers_1",.5), "rack phases differ");
	check(server::RackLevels("obj_servers_1_copy",.5) != server::RackLevels("obj_servers_1_copy",1.0), "rack LEDs change with time");
	check(server::RackLevels("other",.5) == server::Steady, "other models remain unchanged");
	check(server::MaterialScale("rack_body",server::RackLevels("obj_servers_1_copy",.5)) == 1, "rack body unaffected");
	for (int i=0;i<6200;++i) {
		const double t=i*.01;
		const float level=server::FixtureScale(server::FixtureId,t);
		check(level >= .17f && level <= 1, "fixture bounded");
		for (float x : server::RackLevels("obj_servers_5",t)) check(x >= 0 && x <= 1, "LED bounded");
	}
	// The UAB sign never goes dark and never strobes (72 Hz steps over two full cycles).
	float lowest = 1.0f, step = 0.0f, previousSign = server::FixtureScale(server::SignId, 0.0);
	for (int i = 1; i <= 34 * 72; ++i) {
		const float level = server::FixtureScale(server::SignId, i / 72.0);
		lowest = std::min(lowest, level);
		step = std::max(step, std::abs(level - previousSign));
		previousSign = level;
	}
	check(lowest >= 0.4f && lowest < 0.6f, "the sign falters but stays visible");
	check(step < 0.06f, "the sign flicker is gradual");
	server::SetTime(5); check(server::Time()==5, "render clock accepts gameplay time");
	server::SetTime(0); check(server::Time()==0, "render clock resets");

	namespace storm = rendering::menu_storm;
	check(near(storm::Envelope(0), 0) && near(storm::Envelope(2.92), .5f) &&
		near(storm::Envelope(3.04), 1.0f) && near(storm::Envelope(3.4), .5f) &&
		near(storm::Envelope(3.77), 0) && near(storm::Envelope(52.04), 1.0f),
		"storm has smooth onset, decay, darkness and repeats");
	int pulses = 0;
	bool previousActive = false;
	double lastPulse = -100;
	for (int i = 0; i < 4900; ++i) {
		const double t = i * .01;
		const float strength = storm::Envelope(t);
		check(strength >= 0 && strength <= 1, "storm strength bounded");
		if (strength > 0 && !previousActive) {
			check(t - lastPulse > 9.0, "isolated strikes rather than a strobe");
			lastPulse = t;
			++pulses;
		}
		previousActive = strength > 0;
	}
	check(pulses == 4, "four irregular strikes per cycle");
	storm::Clock clock;
	for (int i = 0; i < 12; ++i) clock.Step(true, .25);
	check(clock.Step(true, .04) > .99f, "clock advances in the menu");
	check(near(clock.Step(false, .1), 0) && near(clock.Step(true, .1), 0),
		"leaving menu clears strike and resets the clock");
	check(near(clock.Step(true, 60), 0), "suspended frame cannot jump ahead to a strike");
	check(storm::VrStrength < 1 && storm::VrStrength > 0 && near(storm::GlassGlow(1), .35f),
		"VR uses lower intensity; glass glow bounded");
	check(storm::FirstSlot > 0 && storm::FirstSlot + static_cast<int>(storm::SlotCount) <= 3,
		"storm only uses the two idle slots, not the flashlight or scene lights");
	for (const auto& light : storm::Lights(scene.objetos, 0))
		check(!light.on, "no storm lights between strikes");
	check(rendering::BuildSceneLights(scene.objetos, false).empty(), "with the lamp switch off no lamp is uploaded");
	const auto fill = rendering::FillLight();
	check(fill.on && near(fill.position.w, 0.0f) && near(fill.diffuse.g, 0.15f), "fill light: cool directional from +Z");

	// Scene-wide parameters and the official fog value.
	const auto lighting = rendering::LightingFromScene(scene);
	check(near(lighting.indirectIntensity, scene.indirectIntensity) && near(lighting.fogDensity, 0.040f), "indirect values come from the scene, fog from PSX Classic");
	check(near(rendering::ShininessFromRoughness(1.0f), 4.0f) && near(rendering::ShininessFromRoughness(0.0f), 128.0f), "roughness maps to Phong shininess 4..128");
	SceneObject lamp; lamp.luz.presente = true; lamp.luz.encendida = true;
	SceneObject plain;
	check(near(rendering::LampEmissionScale(lamp, true), 1.0f) && near(rendering::LampEmissionScale(lamp, false), 0.0f) && near(rendering::LampEmissionScale(plain, false), 1.0f), "lamp emission follows the switch, other meshes always emit their own Ke");

	// Occluders: counts within the UBO capacity; every matrix maps its collider centre to the origin.
	const auto occluders = rendering::BuildOccluders(scene.objetos);
	std::cout << "occluders direct " << occluders.direct << ", indirect " << occluders.indirect << '\n';
	check(occluders.direct > 0 && occluders.direct <= rendering::kMaxDirectOccluders, "direct occluders within capacity");
	check(occluders.indirect >= 0 && occluders.indirect <= rendering::kMaxIndirectOccluders, "indirect occluders within capacity");
	int checkedIndex = 0;
	for (const SceneObject& o : scene.objetos) {
		if (!o.fisica.presente || o.fisica.tipo != physics::BodyType::Static ||
			(o.pared.presente && !o.pared.aperturas.empty()) ||
			(rendering::HasServerRoom(scene.objetos) && rendering::IsServerRoomSolidWall(o)) || checkedIndex >= occluders.direct) continue;
		const glm::mat4 objectMatrix = physics::ObjectMatrix(o);
		const glm::vec3 center = glm::vec3(objectMatrix * glm::vec4(o.fisica.desplazamiento, 1.0f));
		const glm::mat4 m = glm::make_mat4(occluders.block.direct[static_cast<std::size_t>(checkedIndex)].worldToLocal);
		const glm::vec3 local = glm::vec3(m * glm::vec4(center, 1.0f));
		check(glm::length(local) < 1e-3f, "occluder matrix maps the collider centre to the origin");
		const glm::vec3 half = glm::abs(o.escala) * o.fisica.halfExtents;
		check(near(occluders.block.direct[static_cast<std::size_t>(checkedIndex)].half[0], half.x), "occluder half size matches scale * half extents");
		++checkedIndex;
	}
	// Exercise the real aperture and all five GLB doors, including the current animation pose.
	// The slab test mirrors the GLSL portalBoxBlocks helper.
	const auto blocked = [](const auto& boxes, glm::vec3 from, glm::vec3 to) {
		const float margin = 0.005f / glm::length(to - from);
		for (const auto& box : boxes) {
			if (box.half[3] < 0.5f) break;
			const glm::mat4 inv = glm::make_mat4(box.worldToLocal);
			const glm::vec3 a(inv * glm::vec4(from, 1)), b(inv * glm::vec4(to, 1));
			const glm::vec3 ray = b - a;
			float enter = 0.0f, leave = 1.0f;
			for (int axis = 0; axis < 3; ++axis) {
				if (std::abs(ray[axis]) < 1e-7f) {
					if (std::abs(a[axis]) > box.half[axis]) { leave = -1.0f; break; }
				} else {
					const float t0 = (-box.half[axis] - a[axis]) / ray[axis];
					const float t1 = ( box.half[axis] - a[axis]) / ray[axis];
					enter = std::max(enter, std::min(t0,t1));
					leave = std::min(leave, std::max(t0,t1));
				}
			}
			if (leave > std::max(enter, margin) && leave < 1 - margin) return true;
		}
		return false;
	};
	const auto windowLights = storm::Lights(scene.objetos, 1.0f);
	const auto vrWindowLights = storm::Lights(scene.objetos, storm::VrStrength);
	for (std::size_t i = 0; i < windowLights.size(); ++i) {
		const auto& light = windowLights[i];
		const glm::vec3 origin(light.position);
		check(light.on && light.restricted && origin.x > 12.3f &&
			std::abs(std::abs(origin.y) - 6.7723f) < .01f &&
			light.spotDirection.x < -.95f, "storm light is outside the actual east window and points inward");
		const glm::vec3 throughWindow(10.0f, origin.y, origin.z - .4f);
		const glm::vec3 throughWall(11.0f, origin.y + (origin.y > 0 ? 6.0f : -6.0f), origin.z);
		check(!blocked(occluders.block.portalWalls, origin, throughWindow),
			"exterior light enters the real window aperture");
		check(blocked(occluders.block.portalWalls, origin, throughWall),
			"solid panels beside the glass block exterior light");
		check(glm::length(glm::vec3(vrWindowLights[i].diffuse) -
			glm::vec3(light.diffuse) * storm::VrStrength) < 1e-4f, "same strike, dimmer in headset");
	}
	glb::AnimatedScene doors;
	const bool doorsLoaded = physics::LoadSceneAnimatedObjects(scene.animados, scenePath.parent_path(), doors, error);
	check(doorsLoaded, "load real GLB doors: " + error);
	if (failures != 0) return failures;
	const auto closed = rendering::BuildAnimatedOccluders(scene.animados, doors);
	const auto active = [](const auto& boxes) {
		return std::count_if(boxes.begin(), boxes.end(), [](const auto& box) { return box.half[3] > 0.5f; });
	};
	std::size_t expectedAnimatedBoxes = 0;
	for (const auto& definition : scene.animados) expectedAnimatedBoxes += definition.colisionadores.size();
	check(expectedAnimatedBoxes <= closed.size() && static_cast<std::size_t>(active(closed)) == expectedAnimatedBoxes,
		"all moving leaves and frame boxes fit the reserved list");
	std::size_t sectionCount = 0;
	for (const auto& object : scene.objetos) {
		if (rendering::HasServerRoom(scene.objetos) && rendering::IsServerRoomSolidWall(object)) { ++sectionCount; continue; }
		if (!object.fisica.presente || !object.pared.presente || object.pared.aperturas.empty()) continue;
		std::vector<SceneWallSection> sections;
		check(GenerateWallSections(glm::abs(object.escala) * object.fisica.halfExtents,
			object.pared.aperturas, sections, error), "valid wall sections");
		sectionCount += sections.size();
	}
	check(static_cast<std::size_t>(active(occluders.block.portalWalls)) == sectionCount,
		"all aperture panels fit; no full wall across a doorway");
	if (rendering::HasServerRoom(scene.objetos)) {
		const glm::vec3 origin(4.16f, -4.95f, -0.36f);
		const glm::vec3 west(-0.5f, -5.0f, -2.0f), south(4.16f, -8.0f, -2.0f);
		const glm::vec3 north(3.0f, -2.0f, -2.0f), east(9.0f, -5.0f, -2.0f);
		const auto blockers = rendering::bake_detail::Gather(occluders);
		for (const auto& target : {west, south, north, east}) {
			check(blocked(occluders.block.portalWalls, origin, target), "SERVER boundary blocks direct ray");
			check(rendering::bake_detail::DirectBlocked(blockers, origin, target), "SERVER boundary blocks baked direct light");
			check(rendering::bake_detail::BounceBlocked(blockers, origin, target), "SERVER boundary blocks baked bounce");
		}
		check(!blocked(occluders.block.portalWalls, origin, glm::vec3(4.16f, -5.4f, -2.3f)), "SERVER interior remains lit");
		check(std::any_of(lights.begin(), lights.end(), [](const auto& l) { return l.id == "hirity_core_violet_light"; }),
			"SERVER violet fixture retains its direct-light slot");
	}
	for (auto& door : doors.objetos) {
		const glm::vec3 mid = door.position + glm::vec3(0,0,1.05f);
		const glm::vec3 across = glm::vec3(glm::rotate(glm::mat4(1), glm::radians(door.yawDegrees),
			glm::vec3(0,0,1)) * glm::vec4(0,1,0,0));
		const glm::vec3 a = mid - across, b = mid + across;
		check(blocked(closed, a, b), door.id + " closed blocks through doorway");
		check(!blocked(occluders.block.portalWalls, a, b), door.id + " aperture itself remains clear");
		const auto& animation = door.modelo->animaciones[door.animationIndex];
		glb::ApplyAnimation(door.pose, animation, animation.duracion);
		const auto open = rendering::BuildAnimatedOccluders(scene.animados, doors);
		check(!blocked(open, a, b), door.id + " open lets light through doorway");
		glb::RestoreRestPose(*door.modelo, door.pose);
		const auto restored = rendering::BuildAnimatedOccluders(scene.animados, doors);
		check(blocked(restored, a, b), door.id + " closing restores occlusion");
	}
	check(active(rendering::BuildAnimatedOccluders(scene.animados, {})) == 0,
		"an empty animation scene clears old door shadows");
	for (const auto& object : scene.objetos) {
		if (object.id.starts_with("laberinto_sala3_pared_"))
			check(object.material.textura.find("dark_brick_wall_diff_1k.jpg") != std::string::npos,
				"maze wall uses the matching dark brick: " + object.id);
	}

	// Dynamic objects never occlude.
	SceneObject dynamic; dynamic.fisica.presente = true; dynamic.fisica.tipo = physics::BodyType::Dynamic; dynamic.escala = glm::vec3(1.0f); dynamic.fisica.halfExtents = glm::vec3(1.0f);
	check(rendering::BuildOccluders({dynamic}).direct == 0, "dynamic bodies are not occluders");

	// The flashlight list is independent from the original first-12 list.
	// More than 24 distant/facing-away lamps must not hide a nearby book or door.
	std::vector<physics::CollisionBox> boxes(30);
	for (auto& box : boxes) {
		box.pose.position = glm::vec3(3.0f, 4.0f, 0.0f);
		box.halfExtents = glm::vec3(0.15f);
	}
	physics::CollisionBox book;
	book.tipo = physics::BodyType::Dynamic;
	book.pose.position = glm::vec3(1.0f, 0.0f, 0.0f);
	book.halfExtents = glm::vec3(0.1f, 0.15f, 0.025f);
	boxes.push_back(book);
	physics::CollisionBox door = book;
	door.tipo = physics::BodyType::Kinematic;
	door.pose.position = glm::vec3(2.0f, 0.0f, 0.0f);
	boxes.push_back(door);
	physics::CollisionBox enclosing = book;
	enclosing.pose.position = glm::vec3(0.0f);
	boxes.push_back(enclosing);
	const auto selected = rendering::BuildFlashlightOccluders(boxes, glm::vec3(0.0f), glm::vec3(1,0,0));
	check(near(selected[0].half[2], 0.025f) && selected[0].half[3] == 1.0f &&
		glm::length(glm::vec3(glm::make_mat4(selected[0].worldToLocal) * glm::vec4(book.pose.position,1))) < 1e-3f,
		"flashlight prioritizes nearby moving book and ignores box containing eye");
	check(glm::length(glm::vec3(glm::make_mat4(selected[1].worldToLocal) * glm::vec4(door.pose.position,1))) < 1e-3f,
		"flashlight includes moving door");
	const auto empty = rendering::BuildFlashlightOccluders({}, glm::vec3(0.0f), glm::vec3(1,0,0));
	check(empty[0].half[3] == 0.0f, "empty list clears previous handheld shadows");

	// The lamp follows the same rigid centre pose for both eyes, including physical
	// pitch, artificial turns and movement in current scene coordinates.
	{
		using namespace vr::headlamp;
		using namespace vr::space;
		check(Active(true,true,false,true,true), "headlamp defaults on in tracked gameplay");
		check(!Active(false,true,false,true,true) && !Active(true,false,false,true,true) &&
			!Active(true,true,true,true,true) && !Active(true,true,false,false,true) &&
			!Active(true,true,false,true,false), "preference, menus, invalid tracking and focus disable headlamp");
		const glm::mat4 gameToXr = GameToXrAtSpawn(scene.spawn.pies, scene.spawn.direccion);
		const glm::mat4 xrToGame = glm::inverse(gameToXr);
		const RigPose raw{{.37f,1.64f,-.2f},glm::angleAxis(glm::radians(-35.0f),glm::vec3(1,0,0))};
		VirtualOriginTransform rig;
		ApplyVirtualTurn(rig,raw.position,glm::radians(90.0f));
		const RigPose head = ApplyVirtualOrigin(raw,rig,glm::vec3(2,0,-6));
		const auto light = Build(head,xrToGame,true);
		const auto off = Build(head,xrToGame,false);
		check(light.on && !off.on && light.restricted && light.spotInnerCosCutoff > light.spotCosCutoff, "single directional spot lamp with soft edges");
		check(glm::length(glm::vec3(gameToXr*light.position) -
			(head.position + head.orientation*glm::vec3(0,.055f,0))) < 1e-4f,
			"headlamp origin tracks the virtual centre of head after locomotion");
		check(glm::length(glm::mat3(gameToXr)*light.spotDirection -
			head.orientation*glm::vec3(0,0,-1)) < 1e-4f,
			"headlamp forward tracks yaw and pitch without using eye cameras");
		check(!Build({head.position,glm::quat(0,0,0,0)},xrToGame,true).on &&
			!Build({glm::vec3(std::numeric_limits<float>::quiet_NaN()),head.orientation},xrToGame,true).on,
			"degenerate/invalid head poses never enable a light");
		const glm::vec3 origin(light.position), forward(light.spotDirection);
		const glm::mat4 vp = ShadowProjection(origin, forward);
		const auto clip = [&](float distance) { return vp * glm::vec4(origin + forward * distance, 1); };
		const auto center = clip(2.0f);
		check(near(center.x / center.w,0) && near(center.y / center.w,0), "headlamp projection follows the actual head pose");
		check(near(clip(ShadowNear).z / clip(ShadowNear).w,-1,0.001f) &&
			near(clip(ShadowFar).z / clip(ShadowFar).w,1,0.001f), "shadow projection maps depth to the configured near/far range");
		const glm::vec3 side = glm::normalize(glm::cross(forward,glm::vec3(0,0,1)));
		const glm::vec4 edge = vp * glm::vec4(origin + forward * 2.0f +
			side * (2.0f * std::tan(glm::radians(34.0f))),1);
		check(std::abs(edge.x / edge.w) < 1.0f && std::abs(edge.y / edge.w) < 1.0f, "shadow projection covers outer beam");
		const glm::vec3 lo(-.2f), hi(.2f);
		check(!BoxOutsideFrustum(vp,glm::translate(glm::mat4(1),origin + forward*2.0f),lo,hi) &&
			BoxOutsideFrustum(vp,glm::translate(glm::mat4(1),origin - forward*2.0f),lo,hi) &&
			BoxOutsideFrustum(vp,glm::translate(glm::mat4(1),origin + forward*(ShadowFar+2.0f)),lo,hi),
			"geometry culling retains near blockers and rejects behind/out of range objects");
		for (const glm::vec3 direction : {glm::vec3(0,0,1),glm::vec3(0,0,-1)}) {
			const auto vertical = ShadowProjection(origin,direction) * glm::vec4(origin+direction*2.0f,1);
			check(near(vertical.x/vertical.w,0) && near(vertical.y/vertical.w,0),
				"vertical head poses have a finite shadow projection");
		}
	}
	{	// Baked lamp visibility: same occluder rules as the shader, folded into a grid.
		using namespace rendering;
		rendering::SceneLight lamp;
		lamp.position = {0.0f, 0.0f, 3.0f, 1.0f};
		lamp.diffuse = {1.0f, 1.0f, 1.0f, 1.0f};
		lamp.attenuation = {0.018f, 0.08f, 1.0f};
		lamp.restricted = true;
		lamp.spotDirection = {0.0f, 0.0f, -1.0f};
		lamp.spotCosCutoff = std::cos(glm::radians(68.0f));
		lamp.spotInnerCosCutoff = std::cos(glm::radians(48.0f));
		lamp.on = true;
		lamp.id = "test_lamp";
		OccluderSet set;
		set.block.direct[0] = MakePortalOccluder(glm::translate(glm::mat4(1.0f), glm::vec3(1.2f, 0.0f, 1.5f)), glm::vec3(0.1f, 5.0f, 2.0f));
		set.direct = 1;
		set.block.indirect[0] = set.block.direct[0];
		set.indirect = 1;
		const LightVisibilityGrid grid = BakeLightVisibility(set, {lamp}, 0.25f);
		check(grid.valid && grid.lampCount == 1, "baking one lamp yields a valid grid");
		const auto texel = [&](const glm::vec3& p, int channel) {
			const glm::ivec3 i = glm::ivec3(glm::floor((p - grid.origin) / grid.voxel));
			if (glm::any(glm::lessThan(i, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(i, grid.dim))) return -1.0f;
			const std::size_t at = ((static_cast<std::size_t>(i.z) * grid.dim.y + i.y) * grid.dim.x + i.x) * 4 + static_cast<std::size_t>(channel % 4);
			return grid.texels[static_cast<std::size_t>(channel / 4)][at] / 255.0f;
		};
		check(texel({-1.0f, 0.0f, 0.5f}, 0) > 0.99f, "baked: open floor under the cone sees the lamp");
		check(texel({2.0f, 0.0f, 0.5f}, 0) < 0.01f, "baked: a point behind a wall box is shadowed");
		const auto bounceAt = [&](const glm::vec3& p) {
			const glm::ivec3 c = grid.bounceDim();
			const glm::ivec3 i = glm::ivec3(glm::floor((p - grid.origin) / (2.0f * grid.voxel)));
			if (glm::any(glm::lessThan(i, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(i, c))) return -1.0f;
			return grid.bounce[0][((static_cast<std::size_t>(i.z) * c.y + i.y) * c.x + i.x) * 4] / 255.0f;
		};
		check(grid.dim.x % 2 == 0 && grid.dim.y % 2 == 0 && grid.dim.z % 2 == 0, "fine grid dimensions are even (bounce grid spans the same box)");
		check(bounceAt({-1.0f, 0.0f, 0.5f}) > 0.0f, "baked: unit-luminance bounce reaches the open floor near the lamp");
		check(bounceAt({2.0f, 0.0f, 0.5f}) < bounceAt({-1.0f, 0.0f, 0.5f}), "baked: bounce is weaker behind the wall");
		check(grid.ChannelOf(LampGeometryKey(lamp)) == 0, "the lamp is found by id + geometry");
		{ rendering::SceneLight moved = lamp; moved.position.x += 0.01f; check(grid.ChannelOf(LampGeometryKey(moved)) == -1, "a moved lamp has no baked channel (exact path)"); }
		{ rendering::SceneLight renamed = lamp; renamed.id = "other"; check(grid.ChannelOf(LampGeometryKey(renamed)) == -1, "a lamp with another id has no baked channel"); }
		{ rendering::SceneLight dimmed = lamp; dimmed.diffuse *= 0.1f; dimmed.on = false; check(grid.ChannelOf(LampGeometryKey(dimmed)) == 0, "colour, intensity and on/off do not change the lamp identity"); }
		check(BakeLightVisibility(set, {}).valid == false, "no lamps, no grid");

		// Real scene: the grid must cover the lamps and respect the voxel budget.
		const auto realLights = BuildDeclaredLamps(scene.objetos);
		const auto begin = std::chrono::steady_clock::now();
		const LightVisibilityGrid real = BakeLightVisibility(BuildOccluders(scene.objetos), realLights);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		std::cout << "baked grid " << real.dim.x << 'x' << real.dim.y << 'x' << real.dim.z << " voxel " << real.voxel << " m in " << ms << " ms\n";
		check(real.valid && real.lampCount == static_cast<int>(std::min<std::size_t>(realLights.size(), kBakedLampChannels)), "real scene bakes every slotted lamp");
		check(static_cast<std::size_t>(real.dim.x) * real.dim.y * real.dim.z <= 1500000u, "real scene grid stays within the voxel budget");
		for (std::size_t k = 0; k < realLights.size() && k < static_cast<std::size_t>(kBakedLampChannels); ++k)
		{
			const glm::vec3 below = glm::vec3(realLights[k].position) + glm::vec3(0.0f, 0.0f, -1.2f);
			const glm::ivec3 i = glm::ivec3(glm::floor((below - real.origin) / real.voxel));
			const std::size_t at = ((static_cast<std::size_t>(i.z) * real.dim.y + i.y) * real.dim.x + i.x) * 4 + k % 4;
			check(real.texels[k / 4][at] > 0, "a lamp is visible 1.2 m below itself in the real scene");
		}
	}
	{	// Persistent cache of the baked grid: key stability, round trip and rejection of damaged files.
		using namespace rendering;
		const auto lights = BuildDeclaredLamps(scene.objetos);
		const OccluderSet occluders = BuildOccluders(scene.objetos);
		const std::uint64_t key = LightVisibilityKey(occluders, lights);
		check(key == LightVisibilityKey(BuildOccluders(scene.objetos), BuildDeclaredLamps(scene.objetos)), "cache key is deterministic");
		auto varied = lights;
		varied[0].diffuse *= 0.05f; varied[1].on = !varied[1].on; varied[2].diffuse.r = 0.0f;
		check(key == LightVisibilityKey(occluders, varied), "cache key ignores colour, intensity and on/off (blackouts and flicker never rebake)");
		auto moved = lights; moved[1].position.x += 0.5f;
		check(key != LightVisibilityKey(occluders, moved), "cache key changes when a lamp moves");
		auto renamed = lights; renamed[1].id += "_x";
		check(key != LightVisibilityKey(occluders, renamed), "cache key changes when a lamp is renamed");
		auto fewer = lights; fewer.erase(fewer.begin() + 3);   // a baked channel (the 17th lamp has none)
		check(key != LightVisibilityKey(occluders, fewer), "cache key changes when a lamp is removed");
		OccluderSet shifted = occluders; shifted.block.direct[0].half[0] += 0.1f;
		check(key != LightVisibilityKey(shifted, lights), "cache key changes with the geometry");
		// Channels follow lamp identity: deleting lamp 0 leaves every other lamp's key valid for the OLD grid.
		const LightVisibilityGrid baseGrid = BakeLightVisibility(occluders, lights);
		bool identity = baseGrid.valid;
		for (std::size_t k = 0; k < lights.size() && k < static_cast<std::size_t>(kBakedLampChannels); ++k)
			identity = identity && baseGrid.ChannelOf(LampGeometryKey(lights[k])) == static_cast<int>(k);
		check(identity, "every declared lamp finds its own channel");
		check(baseGrid.ChannelOf(LampGeometryKey(lights[1])) == 1 && baseGrid.ChannelOf(LampGeometryKey(moved[1])) == -1,
			"after deleting lamp 0 the others keep their channels; a moved lamp loses its channel");

		const LightVisibilityGrid& grid = baseGrid;
		const std::filesystem::path dir = std::filesystem::temp_directory_path() / "escapetheuab_lightvis_test";
		std::filesystem::remove_all(dir);
		check(SaveLightVisibility(dir, key, grid), "cache file is written");
		LightVisibilityGrid loaded;
		check(LoadLightVisibility(dir, key, loaded) && loaded.dim == grid.dim && loaded.voxel == grid.voxel &&
			loaded.origin == grid.origin && loaded.lampCount == grid.lampCount && loaded.texels == grid.texels &&
			loaded.bounce == grid.bounce && loaded.lampKeys == grid.lampKeys,
			"cache round trip is bit-exact");
		LightVisibilityGrid other;
		check(!LoadLightVisibility(dir, key + 1, other) && !other.valid, "a different key never loads");
		const std::filesystem::path file = dir / LightVisibilityFileName(key);
		const auto size = std::filesystem::file_size(file);
		{	// flip one data byte
			std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
			f.seekp(static_cast<std::streamoff>(size / 2)); char c = 0; f.read(&c, 1); f.seekp(static_cast<std::streamoff>(size / 2)); c = static_cast<char>(c ^ 0x5A); f.write(&c, 1);
		}
		LightVisibilityGrid damaged;
		check(!LoadLightVisibility(dir, key, damaged) && !damaged.valid, "a corrupted cache file is rejected");
		check(SaveLightVisibility(dir, key, grid), "cache file is rewritten after corruption");
		std::filesystem::resize_file(file, size - 7);
		check(!LoadLightVisibility(dir, key, damaged), "a truncated cache file is rejected");
		{	// absurd dimensions must be refused before any allocation
			SaveLightVisibility(dir, key, grid);
			std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
			const std::int32_t huge = 2000000000; f.seekp(24); f.write(reinterpret_cast<const char*>(&huge), sizeof(huge));
		}
		check(!LoadLightVisibility(dir, key, damaged), "a header with absurd dimensions is rejected");
		std::filesystem::remove_all(dir);
	}
	if (failures == 0) std::cout << "SharedRenderingTests: PASS\n";
	return failures;
}
