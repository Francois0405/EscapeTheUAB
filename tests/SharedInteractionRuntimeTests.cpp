// Drives the exact InteractionRuntime.cpp compiled into both the desktop game and the Quest APK:
// an aimed ray + Interact must move a sliding-puzzle piece, and must not start a physics grab.
// The ray is supplied through the same lookRay callback the desktop gaze and Quest controller use.
#include "src/gameplay/interaction/InteractionRuntime.h"

#include <array>
#include <iostream>
#include <string>

namespace
{
	int failures = 0;
	void check(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}
	bool near(const glm::vec3& a, const glm::vec3& b) { return glm::length(a - b) < 0.02f; }
}

int main()
{
	physics::PhysicsWorld world;
	auto scene = std::make_unique<physics::PhysicsScene>(world);
	std::vector<SceneObject> objects;
	SceneObject board;
	board.id = "obj_tauler";
	board.position = { 0.0f, 3.0f, 1.0f };
	board.eulerRotation = glm::vec3(0.0f);
	board.escala = glm::vec3(1.0f);
	objects.push_back(board);
	for (int piece = 1; piece <= 15; ++piece) {
		SceneObject object;
		object.id = "obj_pieza" + std::to_string(piece);
		object.position = { 5.0f + piece, 0.0f, 1.0f };
		object.eulerRotation = glm::vec3(0.0f);
		object.escala = glm::vec3(1.0f);
		object.fisica.presente = true;
		object.fisica.tipo = physics::BodyType::Dynamic;
		object.fisica.forma = physics::BodyShape::Box;
		object.fisica.halfExtents = glm::vec3(0.05f);
		object.fisica.masa = 1.0f;
		objects.push_back(object);
	}
	SceneObject reward;
	reward.id = "obj_llave_puzle1";
	reward.position = {0, 3, 1};
	// GLM no inicializa por defecto los vectores de SceneObject.
	reward.eulerRotation = glm::vec3(0.0f);
	reward.escala = glm::vec3(1.0f);
	reward.fisica.presente = true;
	reward.fisica.tipo = physics::BodyType::Dynamic;
	reward.fisica.forma = physics::BodyShape::Box;
	reward.fisica.halfExtents = glm::vec3(0.06f);
	reward.fisica.masa = 0.1f;
	const int rewardIndex = static_cast<int>(objects.size());
	objects.push_back(reward);
	glb::AnimatedScene animated;
	std::string error;
	if (!scene->Create(objects, animated, {}, error)) {
		check(false, "create the puzzle physics scene");
		std::cerr << "PhysicsScene::Create: " << error << '\n';
		return failures;
	}
	const auto pieceBody = scene->BodyOfObject(6);
	check(pieceBody != physics::CuerpoInvalido && scene->IndexObjectOfBody(pieceBody) == 6,
		"scene maps a held object index to its Bullet body for ray exclusion on replicas");
	// Quest clients rebuild scene-dynamic bodies as kinematic replicas. Puzzle
	// initialization and snapshot application must place those bodies without
	// granting local authority to simulate them.
	physics::PhysicsWorld clientWorld;
	auto clientScene = std::make_unique<physics::PhysicsScene>(clientWorld);
	check(clientScene->Create(objects, animated, {}, error, false), "create client kinematic puzzle scene");
	SlidingPuzzleObj clientPuzzle(objects, *clientScene);
	check(clientPuzzle.iniciar(), "initialize sliding puzzle on a client kinematic scene");
	check(clientScene->HasDynamicObject(6) && !clientScene->TeleportDynamicObject(6, glm::vec3(0.0f)) &&
		clientScene->SetDynamicObjectPose(6, glm::vec3(0.0f, 0.5f, 0.0f)),
		"client puzzle can apply an authoritative kinematic pose without acquiring physics authority");
	physics::PhysicsScene::DynamicState predictedPose;
	predictedPose.objectIndex = 6;
	predictedPose.pose.position = glm::vec3(0.0f, 0.5f, 0.0f);
	predictedPose.pose.eulerRotation = glm::quat(glm::vec3(0.2f, 0.4f, 0.7f));
	check(clientScene->ApplyReplicatedState(predictedPose), "client applies a rotated host snapshot before local prediction");
	const auto bodyRotationBeforePrediction = clientWorld.PoseOf(clientScene->BodyOfObject(6)).eulerRotation;
	check(clientScene->SetKinematicDynamicObjectPosition(6, glm::vec3(0.3f, 0.8f, 1.1f)),
		"owner prediction updates only the kinematic replica position");
	const auto bodyPoseAfterPrediction = clientWorld.PoseOf(clientScene->BodyOfObject(6));
	check(near(bodyPoseAfterPrediction.position, glm::vec3(0.3f, 0.8f, 1.1f)) &&
		std::abs(glm::dot(glm::normalize(bodyRotationBeforePrediction), glm::normalize(bodyPoseAfterPrediction.eulerRotation))) > 0.999f,
		"owner prediction preserves the authoritative snapshot rotation");
	auto replicatedState = clientPuzzle.estado();
	std::swap(replicatedState.tiles[14], replicatedState.tiles[15]);
	check(clientPuzzle.aplicarEstado(replicatedState, &error), "client applies the host sliding-puzzle snapshot");
	glm::vec3 replicatedPiecePosition(0.0f);
	const int replicatedPiece = replicatedState.tiles[15];
	check(clientScene->DynamicObjectPosition(replicatedPiece, replicatedPiecePosition) &&
		near(replicatedPiecePosition, clientPuzzle.posicionCasilla(3, 3)),
		"client snapshot moves a piece to its authoritative board cell");

	SlidingPuzzleObj puzzle(objects, *scene);
	check(puzzle.iniciar(), "initialise the shared sliding puzzle");
	check(!scene->IsObjectEnabled(rewardIndex) && !puzzle.llaveDisponible(), "reward is hidden before solving");
	check(!puzzle.recogerLlave(rewardIndex), "cannot collect a hidden reward");

	netgame::NetworkGame network;
	std::unique_ptr<netgame::GlbDoors> doors;
	game::interaction::InteractionTarget target;
	bool charging = false;
	float chargeSeconds = 0.0f;
	const bool debugPanels = false;
	bool xrRunning = true;
	game::inventory::KeyInventory keyInventory;
	glm::vec3 rayOrigin(0.0f), rayDirection(0.0f, 1.0f, 0.0f);
	const game::interaction::InteractionContext context{
		objects, &puzzle, nullptr, scene, world, network, animated, doors, target, charging, chargeSeconds, debugPanels,
		[] { return true; }, [] { return false; }, [&] { return xrRunning; },
		[&](glm::vec3& origin, glm::vec3& direction) { origin = rayOrigin; direction = rayDirection; },
		[] { return 0.0; },
		[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
		[] {}, [](float) {}, {}, nullptr, {}, &keyInventory
	};

	auto pieceIndex = [&](int piece) {
		for (size_t i = 0; i < objects.size(); ++i)
			if (objects[i].id == "obj_pieza" + std::to_string(piece)) return static_cast<int>(i);
		return -1;
	};
	auto aimAt = [&](int piece) {
		glm::vec3 position(0.0f);
		check(scene->DynamicObjectPosition(pieceIndex(piece), position), "read a puzzle piece position");
		rayOrigin = position - glm::vec3(0.0f, 2.0f, 0.0f);
		rayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
		return position;
	};
	for (int piece = 1; piece <= 15; ++piece) {
		aimAt(piece);
		target = game::interaction::FindInteractionTarget(context);
		check(target.indiceDinamico == pieceIndex(piece), "every sliding-puzzle piece is ray-accessible through the shared desktop/Quest query");
	}
	auto interact = [&]() {
		target = game::interaction::FindInteractionTarget(context);
		game::interaction::Interact(context);
	};

	// Demo seed: piece 6 is adjacent to the hole at row 1, column 1; piece 1 is not.
	const glm::vec3 hole = puzzle.posicionCasilla(1, 1);
	const glm::vec3 farBefore = aimAt(1);
	interact();
	glm::vec3 farAfter(0.0f);
	scene->DynamicObjectPosition(pieceIndex(1), farAfter);
	check(near(farBefore, farAfter), "a piece that cannot slide does not move");
	check(!scene->HasGrab(), "puzzle interaction never starts a physics grab");

	const glm::vec3 before = aimAt(6);
	interact();
	glm::vec3 after(0.0f);
	scene->DynamicObjectPosition(pieceIndex(6), after);
	check(!near(before, after), "the aimed adjacent piece slides");
	check(near(after, hole), "the piece lands on the former hole cell");
	check(!scene->HasGrab(), "sliding a piece does not grab it");
	check(!puzzle.estaResuelto(), "the puzzle is not solved after one move");

	for (int piece : {7, 8, 12, 11, 15}) { aimAt(piece); interact(); }
	check(puzzle.estaResuelto() && puzzle.llaveDisponible(), "six legal slides reveal the reward");
	check(scene->IsObjectEnabled(rewardIndex), "key collider appears");
	for (int piece = 1; piece <= 15; ++piece)
		check(!scene->IsObjectEnabled(pieceIndex(piece)), "completed piece collider is disabled");
	glm::vec3 keyPosition(0.0f);
	scene->DynamicObjectPosition(rewardIndex, keyPosition);
	rayOrigin = keyPosition - glm::vec3(0, 1, 0);
	rayDirection = glm::vec3(0, 1, 0);
	target = game::interaction::FindInteractionTarget(context);
	check(target.indiceDinamico == rewardIndex, "key is reachable by the shared ray");
	xrRunning = false;
	game::interaction::HandleInteractInput(context);
	check(puzzle.llaveRecogida() && !scene->IsObjectEnabled(rewardIndex) && !scene->HasGrab(), "key is collected once, not held");
	check(keyInventory.Items().size() == 1 && keyInventory.Items().front() == game::puzzle::kKeyId,
		"the puzzle reward is in the inventory");
	const auto collected = keyInventory.PopEvent();
	check(collected && collected->type == game::inventory::EventType::KeyCollected && near(collected->position, keyPosition),
		"pickup emits one event at the reward collider");
	game::interaction::HandleInteractInput(context); // Repeat against the cached pickup target.
	check(!keyInventory.PopEvent(), "duplicate pickup does not emit another event");
	keyInventory.Reset();
	check(keyInventory.Items().empty(), "restart clears the held key");
	check(puzzle.iniciar() && !puzzle.llaveRecogida() && !scene->IsObjectEnabled(rewardIndex), "new run resets key and puzzle");
	for (int piece = 1; piece <= 15; ++piece)
		check(scene->IsObjectEnabled(pieceIndex(piece)), "new run restores all pieces");
    check(puzzle.intentarMover(0, 1), "arbitrary player move before developer skip");
    check(puzzle.resolverDeveloper(), "developer solves from an altered board using real slides");
    check(puzzle.estaResuelto() && puzzle.llaveDisponible() && scene->IsObjectEnabled(rewardIndex), "developer uses the same reward path");
    for (int piece = 1; piece <= 15; ++piece)
        check(!scene->IsObjectEnabled(pieceIndex(piece)), "developer disables the solved pieces");
    check(game::interaction::CollectSlidingPuzzleKey(context, rewardIndex) && puzzle.resolverDeveloper() && puzzle.llaveRecogida(),
        "developer never respawns a collected key");
	keyInventory.Reset();
	check(keyInventory.Items().empty() && !keyInventory.PopEvent(), "restart clears an unconsumed pickup event");
	const auto capacity = game::inventory::KeyInventory::kEventCapacity;
	for (std::size_t i = 0; i < capacity + 4; ++i)
		keyInventory.TryOpen(game::inventory::kLockedDoorId, glm::vec3(static_cast<float>(i), 0.0f, 0.0f));
	for (std::size_t i = 4; i < capacity + 4; ++i) {
		const auto event = keyInventory.PopEvent();
		check(event && event->type == game::inventory::EventType::DoorDenied && event->position.x == static_cast<float>(i),
			"inventory FIFO drops the oldest pending event on overflow");
	}
	check(!keyInventory.PopEvent(), "inventory queue is bounded");
	// Broom door: locked until the chemistry keycard is collected; free in scenes without that reward.
	namespace inv = game::inventory;
	check(keyInventory.Access(inv::kKeycardDoorId) == inv::DoorAccess::Normal, "no keycard reward, no lock");
	keyInventory.SyncKeycard(true, false);
	check(keyInventory.TryOpen(inv::kKeycardDoorId, glm::vec3(0.0f)) == inv::DoorAccess::Locked, "broom door needs the card");
	{
		const auto denied = keyInventory.PopEvent();
		check(denied && denied->type == inv::EventType::CardDenied, "the denial asks for the card, not the key");
	}
	keyInventory.Reset();
	check(keyInventory.Access(inv::kKeycardDoorId) == inv::DoorAccess::Locked, "a restart does not free the broom door");
	keyInventory.SyncKeycard(true, true);
	check(keyInventory.Access(inv::kKeycardDoorId) == inv::DoorAccess::Normal, "the collected card opens the broom door");

	// Chemical bottles and the mixed vessel are carryable; the television validates the completed mixture.
	physics::PhysicsWorld chemicalWorld;
	auto chemicalScene = std::make_unique<physics::PhysicsScene>(chemicalWorld);
	std::vector<SceneObject> chemicalObjects;
	for (int color = 0; color < ChemicalPuzzle::NUM_QUIMICOS; ++color) {
		SceneObject bottle;
		bottle.id = "obj_bot2." + std::to_string(color + 1);
		bottle.position = color == 0 ? glm::vec3(0.0f, 1.4f, 1.0f)
			: glm::vec3(3.0f + color * 3.0f, 3.0f, 1.0f);
		bottle.eulerRotation = glm::vec3(0.0f);
		bottle.escala = glm::vec3(1.0f);
		bottle.puzzle.tipo = physics::PuzzleType::chem;
		bottle.fisica.presente = true;
		bottle.fisica.tipo = physics::BodyType::Dynamic;
		bottle.fisica.halfExtents = glm::vec3(0.1f);
		bottle.fisica.masa = 0.1f;
		chemicalObjects.push_back(bottle);
	}
	SceneObject prop;
	prop.id = "obj_test_prop";
	prop.position = { 5.0f, 2.0f, 1.0f };
	prop.eulerRotation = glm::vec3(0.0f);
	prop.escala = glm::vec3(1.0f);
	prop.fisica.presente = true;
	prop.fisica.tipo = physics::BodyType::Dynamic;
	prop.fisica.halfExtents = glm::vec3(0.1f);
	prop.fisica.masa = 0.1f;
	chemicalObjects.push_back(prop);
	SceneObject glassware;
	glassware.id = "obj_Glassware";
	glassware.position = { 0.0f, 2.0f, 1.0f };
	glassware.eulerRotation = glm::vec3(0.0f);
	glassware.escala = glm::vec3(1.0f);
	glassware.puzzle.tipo = physics::PuzzleType::chem;
	glassware.fisica.presente = true;
	glassware.fisica.tipo = physics::BodyType::Dynamic;
	glassware.fisica.halfExtents = glm::vec3(0.2f);
	glassware.fisica.masa = 0.25f;
	const int glasswareIndex = static_cast<int>(chemicalObjects.size());
	chemicalObjects.push_back(glassware);
	SceneObject television;
	television.id = "obj_televisionVintage";
	television.position = { 0.0f, 6.0f, 1.0f };
	television.eulerRotation = glm::vec3(0.0f);
	television.escala = glm::vec3(1.0f);
	television.fisica.presente = true;
	television.fisica.tipo = physics::BodyType::Static;
	television.fisica.halfExtents = glm::vec3(0.3f);
	chemicalObjects.push_back(television);
	SceneObject keycard;
	keycard.id = "obj_keycard";
	keycard.position = { 0.0f, 9.0f, 1.0f };
	keycard.eulerRotation = glm::vec3(0.0f);
	keycard.escala = glm::vec3(1.0f);
	keycard.fisica.presente = true;
	keycard.fisica.tipo = physics::BodyType::Dynamic;
	keycard.fisica.halfExtents = glm::vec3(0.1f);
	keycard.fisica.masa = 0.1f;
	const int keycardIndex = static_cast<int>(chemicalObjects.size());
	chemicalObjects.push_back(keycard);
	SceneObject serverRack;
	serverRack.id = "obj_servers_1_copy";
	serverRack.position = { 0.0f, 12.0f, 1.0f };
	serverRack.eulerRotation = glm::vec3(0.0f);
	serverRack.escala = glm::vec3(1.0f);
	serverRack.fisica.presente = true;
	serverRack.fisica.tipo = physics::BodyType::Static;
	serverRack.fisica.halfExtents = glm::vec3(0.3f);
	chemicalObjects.push_back(serverRack);
	const int serverRackIndex = static_cast<int>(chemicalObjects.size()) - 1;
	SceneObject water;
	water.id = "obj_water";
	water.position = { 3.0f, 10.0f, 1.0f };
	water.eulerRotation = glm::vec3(0.0f);
	water.escala = glm::vec3(1.0f);
	water.fisica.presente = true;
	water.fisica.tipo = physics::BodyType::Dynamic;
	water.fisica.halfExtents = glm::vec3(0.1f);
	water.fisica.masa = 0.1f;
	chemicalObjects.push_back(water);
	const int waterIndex = static_cast<int>(chemicalObjects.size()) - 1;
	SceneObject serverWall;
	serverWall.id = "server_test_wall";
	serverWall.position = { 0.0f, 11.5f, 1.0f };
	serverWall.eulerRotation = glm::vec3(0.0f);
	serverWall.escala = glm::vec3(1.0f);
	serverWall.fisica.presente = true;
	serverWall.fisica.tipo = physics::BodyType::Static;
	serverWall.fisica.halfExtents = glm::vec3(1.0f, 0.05f, 1.0f);
	chemicalObjects.push_back(serverWall);
	const int serverWallIndex = static_cast<int>(chemicalObjects.size()) - 1;
	glb::AnimatedScene chemicalAnimated;
	if (!chemicalScene->Create(chemicalObjects, chemicalAnimated, {}, error)) {
		check(false, "create the chemical puzzle physics scene");
		std::cerr << "PhysicsScene::Create: " << error << '\n';
		return failures;
	}
	ChemicalPuzzleObj chemistry(chemicalObjects, *chemicalScene);
	check(chemistry.iniciar(), "initialise the six-color chemical mixture");
	BroomPuzzleObj waterBroom(chemicalObjects, *chemicalScene);
	check(game::interaction::ResolveHeldObjectIndex(chemicalObjects, -1,
		netgame::HashId(chemicalObjects[0].id)) == 0 &&
		game::interaction::ResolveHeldObjectIndex(chemicalObjects, -1, 0) == -1 &&
		game::interaction::ResolveHeldObjectIndex(chemicalObjects, 0, netgame::HashId("other")) == 0,
		"a client resolves its host-assigned held object while local grabs keep precedence");
	check(chemistry.usaValidacionEnTelevision() && !chemicalScene->IsObjectEnabled(keycardIndex),
		"the television reward flow hides the green keycard at initialization");

	netgame::NetworkGame chemicalNetwork;
	std::unique_ptr<netgame::GlbDoors> chemicalDoors;
	game::interaction::InteractionTarget chemicalTarget;
	bool chemicalCharging = false;
	bool greenKeycardCollectedEvent = false;
	int validatedEscapeCount = 0;
	std::vector<bool> chemicalPickupEvents;
	float chemicalChargeSeconds = 0.0f;
	const bool chemicalDebugPanels = false;
	glm::vec3 chemicalRayOrigin(0.0f), chemicalRayDirection(0.0f, 1.0f, 0.0f);
	const game::interaction::InteractionContext chemicalContext{
		chemicalObjects, nullptr, &chemistry, chemicalScene, chemicalWorld, chemicalNetwork,
		chemicalAnimated, chemicalDoors, chemicalTarget, chemicalCharging,
		chemicalChargeSeconds, chemicalDebugPanels,
		[] { return true; }, [] { return false; }, [] { return false; },
		[&](glm::vec3& origin, glm::vec3& direction) { origin = chemicalRayOrigin; direction = chemicalRayDirection; },
		[] { return 0.0; },
		[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
		[] {}, [](float) {},
		[&](game::tutorial::Event event)
		{
			if (event == game::tutorial::Event::PuzzleKey) greenKeycardCollectedEvent = true;
		},
		nullptr, {}, nullptr, {}, {}, [&](bool glasswarePickup) { chemicalPickupEvents.push_back(glasswarePickup); },
		{}, [&] { ++validatedEscapeCount; }
	};
	auto waterContext = chemicalContext;
	waterContext.slidingPuzzle = &puzzle;
	waterContext.broomPuzzle = &waterBroom;
	auto aimAtChemicalObject = [&](int objectIndex) {
		glm::vec3 position = chemicalObjects[objectIndex].position;
		chemicalScene->DynamicObjectPosition(objectIndex, position);
		chemicalRayOrigin = position - glm::vec3(0.0f, 1.0f, 0.0f);
		chemicalRayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	};
	chemicalRayOrigin = keycard.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalRayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	check(game::interaction::FindInteractionTarget(chemicalContext).accion ==
		game::interaction::InteractionAction::None,
		"the green keycard cannot be targeted before the chemical puzzle is solved");
	for (int color = 0; color < ChemicalPuzzle::NUM_QUIMICOS; ++color) {
		aimAtChemicalObject(color);
		chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
		check(chemicalTarget.accion == game::interaction::InteractionAction::PickUp &&
			chemicalTarget.indiceDinamico == color, "each chem bottle can be targeted for pickup");
		game::interaction::Interact(chemicalContext);
		check(chemicalScene->GrabbedObject() == color, "E-style interaction holds the targeted chem bottle");
		check(chemicalPickupEvents.size() == static_cast<std::size_t>(color + 1) &&
			!chemicalPickupEvents.back(), "each chemical bottle uses the bottle-pickup cue");
		chemicalScene->ReleaseGrab();
	}
	chemicalScene->SetDynamicObjectEnabled(0, false);
	chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::PickUp &&
		chemicalTarget.indiceDinamico == glasswareIndex,
		"the mixed vessel can be picked up from its original work surface");
	chemicalScene->SetDynamicObjectEnabled(0, true);

	aimAtChemicalObject(0);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::PourChemical,
		"aiming a held bottle at the glassware offers pouring");
	chemicalCharging = true;
	chemicalChargeSeconds = 0.5f;
	check(game::interaction::HandleChemicalInteractInput(chemicalContext),
		"the grip interaction accepts a targeted chemical pour");
	check(!chemicalCharging && chemicalScene->HasGrab() &&
		chemistry.puzzle().getCantidad(0) == 1,
		"the grip interaction cancels throw charge and pours without throwing the bottle");
	check(chemicalTarget.texto.find("Mezcla:") != std::string::npos,
		"the pour prompt displays the mixture counters");
	const std::array<glm::vec3, ChemicalPuzzle::NUM_QUIMICOS> chemicalColors = {
		glm::vec3(146.0f, 55.0f, 48.0f) / 255.0f,
		glm::vec3(87.0f, 143.0f, 65.0f) / 255.0f,
		glm::vec3(79.0f, 90.0f, 140.0f) / 255.0f,
		glm::vec3(147.0f, 138.0f, 47.0f) / 255.0f,
		glm::vec3(231.0f, 231.0f, 231.0f) / 255.0f,
		glm::vec3(121.0f, 28.0f, 141.0f) / 255.0f
	};
	check(chemicalObjects[glasswareIndex].material.runtimeTintEnabled &&
		glm::length(chemicalObjects[glasswareIndex].material.runtimeTint - chemicalColors[0]) < 0.001f,
		"the first poured color tints the glassware");
	chemicalRayOrigin = chemicalObjects[1].position - glm::vec3(0.0f, 1.0f, 0.0f);
	game::interaction::StartThrowCharge(chemicalContext);
	check(chemicalCharging, "aiming away from the glassware preserves throw charging");
	game::interaction::CancelThrowCharge(chemicalContext);
	chemicalScene->ReleaseGrab();
	chemicalScene->SetDynamicObjectEnabled(0, false);
	for (int color = 1; color < ChemicalPuzzle::NUM_QUIMICOS; ++color) {
		aimAtChemicalObject(color);
		chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
		game::interaction::Interact(chemicalContext);
		chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
		game::interaction::StartThrowCharge(chemicalContext);
		check(chemicalScene->HasGrab() && !chemicalCharging &&
			chemistry.puzzle().getCantidad(color) == 1,
			"each bottle adds only its own color to the mixture");
		chemicalScene->ReleaseGrab();
	}
	glm::vec3 expectedMixtureColor(0.0f);
	for (const glm::vec3& color : chemicalColors) expectedMixtureColor += color;
	expectedMixtureColor /= static_cast<float>(ChemicalPuzzle::NUM_QUIMICOS);
	check(chemicalObjects[glasswareIndex].material.runtimeTintEnabled &&
		glm::length(chemicalObjects[glasswareIndex].material.runtimeTint - expectedMixtureColor) < 0.001f,
		"the glassware tint blends all present colors by their dose counts");

	aimAtChemicalObject(glasswareIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	check(chemicalScene->GrabbedObject() == glasswareIndex,
		"the filled glassware can be carried as the mixed vessel");
	check(chemicalPickupEvents.back(), "Glassware uses its distinct pickup cue");
	chemicalRayOrigin = television.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::ValidateChemical,
		"holding the mixed vessel at the vintage television offers validation");
	game::interaction::HandleInteractInput(chemicalContext);
	bool emptyAfterIncorrectValidation = true;
	for (int color = 0; color < ChemicalPuzzle::NUM_QUIMICOS; ++color)
		emptyAfterIncorrectValidation &= chemistry.puzzle().getCantidad(color) == 0;
	check(chemistry.resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Incorrecto &&
		emptyAfterIncorrectValidation && !chemicalObjects[glasswareIndex].material.runtimeTintEnabled &&
		chemicalScene->HasGrab() && !chemicalScene->IsObjectEnabled(keycardIndex) && !chemicalCharging,
		"an incorrect validation clears every dose and restores the glassware color");
	chemicalScene->ReleaseGrab();

	check(chemistry.verterQuimico(0), "load an incorrect dose before testing a non-vessel held object");
	glm::vec3 propPosition = chemicalObjects[6].position;
	chemicalScene->DynamicObjectPosition(6, propPosition);
	chemicalRayOrigin = propPosition - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalRayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = television.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::None,
		"the television does not accept a non-vessel object for mixture validation");
	chemicalCharging = true;
	chemicalChargeSeconds = 0.5f;
	check(!game::interaction::HandleChemicalInteractInput(chemicalContext) && chemicalCharging,
		"the grip interaction leaves unrelated targets and the existing throw charge untouched");
	game::interaction::HandleInteractInput(chemicalContext);
	check(chemicalCharging && chemistry.puzzle().getCantidad(0) == 1,
		"a non-vessel held object at the television is not consumed as a validation");
	game::interaction::CancelThrowCharge(chemicalContext);
	chemicalScene->ReleaseGrab();
	chemistry.vaciarVaso();

	chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalRayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	check(game::interaction::FindInteractionTarget(chemicalContext).accion ==
		game::interaction::InteractionAction::None,
		"a server rack alone does not offer the escape interaction");
	aimAtChemicalObject(glasswareIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::None,
		"obj_Glassware cannot activate the server escape");
	chemicalScene->ReleaseGrab();
	aimAtChemicalObject(waterIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
	check(chemicalTarget.accion != game::interaction::InteractionAction::UseWaterAtServers,
		"water does not offer escape before the green keycard is collected");
	chemicalScene->ReleaseGrab();
	const ChemicalPuzzle::Dosis correctDoses{ 2, 3, 1, 4, 2, 4 };
	bool correctSolutionLoaded = true;
	for (int color = 0; color < ChemicalPuzzle::NUM_QUIMICOS; ++color)
		correctSolutionLoaded &= chemistry.verterQuimico(color, correctDoses[static_cast<std::size_t>(color)]);
	check(correctSolutionLoaded && chemistry.estaResuelto(), "load the configured correct solution");
	aimAtChemicalObject(glasswareIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::PickUp,
		"a complete solution still requires carrying its vessel to the television");
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = television.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalRayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::ValidateChemical,
		"a correct solution can be validated only at the television while holding the vessel");
	check(game::interaction::HandleChemicalInteractInput(chemicalContext),
		"the grip interaction accepts validation at the vintage television");
	check(chemistry.resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto &&
		chemistry.estaResuelto() && !chemicalScene->IsObjectEnabled(glasswareIndex) &&
		chemicalScene->IsObjectEnabled(keycardIndex) && !chemicalScene->HasGrab(),
		"a correct validation removes the mixed vessel and reveals the green keycard");
	const auto savedChemicalState = chemistry.estado();
	check(chemistry.iniciar() && chemistry.aplicarEstado(savedChemicalState) && chemistry.estaResuelto() &&
		!chemicalScene->IsObjectEnabled(glasswareIndex) && chemicalScene->IsObjectEnabled(keycardIndex),
		"a physics rebuild restores the validated mixture and its reward without replaying the puzzle");
	physics::PhysicsWorld clientChemicalWorld;
	auto clientChemicalScene = std::make_unique<physics::PhysicsScene>(clientChemicalWorld);
	std::string clientChemicalError;
	check(clientChemicalScene->Create(chemicalObjects, chemicalAnimated, {}, clientChemicalError, false),
		"a non-authoritative client rebuilds kinematic chemical-puzzle bodies");
	ChemicalPuzzleObj clientChemistry(chemicalObjects, *clientChemicalScene);
	check(clientChemistry.iniciar() && clientChemistry.aplicarEstado(savedChemicalState) &&
		clientChemistry.estaResuelto() && clientChemicalScene->IsObjectEnabled(keycardIndex) &&
		!clientChemicalScene->IsObjectEnabled(glasswareIndex),
		"a late client restores the host mixture and revealed reward over kinematic bodies");
	glm::vec3 keycardPosition(0.0f);
	chemicalScene->DynamicObjectPosition(keycardIndex, keycardPosition);
	check(glm::length(keycardPosition - keycard.position) < 0.001f,
		"the green keycard remains at its configured scene position when revealed");
	aimAtChemicalObject(keycardIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::PickUp &&
		chemicalTarget.indiceDinamico == keycardIndex && chemicalTarget.texto == "[E] Guardar tarjeta",
		"the revealed green keycard is offered as an inventory collection");
	check(!chemicalScene->HoldDynamicObject(keycardIndex, chemicalRayOrigin, chemicalRayDirection),
		"the green keycard reward is kinematic and cannot be held or thrown");
	game::interaction::HandleInteractInput(chemicalContext);
	check(chemistry.tarjetaVerdeRecogida() && !chemicalScene->IsObjectEnabled(keycardIndex) &&
		!chemicalScene->HasGrab() && greenKeycardCollectedEvent,
		"collecting the green keycard stores it once without grabbing its body and raises the key event");
	check(chemistry.validarMezcla() && chemistry.tarjetaVerdeRecogida() &&
		!chemicalScene->IsObjectEnabled(keycardIndex),
		"revalidating the solved mixture does not respawn the collected green keycard");
	check(clientChemistry.aplicarEstado(chemistry.estado()) && clientChemistry.tarjetaVerdeRecogida() &&
		!clientChemicalScene->IsObjectEnabled(keycardIndex),
		"a client snapshot preserves reward collection without respawning it on reconnect");
	check(chemicalScene->SetObjectEnabled(serverWallIndex, false), "expose the rack for the unsolved-code check");
	aimAtChemicalObject(waterIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
	check(chemicalTarget.accion != game::interaction::InteractionAction::UseWaterAtServers,
		"the water cannot finish the run while the safe code is unsolved");
	chemicalScene->ReleaseGrab();
	check(chemicalScene->SetObjectEnabled(serverWallIndex, true), "restore the wall for occlusion testing");
	waterBroom.cerradura().ApplyAuthoritativeResult(true, 0);
	aimAtChemicalObject(waterIndex);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
	check(chemicalTarget.accion != game::interaction::InteractionAction::UseWaterAtServers &&
		validatedEscapeCount == 0, "a wall between the held water and server blocks escape");
	check(chemicalScene->SetObjectEnabled(serverWallIndex, false), "remove the test wall to expose the server");
	chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::UseWaterAtServers &&
		chemicalTarget.indiceDinamico == serverRackIndex,
		"holding only obj_water while aiming at a server rack offers the escape interaction");
	chemicalCharging = true;
	game::interaction::HandleInteractInput(waterContext);
	check(!chemicalCharging && validatedEscapeCount == 1 && chemicalScene->HasGrab(),
		"the server interaction invokes the validated escape without throwing obj_water");
	chemicalCharging = true;
	game::interaction::StartThrowCharge(waterContext);
	check(!chemicalCharging && validatedEscapeCount == 2 && chemicalScene->HasGrab(),
		"the gamepad throw control invokes the server interaction instead of charging a throw");
	check(game::interaction::HandleChemicalInteractInput(waterContext) &&
		validatedEscapeCount == 3 && chemicalScene->HasGrab(),
		"the shared grip interaction invokes the same escape action without dropping obj_water");
	chemicalScene->ReleaseGrab();
	game::interaction::Interact(waterContext);
	check(validatedEscapeCount == 3,
		"a cached server target cannot activate the escape after obj_water is released");

	// V7.5: with the glass stored as a mission item the hands are free; the rack interaction is contextual.
	{
		const int escapesBefore = validatedEscapeCount;
		chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
		chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
		check(chemicalTarget.accion != game::interaction::InteractionAction::UseWaterAtServers,
			"without the glass (not held, not stored) the server rack offers nothing");
		check(waterBroom.aplicarEstadoReplicado(1.0f, true, true, 0, false, false, true) && waterBroom.vasoGuardado(),
			"the glass is stored as a mission item");
		chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
		check(chemicalTarget.accion == game::interaction::InteractionAction::UseWaterAtServers &&
			chemicalTarget.indiceDinamico == serverRackIndex && !chemicalScene->HasGrab(),
			"a stored glass is retrieved and used contextually when aiming at a valid rack, with free hands");
		game::interaction::Interact(waterContext);
		check(validatedEscapeCount == escapesBefore + 1, "using the stored glass goes through the same validated escape");
		chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f) + glm::vec3(0.0f, -20.0f, 0.0f);
		chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
		check(chemicalTarget.accion != game::interaction::InteractionAction::UseWaterAtServers,
			"a stored glass cannot be used from far away or without a rack in range");
		waterBroom.cerradura().ApplyAuthoritativeResult(false, 0);
		chemicalRayOrigin = serverRack.position - glm::vec3(0.0f, 1.0f, 0.0f);
		chemicalTarget = game::interaction::FindInteractionTarget(waterContext);
		check(chemicalTarget.accion != game::interaction::InteractionAction::UseWaterAtServers,
			"the progression check still applies to a stored glass");
	}

	ChemicalPuzzle boundedChemistry;
	check(boundedChemistry.anadirQuimico(0, 1000) && !boundedChemistry.anadirQuimico(0, 1) &&
		!boundedChemistry.anadirQuimico(1, 1001) && boundedChemistry.getCantidad(0) == 1000,
		"host-side chemical doses stay within the wire snapshot range under repeated requests");

    if (failures == 0) std::cout << "SharedInteractionRuntimeTests: PASS\n";
	return failures;
}
