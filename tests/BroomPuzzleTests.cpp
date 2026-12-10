// Puzzle 3 (escoba y mancha de sangre) a traves del mismo InteractionRuntime que usan escritorio y Quest:
// coger la escoba con E, comprobar que queda vertical con las cerdas en el suelo, limpiar la mancha
// manteniendo E, que aparezca la llave, recogerla y soltar la escoba.
#include "src/gameplay/interaction/InteractionRuntime.h"

#include <cmath>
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

	SceneObject MakeObject(const char* id, glm::vec3 position, glm::vec3 euler, glm::vec3 scale)
	{
		SceneObject object;
		object.id = id;
		object.position = position;
		object.eulerRotation = euler;
		object.escala = scale;
		return object;
	}
}

int main()
{
	physics::PhysicsWorld world;
	auto scene = std::make_unique<physics::PhysicsScene>(world);
	std::vector<SceneObject> objects;

	SceneObject floor = MakeObject("suelo", { 0.0f, 0.0f, -0.5f }, glm::vec3(0.0f), glm::vec3(1.0f));
	floor.fisica = { true, physics::BodyType::Static, physics::BodyShape::Box, { 10.0f, 10.0f, 0.5f }, glm::vec3(0.0f), 0.0f };
	objects.push_back(floor);

	// Mismas medidas que escoba.obj en la escena real (eje largo = Y del modelo, cerdas hacia -Y).
	const float scale = 0.25f;
	SceneObject broom = MakeObject("obj_escoba", { 1.5f, 0.0f, 0.9f }, { 90.0f, 0.0f, 0.0f }, glm::vec3(scale));
	broom.fisica = { true, physics::BodyType::Dynamic, physics::BodyShape::Box,
		{ 0.4275f, 3.2748f, 1.0f }, { 0.0f, -0.2764f, 0.0f }, 0.25f };
	const int broomIndex = static_cast<int>(objects.size());
	objects.push_back(broom);

	SceneObject stain = MakeObject("obj_mancha_sangre", { 1.5f, 3.0f, 0.01f }, glm::vec3(0.0f), { 0.55f, 0.55f, 1.0f });
	const int stainIndex = static_cast<int>(objects.size());
	objects.push_back(stain);

	SceneObject key = MakeObject("obj_llave_puzle3", { 1.5f, 3.0f, 0.04f }, { 90.0f, 0.0f, 0.0f }, glm::vec3(0.32f));
	key.fisica = { true, physics::BodyType::Dynamic, physics::BodyShape::Box,
		{ 0.224f, 0.035f, 0.5f }, glm::vec3(0.0f), 0.1f };
	const int keyIndex = static_cast<int>(objects.size());
	objects.push_back(key);

	glb::AnimatedScene animated;
	std::string error;
	if (!scene->Create(objects, animated, {}, error)) {
		std::cerr << "PhysicsScene::Create: " << error << '\n';
		return 1;
	}

	BroomPuzzleObj puzzle(objects, *scene);
	check(puzzle.iniciar(), "initialise the broom puzzle");
	check(!scene->IsObjectEnabled(keyIndex) && !puzzle.llaveDisponible(), "key is hidden until the stain is clean");
	check(objects[stainIndex].material.runtimeTintEnabled && objects[stainIndex].material.runtimeTint.x == 1.0f,
		"the stain starts fully opaque");

	netgame::NetworkGame network;
	std::unique_ptr<netgame::GlbDoors> doors;
	game::interaction::InteractionTarget target;
	bool charging = false;
	float chargeSeconds = 0.0f;
	const bool debugPanels = false;
	int keyEvents = 0;
	glm::vec3 rayOrigin(1.5f, -1.0f, 0.8f), rayDirection(0.0f, 1.0f, 0.0f);
	const game::interaction::InteractionContext context{
		objects, nullptr, nullptr, scene, world, network, animated, doors, target, charging, chargeSeconds, debugPanels,
		[] { return true; }, [] { return false; }, [] { return true; },
		[&](glm::vec3& origin, glm::vec3& direction) { origin = rayOrigin; direction = rayDirection; },
		[] { return 0.0; },
		[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
		[] {}, [](float) {},
		[&](game::tutorial::Event event) { if (event == game::tutorial::Event::PuzzleKey) ++keyEvents; },
		&puzzle
	};
	auto step = [&](int frames) {
		for (int i = 0; i < frames; ++i) {
			game::interaction::UpdatePlayerGrab(context, true);
			world.Update(1.0f / 60.0f);
		}
	};
	auto refreshTarget = [&] { target = game::interaction::FindInteractionTarget(context); };

	// 1) Coger la escoba mirandola.
	step(60);
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::PickUp && target.indiceDinamico == broomIndex,
		"the broom is a pick-up target");
	check(target.texto.find("escoba") != std::string::npos, "the prompt names the broom");
	game::interaction::HandleInteractInput(context);
	check(scene->HasGrab() && scene->GrabbedObject() == broomIndex && puzzle.escobaSujeta(), "E grabs the broom");

	// 2) En la mano: vertical, cerdas en el suelo, a la altura de la mano.
	rayOrigin = glm::vec3(1.5f, -1.0f, 1.5f);
	rayDirection = glm::normalize(glm::vec3(0.0f, 1.0f, -0.05f));
	step(180);
	check(scene->HasGrab(), "the broom stays held");
	const glm::mat4 visual = scene->VisualMatrixOf(broomIndex, objects[broomIndex]);
	const glm::vec3 up = glm::normalize(glm::vec3(visual * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)));
	const glm::vec3 bristleTip = glm::vec3(visual * glm::vec4(0.0f, -3.551f, 0.0f, 1.0f));
	const glm::vec3 handleTop = glm::vec3(visual * glm::vec4(0.0f, 2.998f, 0.0f, 1.0f));
	check(up.z > 0.995f, "the held broom is upright (handle up)");
	check(std::abs(bristleTip.z - 0.0f) < 0.03f, "the bristles rest on the floor, not through it");
	check(bristleTip.z > -0.02f, "the broom never sinks below the floor");
	check(handleTop.z > 1.4f && handleTop.z < 1.8f, "the handle top is about hand height");

	// 3) Soltar con E cuando no se mira la mancha.
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::DropBroom, "away from the stain E offers to drop it");
	game::interaction::HandleInteractInput(context);
	check(!scene->HasGrab(), "E drops the broom");

	// 4) Volver a cogerla y limpiar la mancha.
	rayOrigin = glm::vec3(1.5f, -1.0f, 0.8f);
	rayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	step(240);
	refreshTarget();
	if (target.indiceDinamico != broomIndex) {
		// Tras caer puede haber quedado tumbada: apuntar a su posicion real.
		glm::vec3 position(0.0f);
		scene->DynamicObjectPosition(broomIndex, position);
		rayOrigin = position - glm::vec3(0.0f, 1.0f, 0.0f);
		rayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
		refreshTarget();
	}
	game::interaction::HandleInteractInput(context);
	check(puzzle.escobaSujeta(), "the broom can be picked up again");

	const glm::vec3 eye(1.5f, 1.0f, 1.5f);
	rayOrigin = eye;
	rayDirection = glm::normalize(glm::vec3(1.5f, 3.0f, 0.01f) - eye);
	step(60);
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::CleanStain, "looking at the stain offers cleaning");
	game::interaction::HandleInteractInput(context);   // pulsar E no suelta la escoba junto a la mancha
	check(scene->HasGrab(), "pressing E at the stain does not drop the broom");

	float lastOpacity = 1.0f;
	bool monotonic = true, cleanedNow = false;
	const float dt = 1.0f / 30.0f;
	const int frames = static_cast<int>(BroomPuzzleObj::kCleanSeconds / dt) + 10;
	for (int i = 0; i < frames && !cleanedNow; ++i) {
		step(1);
		refreshTarget();
		cleanedNow = game::interaction::UpdateBroomCleaning(context, dt, [] { return true; });
		const float opacity = objects[stainIndex].material.runtimeTint.x;
		monotonic = monotonic && opacity <= lastOpacity + 1.0e-6f;
		lastOpacity = opacity;
		if (i == frames / 3) check(opacity > 0.0f && opacity < 1.0f, "the stain fades gradually, not instantly");
	}
	check(monotonic, "the stain only gets more transparent");
	check(cleanedNow && puzzle.manchaLimpia() && lastOpacity == 0.0f, "the stain ends fully transparent");
	check(puzzle.llaveDisponible() && scene->IsObjectEnabled(keyIndex), "the key appears when the stain is clean");

	// Sin pulsar E no avanza; ya limpia, E suelta la escoba.
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::DropBroom, "a clean floor no longer offers cleaning");

	// 5) Recoger la llave una sola vez.
	game::interaction::HandleInteractInput(context);
	check(!scene->HasGrab(), "the broom is released");
	glm::vec3 keyPosition(0.0f);
	scene->DynamicObjectPosition(keyIndex, keyPosition);
	rayOrigin = keyPosition - glm::vec3(0.0f, 1.0f, 0.0f);
	rayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	refreshTarget();
	check(target.indiceDinamico == keyIndex && target.texto.find("llave") != std::string::npos, "the key is reachable by the shared ray");
	game::interaction::Interact(context);
	check(puzzle.llaveRecogida() && !scene->IsObjectEnabled(keyIndex) && keyEvents == 1, "the key is collected once");
	check(!puzzle.recogerLlave(keyIndex), "duplicate pickup rejected");

	// 6) Una partida nueva lo reinicia todo.
	check(puzzle.iniciar() && !puzzle.llaveRecogida() && !puzzle.manchaLimpia() &&
		!scene->IsObjectEnabled(keyIndex) && objects[stainIndex].material.runtimeTint.x == 1.0f,
		"a new run restores the stain and hides the key");

	if (failures == 0) std::cout << "BroomPuzzleTests OK\n";
	return failures;
}
