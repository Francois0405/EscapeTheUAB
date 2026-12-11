// Real-scene door audit (VR-DOORS-01): loads aula_informatica_calibrada.json exactly like the Quest and
// desktop clients do, builds the Bullet scene, and checks for EVERY animated door that
//   * aiming at the edge allows the shared gameplay input to open and close it, and
//   * the kinematic collider follows the leaf: the original ray clears while the door is open.
// A door that fails here is a technical defect, not a mission-locked door.
#include "src/gameplay/interaction/InteractionQueries.h"
#include "src/gameplay/interaction/InteractionRuntime.h"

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
	check(physics::LoadSceneAnimatedObjects(scene.animados, scenePath.parent_path(), animated, error),
		"load the animated scene: " + error);
	if (failures) return failures;

	physics::PhysicsWorld world;
	auto physicsScene = std::make_unique<physics::PhysicsScene>(world);
	check(physicsScene->Create(scene.objetos, animated, scene.animados, error), "create the physics scene: " + error);
	if (failures) return failures;

	using namespace game::interaction;
	netgame::NetworkGame network;
	std::unique_ptr<netgame::GlbDoors> networkDoors;
	InteractionTarget interactionTarget;
	bool charging = false;
	float chargeSeconds = 0.0f;
	const bool debugPanels = false;
	glm::vec3 leafOrigin(0.0f), leafDirection(0.0f);
	const InteractionContext context{
		scene.objetos, nullptr, nullptr, physicsScene, world, network, animated, networkDoors,
		interactionTarget, charging, chargeSeconds, debugPanels,
		[] { return true; }, [] { return false; }, [] { return false; },
		[&](glm::vec3& origin, glm::vec3& direction) { origin = leafOrigin; direction = leafDirection; },
		[] { return 0.0; }, {}, {}, {}, {}
	};
	auto runAnimation = [&] {
		for (int step = 0; step < 600; ++step) {
			glb::UpdateAnimatedObjects(animated, 1.0f / 60.0f);
			physicsScene->SyncKinematics(animated);
			world.Update(1.0f / 60.0f);
		}
	};

	auto aimAtLeaf = [&](glb::AnimatedObject& door, glm::vec3& origin, glm::vec3& direction) {
		for (const auto& data : scene.animados) {
			if (data.id != door.id) continue;
			for (const auto& collider : data.colisionadores) {
				if (collider.tipo != physics::BodyType::Kinematic) continue;
				const int node = glb::FindNodeByName(*door.modelo, collider.nodo);
				if (node < 0) continue;
				const glm::mat4 transform = glb::ObjectBaseMatrix(door) * glb::YUpToZUpMatrix() *
					glb::NodeWorldMatrix(*door.modelo, door.pose, node);
				// Aim at the leaf near an edge, not at the stationary centre of the model.
				for (float side : {1.0f, -1.0f}) {
					const glm::vec3 point = glm::vec3(transform * glm::vec4(collider.desplazamiento +
						glm::vec3(-0.65f * collider.halfExtents.x, 0.6f * collider.halfExtents.y, 0.0f), 1.0f));
					direction = -side * glm::normalize(glm::vec3(transform[2]));
					origin = point - 0.35f * direction;
					const auto body = world.BodyAtRayEnd(origin, direction, glb::RADIO_INTERACCION);
					if (physicsScene->AnimatedObjectOfBody(body) == &door - animated.objetos.data()) return true;
				}
			}
		}
		return false;
	};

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
			const auto target = game::interaction::FindWorldTarget(scene.objetos, *physicsScene, world, animated, origin, direction);
			if (target.kind == game::interaction::WorldTargetKind::AnimatedObject && target.animatedObject == &door) {
				found = true; workingOrigin = origin; workingDirection = direction; break;
			}
		}
		check(found, "ray finds door '" + door.id + "' from at least one side within reach");
		if (!found) continue;

		check(door.estado == glb::DoorState::Closed, "door '" + door.id + "' starts closed");
		const bool closedLeafHit = aimAtLeaf(door, leafOrigin, leafDirection);
		check(closedLeafHit, "the closed leaf of '" + door.id + "' is within reach");
		if (!closedLeafHit) continue;
		// The axis-aligned search ray can graze the static frame (it also belongs to the door), e.g. a door whose
		// frame posts lie along X. The leaf ray is the one that must clear when the door opens.
		workingOrigin = leafOrigin; workingDirection = leafDirection;
		UpdateInteractionTarget(context, true);
		check(interactionTarget.objetoAnimado == &door && interactionTarget.accion == InteractionAction::Open,
			"aiming near the edge of '" + door.id + "' offers Open");
		HandleInteractInput(context);
		runAnimation();
		check(door.estado == glb::DoorState::Open, "door '" + door.id + "' reaches Open after gameplay input");
		const auto after = world.BodyAtRayEnd(workingOrigin, workingDirection, glb::RADIO_INTERACCION);
		check(physicsScene->AnimatedObjectOfBody(after) != static_cast<int>(index),
			"door '" + door.id + "' clears the original ray when opened");

		const bool openLeafHit = aimAtLeaf(door, leafOrigin, leafDirection);
		check(openLeafHit, "the open leaf of '" + door.id + "' is within reach");
		if (!openLeafHit) continue;
		UpdateInteractionTarget(context, true);
		check(interactionTarget.objetoAnimado == &door && interactionTarget.accion == InteractionAction::Close,
			"aiming at the moved leaf of '" + door.id + "' offers Close");
		HandleInteractInput(context);
		runAnimation();
		check(door.estado == glb::DoorState::Closed, "door '" + door.id + "' reaches Closed after gameplay input");
		const auto restored = world.BodyAtRayEnd(workingOrigin, workingDirection, glb::RADIO_INTERACCION);
		check(physicsScene->AnimatedObjectOfBody(restored) == static_cast<int>(index),
			"door '" + door.id + "' blocks the original ray again when closed");
		std::cout << "  door '" << door.id << "': opened, collider moved, closed\n";
	}

	if (failures == 0) std::cout << "SceneDoorsTests: PASS\n";
	return failures;
}
