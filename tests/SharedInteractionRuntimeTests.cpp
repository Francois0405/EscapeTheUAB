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
	glm::vec3 rayOrigin(0.0f), rayDirection(0.0f, 1.0f, 0.0f);
	const game::interaction::InteractionContext context{
		objects, &puzzle, nullptr, scene, world, network, animated, doors, target, charging, chargeSeconds, debugPanels,
		[] { return true; }, [] { return false; }, [] { return true; },
		[&](glm::vec3& origin, glm::vec3& direction) { origin = rayOrigin; direction = rayDirection; },
		[] { return 0.0; },
		[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
		[] {}, [](float) {}, {} // no tutorial observer needed here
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
	interact();
	check(puzzle.llaveRecogida() && !scene->IsObjectEnabled(rewardIndex) && !scene->HasGrab(), "key is collected once, not held");
	check(!puzzle.recogerLlave(rewardIndex), "duplicate pickup rejected");
	check(puzzle.iniciar() && !puzzle.llaveRecogida() && !scene->IsObjectEnabled(rewardIndex), "new run resets key and puzzle");
	for (int piece = 1; piece <= 15; ++piece)
		check(scene->IsObjectEnabled(pieceIndex(piece)), "new run restores all pieces");
    check(puzzle.intentarMover(0, 1), "arbitrary player move before developer skip");
    check(puzzle.resolverDeveloper(), "developer solves from an altered board using real slides");
    check(puzzle.estaResuelto() && puzzle.llaveDisponible() && scene->IsObjectEnabled(rewardIndex), "developer uses the same reward path");
    for (int piece = 1; piece <= 15; ++piece)
        check(!scene->IsObjectEnabled(pieceIndex(piece)), "developer disables the solved pieces");
    check(puzzle.recogerLlave(rewardIndex) && puzzle.resolverDeveloper() && puzzle.llaveRecogida(),
        "developer never respawns a collected key");

	// Chemical bottles are ordinary dynamic props; the static glassware is only a pour target.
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
	glassware.fisica.tipo = physics::BodyType::Static;
	glassware.fisica.halfExtents = glm::vec3(0.2f);
	chemicalObjects.push_back(glassware);
	glb::AnimatedScene chemicalAnimated;
	if (!chemicalScene->Create(chemicalObjects, chemicalAnimated, {}, error)) {
		check(false, "create the chemical puzzle physics scene");
		std::cerr << "PhysicsScene::Create: " << error << '\n';
		return failures;
	}
	ChemicalPuzzleObj chemistry(chemicalObjects, *chemicalScene);
	check(chemistry.iniciar(), "initialise the six-color chemical mixture");

	netgame::NetworkGame chemicalNetwork;
	std::unique_ptr<netgame::GlbDoors> chemicalDoors;
	game::interaction::InteractionTarget chemicalTarget;
	bool chemicalCharging = false;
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
		[] {}, [](float) {}, {}
	};
	auto aimAtChemicalObject = [&](int objectIndex) {
		glm::vec3 position = chemicalObjects[objectIndex].position;
		chemicalScene->DynamicObjectPosition(objectIndex, position);
		chemicalRayOrigin = position - glm::vec3(0.0f, 1.0f, 0.0f);
		chemicalRayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	};
	for (int color = 0; color < ChemicalPuzzle::NUM_QUIMICOS; ++color) {
		aimAtChemicalObject(color);
		chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
		check(chemicalTarget.accion == game::interaction::InteractionAction::PickUp &&
			chemicalTarget.indiceDinamico == color, "each chem bottle can be targeted for pickup");
		game::interaction::Interact(chemicalContext);
		check(chemicalScene->GrabbedObject() == color, "E-style interaction holds the targeted chem bottle");
		chemicalScene->ReleaseGrab();
	}
	chemicalScene->SetDynamicObjectEnabled(0, false);
	chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::ValidateChemical &&
		chemicalTarget.texto == "[E] Comprobar mezcla",
		"the empty-handed glassware target offers solution validation, not pickup");
	chemicalScene->SetDynamicObjectEnabled(0, true);

	aimAtChemicalObject(0);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::PourChemical,
		"aiming a held bottle at the glassware offers pouring");
	game::interaction::StartThrowCharge(chemicalContext);
	check(!chemicalCharging && chemicalScene->HasGrab() &&
		chemistry.puzzle().getCantidad(0) == 1,
		"pressing E pours one color dose without throwing the bottle");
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
	check(chemicalObjects.back().material.runtimeTintEnabled &&
		glm::length(chemicalObjects.back().material.runtimeTint - chemicalColors[0]) < 0.001f,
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
	check(chemicalObjects.back().material.runtimeTintEnabled &&
		glm::length(chemicalObjects.back().material.runtimeTint - expectedMixtureColor) < 0.001f,
		"the glassware tint blends all present colors by their dose counts");

	chemicalScene->SetDynamicObjectEnabled(0, false);
	chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	bool emptyAfterIncorrectValidation = true;
	for (int color = 0; color < ChemicalPuzzle::NUM_QUIMICOS; ++color)
		emptyAfterIncorrectValidation &= chemistry.puzzle().getCantidad(color) == 0;
	check(chemistry.resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Incorrecto &&
		emptyAfterIncorrectValidation && !chemicalObjects.back().material.runtimeTintEnabled,
		"an incorrect validation clears every dose and restores the glassware color");
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.texto == "Solución incorrecta. Mezcla reiniciada",
		"the glassware reports that the incorrect mixture was reset");

	check(chemistry.verterQuimico(0, 2) && chemistry.verterQuimico(1) &&
		chemistry.verterQuimico(3, 3), "load the configured correct solution");
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::ValidateChemical,
		"a complete solution can be validated at the glassware");
	game::interaction::Interact(chemicalContext);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemistry.resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto &&
		chemistry.estaResuelto() && chemicalTarget.texto == "Solución correcta",
		"a correct validation reports success and preserves the solution");

	check(chemistry.verterQuimico(0), "add an extra dose before testing a held non-bottle");
	glm::vec3 propPosition = chemicalObjects[6].position;
	chemicalScene->DynamicObjectPosition(6, propPosition);
	chemicalRayOrigin = propPosition - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	game::interaction::Interact(chemicalContext);
	chemicalRayOrigin = glassware.position - glm::vec3(0.0f, 1.0f, 0.0f);
	chemicalTarget = game::interaction::FindInteractionTarget(chemicalContext);
	check(chemicalTarget.accion == game::interaction::InteractionAction::ValidateChemical,
		"aiming at glassware with a non-bottle held still offers validation");
	game::interaction::StartThrowCharge(chemicalContext);
	check(!chemicalCharging && chemicalScene->HasGrab() &&
		chemistry.resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Incorrecto &&
		chemistry.puzzle().getCantidad(0) == 0,
		"validating with a non-bottle in hand does not throw it and resets a wrong mixture");
	chemicalScene->ReleaseGrab();

    if (failures == 0) std::cout << "SharedInteractionRuntimeTests: PASS\n";
	return failures;
}
