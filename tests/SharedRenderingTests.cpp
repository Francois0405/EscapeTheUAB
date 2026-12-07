// Lighting and occluder data shared by desktop and Quest, checked against the REAL scene.
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"

#include <cmath>
#include <filesystem>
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
			(o.pared.presente && !o.pared.aperturas.empty()) || checkedIndex >= occluders.direct) continue;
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
	glb::AnimatedScene doors;
	const bool doorsLoaded = physics::LoadSceneAnimatedObjects(scene.animados, scenePath.parent_path(), doors, error);
	check(doorsLoaded, "load real GLB doors: " + error);
	if (failures != 0) return failures;
	const auto closed = rendering::BuildAnimatedOccluders(scene.animados, doors);
	const auto active = [](const auto& boxes) {
		return std::count_if(boxes.begin(), boxes.end(), [](const auto& box) { return box.half[3] > 0.5f; });
	};
	check(active(closed) == 20, "five moving leaves plus fifteen frame boxes fit the reserved list");
	std::size_t sectionCount = 0;
	for (const auto& object : scene.objetos) {
		if (!object.fisica.presente || !object.pared.presente || object.pared.aperturas.empty()) continue;
		std::vector<SceneWallSection> sections;
		check(GenerateWallSections(glm::abs(object.escala) * object.fisica.halfExtents,
			object.pared.aperturas, sections, error), "valid wall sections");
		sectionCount += sections.size();
	}
	check(static_cast<std::size_t>(active(occluders.block.portalWalls)) == sectionCount,
		"all aperture panels fit; no full wall across a doorway");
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

	if (failures == 0) std::cout << "SharedRenderingTests: PASS\n";
	return failures;
}
