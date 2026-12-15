// Real-scene door audit (VR-DOORS-01): loads aula_informatica_calibrada.json exactly like the Quest and
// desktop clients do, builds the Bullet scene, and checks for EVERY animated door that
//   * aiming at the edge allows the shared gameplay input to open and close it, and
//   * the kinematic collider follows the leaf: the original ray clears while the door is open.
// A door that fails here is a technical defect, not a mission-locked door.
#include "src/gameplay/interaction/InteractionQueries.h"
#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/app/GameplayRun.h"
#include "src/app/adapters/EditedPhysics.h"
#include "src/networking/session/NetworkSessionRuntime.h"
#include "src/rendering/AccentSurfaces.h"

#include <cmath>
#include <filesystem>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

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
	class PassiveTransport final : public net::ITransport
	{
	public:
		bool Start() override { return true; }
		void Stop() override {}
		void Poll(std::vector<net::TransportEvent>&, int timeoutMs) override
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(timeoutMs));
		}
		void Send(net::LinkId, uint8_t, bool, const std::vector<uint8_t>&) override {}
		void Broadcast(uint8_t, bool, const std::vector<uint8_t>&) override {}
		void Disconnect(net::LinkId) override {}
	};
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

	// The lamp over the SERVER sign clears it and stays under the ceiling; other doors keep their height.
	const auto sceneObject = [&scene](const std::string& id) -> const SceneObject* {
		for (const auto& object : scene.objetos) if (object.id == id) return &object;
		return nullptr;
	};
	const SceneObject* sign = sceneObject("hirity_core_server_sign");
	const SceneObject* frontWall = sceneObject("hirity_core_front_wall");
	check(sign && frontWall, "SERVER sign and wall exist");
	for (const auto& door : animated.objetos) {
		const auto surface = rendering::accent::DoorSurface(door);
		if (!surface.Valid()) continue;
		std::vector<vr::accent::FixtureVertex> housing;
		vr::accent::AppendFixtures(housing, surface);
		float low = 1e9f, high = -1e9f;
		for (const auto& vertex : housing) { low = std::min(low, vertex.position.z); high = std::max(high, vertex.position.z); }
		if (door.id == rendering::accent::kSignDoorId && sign && frontWall) {
			check(low > sign->position.z + 0.21f + 0.05f, "the lamp clears the SERVER sign");
			check(high < frontWall->position.z + std::abs(frontWall->escala.z) - 0.05f, "the lamp stays below the ceiling");
		}
		else check(high < door.position.z + 2.3f, "doors without a sign keep their lamp: " + door.id);
	}

	// Puzzle 1 rests on the teacher's desk, turned towards the students, pieces on top of it.
	const SceneObject* board = sceneObject("obj_tauler");
	const SceneObject* desk = sceneObject("mesa_control_sur");
	check(board && desk, "board and teacher desk exist");
	if (board && desk) {
		const float deskTop = desk->position.z +
			(desk->fisica.desplazamiento.z + desk->fisica.halfExtents.z) * std::abs(desk->escala.z);
		check(std::abs(board->position.z - 0.0255f - deskTop) < 0.005f, "the board sits on the desk top");
		check(std::abs(board->position.y - desk->position.y) < 0.05f && std::abs(board->position.x - desk->position.x) < 0.5f,
			"the board is over the teacher desk");
		// Fully supported: the 1.05 m board stays inside the enlarged top.
		const float deskHalfX = desk->fisica.halfExtents.x * std::abs(desk->escala.x);
		const float deskHalfY = desk->fisica.halfExtents.y * std::abs(desk->escala.y);
		check(std::abs(board->position.x - desk->position.x) + 0.525f <= deskHalfX &&
			std::abs(board->position.y - desk->position.y) + 0.525f <= deskHalfY, "the board does not overhang the desk");
		// The reference portrait shares the desk without covering the board or floating.
		const SceneObject* photo = sceneObject("obj_cuadroPuzle1");
		check(photo != nullptr, "reference portrait exists");
		if (photo) {
			const float half = 2.1f * photo->escala.x;
			check(photo->position.x - half > board->position.x + 0.525f, "the portrait stays beside the board");
			check(photo->position.x + half < desk->position.x + deskHalfX &&
				std::abs(photo->position.y - desk->position.y) < deskHalfY, "the portrait is on the desk");
			check(photo->position.z > deskTop && photo->position.z - deskTop < 0.22f, "the portrait rests on the top");
		}
		const SceneObject* logo = sceneObject("obj_logo_uab_aula");
		check(logo && logo->position.x < 7.66f && logo->position.x > 7.62f, "the logo stands just off the classroom wall");
		for (int i = 1; i <= 15; ++i) {
			const SceneObject* piece = sceneObject("obj_pieza" + std::to_string(i));
			check(piece && std::abs(piece->position.x - board->position.x) < 0.55f &&
				std::abs(piece->position.y - board->position.y) < 0.55f && piece->position.z > board->position.z,
				"piece on the board: " + std::to_string(i));
		}
	}

	using namespace game::interaction;
	using namespace game::inventory;
	auto networkDoors = std::make_unique<netgame::GlbDoors>(animated);
	netgame::NetworkGame network([](const netgame::NetworkConfig&) { return std::make_unique<PassiveTransport>(); });
	InteractionTarget interactionTarget;
	bool charging = false;
	float chargeSeconds = 0.0f;
	const bool debugPanels = false;
	bool xrRunning = false;
	KeyInventory inventory;
	std::vector<EventType> feedback;
	bool unlockFeedbackBeforeOpening = false;
	bool foundLockedDoor = false;
	std::vector<glm::vec3> doorHits;
	glm::vec3 leafOrigin(0.0f), leafDirection(0.0f);
	const InteractionContext context{
		scene.objetos, nullptr, nullptr, physicsScene, world, network, animated, networkDoors,
		interactionTarget, charging, chargeSeconds, debugPanels,
		[] { return true; }, [] { return false; }, [&] { return xrRunning; },
		[&](glm::vec3& origin, glm::vec3& direction) { origin = leafOrigin; direction = leafDirection; },
		[] { return 0.0; }, {}, {}, {}, {}, nullptr, {}, &inventory,
		[&](EventType event) {
			feedback.push_back(event);
			if (event == EventType::DoorUnlocked)
				unlockFeedbackBeforeOpening = interactionTarget.objetoAnimado->estado == glb::DoorState::Closed;
		},
		[&](const glm::vec3& hit) { doorHits.push_back(hit); }
	};
	auto waitForNetwork = [&] {
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (network.IsConnecting() && std::chrono::steady_clock::now() < deadline) {
			network.Update(0.0, nullptr);
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	};
	auto runAnimation = [&] {
		for (int step = 0; step < 600; ++step) {
			glb::UpdateAnimatedObjects(animated, 1.0f / 60.0f);
			physicsScene->SyncKinematics(animated);
			world.Update(1.0f / 60.0f);
		}
	};
	int waterIndex = -1;
	for (std::size_t i = 0; i < scene.objetos.size(); ++i)
		if (scene.objetos[i].id == "obj_water") { waterIndex = static_cast<int>(i); break; }
	bool testedHeldWaterDoor = false;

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
					const auto ignoredBody = physicsScene->HasGrab()
						? physicsScene->BodyOfObject(physicsScene->GrabbedObject()) : physics::CuerpoInvalido;
					const auto body = world.BodyAtRayEnd(origin, direction, glb::RADIO_INTERACCION,
						nullptr, ignoredBody);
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
		if (!testedHeldWaterDoor && door.id != kLockedDoorId) {
			testedHeldWaterDoor = true;
			const bool waterHeld = waterIndex >= 0 &&
				physicsScene->HoldDynamicObject(waterIndex, leafOrigin, leafDirection);
			check(waterHeld, "the water object can be held for the door interaction test");
			if (waterHeld) {
				UpdateInteractionTarget(context, true);
				check(interactionTarget.accion == InteractionAction::Open &&
					interactionTarget.objetoAnimado == &door,
					"holding obj_water still offers Open when aiming at a door");
				HandleInteractInput(context);
				check(door.estado == glb::DoorState::Opening &&
					physicsScene->HasGrab() && physicsScene->GrabbedObject() == waterIndex && !charging,
					"E opens the door without throwing or dropping obj_water");
				runAnimation();
				check(door.estado == glb::DoorState::Open, "the door opens while obj_water remains held");
				check(aimAtLeaf(door, leafOrigin, leafDirection), "the open leaf can be targeted while holding obj_water");
				UpdateInteractionTarget(context, true);
				check(interactionTarget.accion == InteractionAction::Close &&
					interactionTarget.objetoAnimado == &door,
					"holding obj_water still offers Close when aiming at an open door");
				HandleGamepadInteractInput(context);
				check(door.estado == glb::DoorState::Closing && physicsScene->HasGrab() &&
					physicsScene->GrabbedObject() == waterIndex,
					"gamepad interaction closes the door without dropping obj_water");
				runAnimation();
				check(door.estado == glb::DoorState::Closed, "the door closes while obj_water remains held");
				physicsScene->ReleaseGrab();
				if (charging) CancelThrowCharge(context);
				if (door.estado == glb::DoorState::Open) {
					glb::ToggleDoor(door);
					runAnimation();
				}
			}
		}
		UpdateInteractionTarget(context, true);
		if (door.id == kLockedDoorId) {
			foundLockedDoor = true;
			check(interactionTarget.objetoAnimado == &door && interactionTarget.accion == InteractionAction::UseLockedDoor &&
				interactionTarget.texto != "[E] Abrir", "the locked door does not offer Open");
			// Frame N identified the leaf. Before E is handled (same event poll) the player turns towards the
			// adjacent wall: the label must stay where frame N hit the leaf, not follow the new gaze.
			const glm::vec3 frameOrigin = leafOrigin, frameDirection = leafDirection;
			const glm::vec3 expectedHit = frameOrigin + glm::normalize(frameDirection) * interactionTarget.distancia;
			const float turn = glm::radians(70.0f);
			leafDirection = glm::vec3(frameDirection.x * std::cos(turn) - frameDirection.y * std::sin(turn),
				frameDirection.x * std::sin(turn) + frameDirection.y * std::cos(turn), frameDirection.z);
			const glm::vec3 turnedHit = leafOrigin + glm::normalize(leafDirection) * interactionTarget.distancia;
			doorHits.clear();
			HandleInteractInput(context);
			check(doorHits.size() == 1 && glm::distance(doorHits[0], expectedHit) < 1.0e-3f &&
				glm::distance(doorHits[0], turnedHit) > 0.05f,
				"the label anchor is the hit of the query that identified the leaf, not of the gaze after turning");
			leafDirection = frameDirection;
			const auto denial = inventory.PopEvent();
			check(door.estado == glb::DoorState::Closed && feedback == std::vector{EventType::DoorDenied} &&
				denial && denial->type == EventType::DoorDenied && denial->position == point,
				"pressing E without the key preserves the closed leaf and emits denial at the door");

			inventory.CollectKey(glm::vec3(0.0f));
			inventory.PopEvent();
			UpdateInteractionTarget(context, true);
			check(interactionTarget.accion == InteractionAction::UseLockedDoor, "the key can be used at the locked door");
		} else {
			check(interactionTarget.objetoAnimado == &door && interactionTarget.accion == InteractionAction::Open,
				"aiming near the edge of '" + door.id + "' offers Open");
		}
		HandleInteractInput(context);
		if (door.id == kLockedDoorId) {
			const auto unlocked = inventory.PopEvent();
			check(door.estado == glb::DoorState::Opening && inventory.Items().empty() && unlockFeedbackBeforeOpening &&
				feedback == std::vector{EventType::DoorDenied, EventType::DoorUnlocked} &&
				unlocked && unlocked->type == EventType::DoorUnlocked && unlocked->position == point,
				"a single press unlocks, consumes the key, calls feedback before opening and emits one event");
		}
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
		if (door.id == kLockedDoorId) {
			check(aimAtLeaf(door, leafOrigin, leafDirection), "aim at the unlocked closed door");
			UpdateInteractionTarget(context, true);
			check(interactionTarget.accion == InteractionAction::Open, "a used key keeps the door unlocked");
			HandleInteractInput(context);
			check(door.estado == glb::DoorState::Opening && !inventory.PopEvent(), "reopening needs no new key or unlock event");
			inventory.CollectKey(glm::vec3(0.0f));
			check(inventory.Items().empty() && !inventory.PopEvent(), "the used reward cannot be collected again");
			runAnimation();
			check(door.estado == glb::DoorState::Open, "restart begins with the unlocked door fully open");

			glb::ToggleDoor(door);
			runAnimation();
			inventory.Reset();
			feedback.clear();
			const auto checkUnrestricted = [&](const InteractionContext& bindings, bool opensLocally) {
				interactionTarget = FindInteractionTarget(bindings);
				check(interactionTarget.accion == InteractionAction::Open, "mode offers normal Open without a key");
				HandleInteractInput(bindings);
				check(door.estado == (opensLocally ? glb::DoorState::Opening : glb::DoorState::Closed) &&
					feedback.empty() && !inventory.PopEvent(), "mode follows normal door authority without lock feedback");
				if (opensLocally) glb::ToggleDoor(door);
				runAnimation();
			};
			// The lock is part of the shared game state: it applies to the desktop, to the Quest/OpenXR trigger
			// path (which reaches the same Interact entry point) and to both LAN roles.
			const auto checkLocked = [&](const InteractionContext& bindings, const std::string& mode, bool opensLocally) {
				inventory.Reset();
				feedback.clear();
				interactionTarget = FindInteractionTarget(bindings);
				check(interactionTarget.accion == InteractionAction::UseLockedDoor, mode + " offers the locked-door action");
				HandleInteractInput(bindings);
				check(door.estado == glb::DoorState::Closed && feedback == std::vector{EventType::DoorDenied} &&
					inventory.PopEvent(), mode + " cannot open the locked door without the key");
				inventory.PopEvent();
				feedback.clear();
				inventory.CollectKey(glm::vec3(0.0f));
				inventory.PopEvent();
				interactionTarget = FindInteractionTarget(bindings);
				HandleInteractInput(bindings);
				if (opensLocally) {
					check(door.estado == glb::DoorState::Opening && inventory.Items().empty() &&
						feedback == std::vector{EventType::DoorUnlocked}, mode + " opens with the key and spends it once");
					runAnimation();
					glb::ToggleDoor(door);
					runAnimation();
				} else {
					// A client only asks: the leaf waits for the host and the key stays until the host confirms.
					check(door.estado == glb::DoorState::Closed && inventory.Items().size() == 1,
						mode + " sends the request and waits for the host");
				}
				inventory.Reset();
				feedback.clear();
			};
			xrRunning = true;
			interactionTarget = FindInteractionTarget(context);
			UpdateInteractionTarget(context, true);
			HandleInteractInput(context);
			check(interactionTarget.accion == InteractionAction::None && door.estado == glb::DoorState::Closed &&
				feedback.empty(), "desktop XR trigger retains the existing cached-target behavior");
			checkLocked(context, "Quest/OpenXR", true);
			xrRunning = false;
			auto questContext = context;
			questContext.keyInventory = nullptr;
			checkUnrestricted(questContext, true);
			for (const auto role : {net::Role::Host, net::Role::Client}) {
				netgame::NetworkConfig config;
				config.rol = role;
				config.host = "127.0.0.1";
				check(network.Start(config, "door_test", networkDoors.get(), glm::vec3(100.0f)), "start simulated LAN role");
				waitForNetwork();
				check(network.IsActive(), "simulated LAN role is active");
				if (network.IsActive())
					checkLocked(context, role == net::Role::Host ? "LAN host" : "LAN client", role == net::Role::Host);
				network.Stop();
			}
		}
		std::cout << "  door '" << door.id << "': opened, collider moved, closed\n";
	}
	check(testedHeldWaterDoor, "at least one unlocked door is tested while holding obj_water");
	check(foundLockedDoor, "the real scene includes the tested locked door");
	auto* door = glb::FindAnimatedObject(animated, kLockedDoorId);
	const auto hiriti = std::find_if(scene.objetos.begin(), scene.objetos.end(), [](const SceneObject& item) { return item.id == "hiriti"; });
	check(door && hiriti != scene.objetos.end(), "find the lab door and movable blocker in the real scene");
	if (failures != 0) return failures;
	const int hiritiIndex = static_cast<int>(hiriti - scene.objetos.begin());
	const glm::vec3 inside = door->position - glm::vec3(1.0f, 0.0f, 0.0f);
	glb::ToggleDoor(*door);
	runAnimation();
	check(world.CreatePlayerBody(inside), "place the player beyond the open door");
	check(physicsScene->HoldDynamicObject(hiritiIndex, inside, glm::vec3(1.0f, 0.0f, 0.0f)), "hold a dynamic object before editing");
	std::vector<std::string> objectIds;
	for (const auto& object : scene.objetos) objectIds.push_back(object.id);
	const auto rebuildPhysics = [&](std::string& message, bool authority) {
		auto rebuilt = std::make_unique<physics::PhysicsScene>(world);
		if (!rebuilt->Create(scene.objetos, animated, scene.animados, message, authority)) return false;
		physicsScene = std::move(rebuilt);
		return true;
	};
	check(app::RebuildEditedPhysics(physicsScene, world, scene.objetos, objectIds,
		[&] { return rebuildPhysics(error, true); }), "rebuild physics on leaving the editor");
	check(door->estado == glb::DoorState::Open && glm::distance(world.PlayerFeetPosition(), inside) < 0.001f &&
		physicsScene->GrabbedObject() == hiritiIndex, "editor exit keeps the door open, capsule in place and the grab on the replacement body");
	physicsScene->ReleaseGrab();

	auto puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
	check(puzzle->iniciar() && puzzle->resolverDeveloper() && puzzle->llaveDisponible(), "solve the puzzle before LAN");
	const int keyIndex = puzzle->keyObjectIndex();
	inventory.CollectKey(inside);

	netgame::session::SessionRuntimeState sessionState;
	const netgame::session::SessionContext sessionContext{
		.sceneObjects = scene.objetos, .physicsScene = physicsScene, .physicsWorld = world,
		.session = network, .animatedObjects = animated, .networkDoors = networkDoors, .state = sessionState,
		.eyePosition = [] { return glm::vec3(100.0f); }, .viewForward = [] { return glm::vec3(1.0f, 0.0f, 0.0f); },
		.sceneName = [] { return "door_test"; },
		.rebuildPhysics = [&](std::string& message, bool authority) {
			// Same contract as the application adapter: the puzzle is rebuilt on the new scene with its state.
			const auto saved = puzzle->estado();
			if (!rebuildPhysics(message, authority)) return false;
			puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
			return puzzle->iniciar(&message) && puzzle->aplicarEstado(saved, &message);
		}
	};
	struct LanExit { net::Role role; bool transportLoss; };
	const LanExit exits[] = {{net::Role::Host, false}, {net::Role::Client, false}, {net::Role::Client, true}};
	for (const auto exit : exits) {
		netgame::NetworkConfig config;
		config.rol = exit.role;
		config.host = "127.0.0.1";
		netgame::session::StartSession(sessionContext, config);
		waitForNetwork();
		check(network.IsActive(), "start the simulated LAN session");
		const auto feet = world.PlayerFeetPosition();
		if (exit.transportLoss) {
			network.Stop();
			netgame::session::UpdateSession(sessionContext, 0.0, true);
		} else {
			netgame::session::StopSession(sessionContext);
		}
		check(!network.IsOnline() && !sessionState.physicsInReplicaMode && door->estado == glb::DoorState::Open &&
			glm::distance(world.PlayerFeetPosition(), feet) < 0.001f && puzzle->estaResuelto() && puzzle->llaveDisponible() &&
			physicsScene->IsObjectEnabled(keyIndex) && inventory.Items().size() == 1 && inventory.Access(door->id) == DoorAccess::Unlockable,
			"LAN teardown preserves the puzzle, inventory, player position and usable door");
	}

	game::run::Clock clock;
	check(!app::GameplayMenuTransition(GAME_STATE_MAIN_MENU, GAME_STATE_PLAYING, clock, true).reloadsWorld,
		"first JUGAR uses the freshly loaded world");
	clock.Start();
	const auto menu = app::GameplayMenuTransition(GAME_STATE_MAIN_MENU, GAME_STATE_PLAYING, clock, true);
	check(menu.startsRun && menu.reloadsWorld, "JUGAR after starting a run reloads the world even without a result");
	check(!app::GameplayMenuTransition(GAME_STATE_PAUSED, GAME_STATE_PLAYING, clock, true).reloadsWorld &&
		!app::GameplayMenuTransition(GAME_STATE_MAIN_MENU, GAME_STATE_PLAYING, clock, false).reloadsWorld,
		"Resume and online or XR menus keep their existing world");
	clock.Escape();
	check(app::GameplayMenuTransition(GAME_STATE_RESULT, GAME_STATE_PLAYING, clock, true).reloadsWorld,
		"Volver a jugar uses the same scene reload");

	check(physicsScene->TeleportDynamicObject(hiritiIndex, scene.spawn.pies + glm::vec3(0.0f, 0.0f, 0.7f)),
		"move a dynamic runtime object onto the spawn");
	glm::vec3 feet, groundNormal;
	check(!world.ValidatePlayerSpawn(scene.spawn.pies, feet, groundNormal, error), "the current runtime object obstructs the spawn");
	const auto loadSavedScene = [&] {
		SceneData saved;
		glb::AnimatedScene savedAnimation;
		if (!LoadSceneDataJson(scenePath, saved, error) ||
			!physics::LoadSceneAnimatedObjects(saved.animados, scenePath.parent_path(), savedAnimation, error)) return false;
		scene = std::move(saved);
		animated = std::move(savedAnimation);
		if (!rebuildPhysics(error, true)) return false;
		puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
		return puzzle->iniciar();
	};
	const auto spawnPlayer = [&] {
		return world.ValidatePlayerSpawn(scene.spawn.pies, feet, groundNormal, error) && world.CreatePlayerBody(feet);
	};
	check(menu.reloadsWorld && app::ReloadGameplayWorld(world, inventory, loadSavedScene, spawnPlayer),
		"the same reload as Volver a jugar restores the saved level before recreating the capsule");
	door = glb::FindAnimatedObject(animated, kLockedDoorId);
	check(door && door->estado == glb::DoorState::Closed && inventory.Access(kLockedDoorId) == DoorAccess::Locked &&
		inventory.Items().empty() && !inventory.PopEvent() && !puzzle->estaResuelto() && !puzzle->llaveDisponible() &&
		world.HasPlayerBody() && glm::distance(world.PlayerFeetPosition(), scene.spawn.pies) < 0.02f,
		"new run begins at spawn with the original puzzle, closed and locked door and empty inventory");

	{
		// One shared record (the sliding-puzzle state) drives the key and the lab door on every peer.
		KeyInventory shared;
		InteractionContext sharedContext = context;
		sharedContext.keyInventory = &shared;
		sharedContext.slidingPuzzle = puzzle.get();
		check(puzzle->resolverDeveloper() && puzzle->llaveDisponible(), "solve the puzzle for the shared key test");
		UpdateSlidingPuzzleNetwork(sharedContext);
		check(shared.Items().empty() && shared.Access(kLockedDoorId) == DoorAccess::Locked && !puzzle->llaveRecogida(),
			"nobody holds the key before it is picked up");
		const int sharedKey = puzzle->keyObjectIndex();
		check(CollectSlidingPuzzleKey(sharedContext, sharedKey) && shared.Items().size() == 1 && puzzle->llaveRecogida() &&
			!puzzle->puertaDesbloqueada(), "the key is collected once and recorded in the shared state");
		check(!CollectSlidingPuzzleKey(sharedContext, sharedKey), "the key cannot be collected twice");
		check(shared.TryOpen(kLockedDoorId, glm::vec3(0.0f)) == DoorAccess::Unlockable && shared.Items().empty() &&
			shared.TryOpen(kLockedDoorId, glm::vec3(0.0f)) == DoorAccess::Normal, "the key is spent by the first unlock only");
		UpdateSlidingPuzzleNetwork(sharedContext);
		check(puzzle->puertaDesbloqueada() && (puzzle->estado().flags & 0x04u) != 0, "the unlock is written to the shared state");
		const auto savedState = puzzle->estado();
		KeyInventory lateJoiner;
		lateJoiner.SyncShared(puzzle->llaveRecogida(), puzzle->puertaDesbloqueada(), false);
		check(lateJoiner.Access(kLockedDoorId) == DoorAccess::Normal && lateJoiner.Items().empty() && !lateJoiner.PopEvent(),
			"a late joiner recovers an unlocked door without replaying old messages");
		KeyInventory liveClient;
		liveClient.SyncShared(true, false, true);
		const auto keyNews = liveClient.PopEvent();
		liveClient.SyncShared(true, true, true);
		const auto doorNews = liveClient.PopEvent();
		check(keyNews && keyNews->type == EventType::KeyCollected && doorNews && doorNews->type == EventType::DoorUnlocked &&
			!liveClient.PopEvent() && liveClient.Access(kLockedDoorId) == DoorAccess::Normal,
			"a connected client sees the pickup and the unlock exactly once, in order");
		puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
		check(puzzle->iniciar() && puzzle->aplicarEstado(savedState), "rebuilding the puzzle keeps the shared key and door state");
		sharedContext.slidingPuzzle = puzzle.get();
		UpdateSlidingPuzzleNetwork(sharedContext);
		check(shared.Access(kLockedDoorId) == DoorAccess::Normal && puzzle->puertaDesbloqueada(),
			"a physics rebuild does not relock the door");
		puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
		check(puzzle->iniciar(), "start a new run's puzzle");
		sharedContext.slidingPuzzle = puzzle.get();
		UpdateSlidingPuzzleNetwork(sharedContext);
		check(shared.Access(kLockedDoorId) == DoorAccess::Locked && shared.Items().empty() && !puzzle->llaveRecogida() &&
			!puzzle->puertaDesbloqueada(), "a new game resets the key, the inventory and the lock together");
	}

	if (failures == 0) std::cout << "SceneDoorsTests: PASS\n";
	return failures;
}
