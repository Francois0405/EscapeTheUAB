// Drives the exact InteractionRuntime.cpp compiled into both the desktop game and the Quest APK:
// an aimed ray + Interact must move a sliding-puzzle piece, and must not start a physics grab.
// The ray is supplied through the same lookRay callback the desktop gaze and Quest controller use.
#include "src/gameplay/interaction/InteractionRuntime.h"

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
    if (failures == 0) std::cout << "SharedInteractionRuntimeTests: PASS\n";
	return failures;
}
