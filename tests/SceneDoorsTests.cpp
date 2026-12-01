// Real-scene door audit (VR-DOORS-01): loads aula_informatica_calibrada.json exactly like the Quest and
// desktop clients do, builds the Bullet scene, and checks for EVERY animated door that
//   * an aimed ray finds it through the shared FindWorldTarget (same call InteractionRuntime uses),
//   * ToggleDoor + animation reaches the Open state, and
//   * the kinematic collider follows the leaf: the aimed ray no longer hits the door body afterwards.
// A door that fails here is a technical defect, not a mission-locked door.
#include "src/gameplay/interaction/InteractionQueries.h"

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
}

int main()
{
	const std::filesystem::path scenePath = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
	SceneData scene;
	std::string error;
	check(LoadSceneDataJson(scenePath, scene, error), "load the real scene: " + error);
	if (failures) return failures;

	glb::AnimatedScene animated;
	for (const SceneAnimatedObject& object : scene.animados) {
		const auto modelPath = (scenePath.parent_path() / object.modelo).lexically_normal();
		check(glb::AddAnimatedObject(animated, object.id, modelPath.string(), object.position, object.yawDegrees, error),
			"load animated object " + object.id + ": " + error);
		if (!object.animation.empty()) {
			auto* instance = glb::FindAnimatedObject(animated, object.id);
			check(instance && glb::SelectAnimation(*instance, object.animation, error), "select animation of " + object.id);
		}
	}
	if (failures) return failures;

	physics::PhysicsWorld world;
	physics::PhysicsScene physicsScene(world);
	check(physicsScene.Create(scene.objetos, animated, scene.animados, error), "create the physics scene: " + error);
	if (failures) return failures;

	std::cout << "doors in scene: " << animated.objetos.size() << '\n';
	for (std::size_t index = 0; index < animated.objetos.size(); ++index) {
		glb::AnimatedObject& door = animated.objetos[index];
		const glm::vec3 point = glb::InteractionPoint(door);
		// Aim from 1.4 m away on each side, at chest height of the door centre, toward its centre.
		const glm::vec3 offsets[] = {{1.4f, 0, 0}, {-1.4f, 0, 0}, {0, 1.4f, 0}, {0, -1.4f, 0}};
		glm::vec3 workingOrigin(0.0f), workingDirection(0.0f);
		bool found = false;
		for (const glm::vec3& offset : offsets) {
			const glm::vec3 origin = point + offset;
			const glm::vec3 direction = glm::normalize(point - origin);
			const auto target = game::interaction::FindWorldTarget(scene.objetos, physicsScene, world, animated, origin, direction);
			if (target.kind == game::interaction::WorldTargetKind::AnimatedObject && target.animatedObject == &door) {
				found = true; workingOrigin = origin; workingDirection = direction; break;
			}
		}
		check(found, "ray finds door '" + door.id + "' from at least one side within reach");
		if (!found) continue;

		check(door.estado == glb::DoorState::Closed, "door '" + door.id + "' starts closed");
		glb::ToggleDoor(door);
		for (int step = 0; step < 600; ++step) {   // 10 s at 60 Hz
			glb::UpdateAnimatedObjects(animated, 1.0f / 60.0f);
			physicsScene.SyncKinematics(animated);
			world.Update(1.0f / 60.0f);
		}
		check(door.estado == glb::DoorState::Open, "door '" + door.id + "' reaches Open after interaction");
		const auto after = game::interaction::FindWorldTarget(scene.objetos, physicsScene, world, animated, workingOrigin, workingDirection);
		check(!(after.kind == game::interaction::WorldTargetKind::AnimatedObject && after.animatedObject == &door),
			"door '" + door.id + "' no longer blocks the aimed ray once open (kinematic collider follows the leaf)");
		std::cout << "  door '" << door.id << "': detected, opened, collider moved\n";
	}

	if (failures == 0) std::cout << "SceneDoorsTests: PASS\n";
	return failures;
}
