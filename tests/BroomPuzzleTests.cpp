// Puzzle 3 (escoba y mancha de sangre) a traves del mismo InteractionRuntime que usan escritorio y Quest:
// coger la escoba con E, comprobar que queda vertical con las cerdas en el suelo, limpiar la mancha
// manteniendo E, que aparezca la llave, recogerla y soltar la escoba.
#include "src/gameplay/interaction/InteractionRuntime.h"

#include <algorithm>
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

namespace
{
	// Quest decides who advances puzzle 3 from the session role. The pre-V7.4 code returned when
	// !IsHosting(), which is also true offline, so single-player cleaning never ran.
	void CheckBroomRolePlan()
	{
		using game::interaction::BroomUpdateInputs;
		using game::interaction::PlanBroomUpdate;
		BroomUpdateInputs in;
		in.gameplayReady = true;
		in.localInputActive = true;
		in.delta = 0.05f;

		auto offline = PlanBroomUpdate(in);
		check(offline.updateGameplay && !offline.processNetwork && !offline.applyReplicatedState &&
			offline.cleanDelta == 0.05f, "offline Quest runs the puzzle locally without network work");

		in.online = in.host = true;
		auto host = PlanBroomUpdate(in);
		check(host.updateGameplay && host.processNetwork && host.cleanDelta == 0.05f, "host cleans and handles requests");

		in.localInputActive = false;   // host menu open
		in.sharedRunActive = true;
		auto hostMenu = PlanBroomUpdate(in);
		check(hostMenu.updateGameplay && hostMenu.processNetwork && hostMenu.cleanDelta == 0.05f && !hostMenu.localInputActive,
			"a visitor's broom keeps cleaning while the host menu is open, but the host's own hand does not count");
		in.sharedRunActive = false;
		check(PlanBroomUpdate(in).cleanDelta == 0.0f, "host with no active shared run does not advance");

		in.host = false; in.client = true; in.localInputActive = true; in.sharedRunActive = true;
		auto client = PlanBroomUpdate(in);
		check(client.applyReplicatedState && !client.updateGameplay && !client.processNetwork && client.cleanDelta == 0.0f,
			"a client only applies authoritative snapshots");

		in = BroomUpdateInputs{};
		in.gameplayReady = true; in.localInputActive = false; in.delta = 0.05f;   // offline, paused/menu
		check(PlanBroomUpdate(in).cleanDelta == 0.0f, "offline pause or menu does not advance cleaning");
		in.localInputActive = true; in.runFinished = true;
		check(PlanBroomUpdate(in).cleanDelta == 0.0f, "a finished run does not advance cleaning");
		in.runFinished = false; in.delta = -1.0f;
		check(PlanBroomUpdate(in).cleanDelta == 0.0f, "invalid deltas are ignored");
	}

	void CheckBroomSceneWithoutOptionalRewards()
	{
		physics::PhysicsWorld world;
		physics::PhysicsScene scene(world);
		std::vector<SceneObject> objects;

		SceneObject floor = MakeObject("floor", { 0.0f, 0.0f, -0.5f }, glm::vec3(0.0f), glm::vec3(1.0f));
		floor.fisica = { true, physics::BodyType::Static, physics::BodyShape::Box,
			{ 10.0f, 10.0f, 0.5f }, glm::vec3(0.0f), 0.0f };
		objects.push_back(floor);

		SceneObject broom = MakeObject("obj_escoba", { 1.5f, 3.0f, 0.9f },
			{ 90.0f, 10.1362429f, 90.0f }, glm::vec3(0.25f));
		broom.fisica = { true, physics::BodyType::Dynamic, physics::BodyShape::Box,
			{ 0.42753f, 3.2748f, 1.0f }, { 0.0f, -0.27636f, 0.0f }, 0.25f };
		const int broomIndex = static_cast<int>(objects.size());
		objects.push_back(broom);

		SceneObject stain = MakeObject("obj_mancha_sangre", { 1.5f, 3.0f, 0.01f },
			{ 0.0f, 0.0f, 25.0f }, { 0.55f, 0.55f, 1.0f });
		objects.push_back(stain);

		SceneObject safe = MakeObject("lab_safe", { 100.0f, 100.0f, 0.0f }, glm::vec3(0.0f), glm::vec3(1.0f));
		safe.fisica = { true, physics::BodyType::Static, physics::BodyShape::Box,
			{ 0.5f, 0.5f, 0.5f }, glm::vec3(0.0f), 0.0f };
		objects.push_back(safe); // La escena integrada no tiene lab_safe_open ni obj_water.

		glb::AnimatedScene animated;
		std::string error;
		const bool sceneCreated = scene.Create(objects, animated, {}, error);
		check(sceneCreated, "create physics for the scene without optional safe rewards");
		if (!sceneCreated) return;
		BroomPuzzleObj puzzle(objects, scene);
		const bool puzzleStarted = puzzle.iniciar();
		check(puzzleStarted, "the missing safe-open variant does not disable the broom puzzle");
		if (!puzzleStarted) return;

		const glm::vec3 originOverStain(1.5f, 1.65f, 1.5f);
		const glm::vec3 direction(0.0f, 1.0f, -0.05f);
		check(scene.HoldDynamicObject(broomIndex, originOverStain, direction), "the broom can be held without optional rewards");
		for (int i = 0; i < 120; ++i) {
			scene.UpdateGrab(originOverStain, direction);
			world.Update(1.0f / 60.0f);
		}
		const glm::mat4 visual = scene.VisualMatrixOf(broomIndex, objects[broomIndex]);
		const glm::vec3 up = glm::normalize(glm::vec3(visual * glm::vec4(0.0f, 1.0f, 0.0f, 0.0f)));
		check(up.z > 0.995f, "the integrated scene still forces the held broom upright");

		const auto contact = puzzle.evaluarContacto();
		if (!contact.touching)
			std::cerr << "broom no-reward contact: " << contact.reason << " local=(" << contact.local.x << ","
				<< contact.local.y << ") dz=" << contact.verticalDistance << " center=(" << contact.broomCenter.x
				<< "," << contact.broomCenter.y << "," << contact.broomCenter.z << ") tip=(" << contact.tip.x << ","
				<< contact.tip.y << "," << contact.tip.z << ")\n";
		check(contact.touching, "the broom bristles contact the stain in the integrated scene");
		for (int i = 0; i < 220 && !puzzle.manchaLimpia(); ++i)
			puzzle.barrer(1.0f / 30.0f);
		check(puzzle.manchaLimpia(), "the stain objective completes without optional safe rewards");
	}
}

int main()
{
	CheckBroomRolePlan();
	CheckBroomSceneWithoutOptionalRewards();
	physics::PhysicsWorld world;
	auto scene = std::make_unique<physics::PhysicsScene>(world);
	std::vector<SceneObject> objects;

	SceneObject floor = MakeObject("suelo", { 0.0f, 0.0f, -0.5f }, glm::vec3(0.0f), glm::vec3(1.0f));
	floor.fisica = { true, physics::BodyType::Static, physics::BodyShape::Box, { 10.0f, 10.0f, 0.5f }, glm::vec3(0.0f), 0.0f };
	objects.push_back(floor);

	// Mismas medidas que escoba.obj en la escena real (eje largo = Y del modelo, cerdas hacia -Y).
	const float scale = 0.25f;
	SceneObject broom = MakeObject("obj_escoba", { 1.5f, 0.0f, 0.9f },
		{ 90.0f, 10.1362429f, 90.0f }, glm::vec3(scale));
	broom.fisica = { true, physics::BodyType::Dynamic, physics::BodyShape::Box,
		{ 0.4275f, 3.2748f, 1.0f }, { 0.0f, -0.2764f, 0.0f }, 0.25f };
	const int broomIndex = static_cast<int>(objects.size());
	objects.push_back(broom);

	SceneObject stain = MakeObject("obj_mancha_sangre", { 1.5f, 3.0f, 0.01f }, glm::vec3(0.0f), { 0.55f, 0.55f, 1.0f });
	const int stainIndex = static_cast<int>(objects.size());
	objects.push_back(stain);

	SceneObject code = MakeObject("obj_puzzle3_codigo", { 1.5f, 3.0f, 0.01f }, glm::vec3(0.0f), { 0.45f, 0.22f, 1.0f });
	const int codeIndex = static_cast<int>(objects.size());
	objects.push_back(code);

	SceneObject key = MakeObject("obj_llave_puzle3", { 1.5f, 3.0f, 0.04f }, { 90.0f, 0.0f, 0.0f }, glm::vec3(0.32f));
	key.fisica = { true, physics::BodyType::Dynamic, physics::BodyShape::Box,
		{ 0.224f, 0.035f, 0.5f }, glm::vec3(0.0f), 0.1f };
	const int keyIndex = static_cast<int>(objects.size());
	objects.push_back(key);

	SceneObject safe = MakeObject("lab_safe", { 100.0f, 100.0f, 0.0f }, glm::vec3(0.0f), glm::vec3(1.0f));
	safe.fisica = { true, physics::BodyType::Static, physics::BodyShape::Box,
		{ 0.5f, 0.5f, 0.5f }, glm::vec3(0.0f), 0.0f };
	const int safeIndex = static_cast<int>(objects.size());
	objects.push_back(safe);
	SceneObject openSafe = MakeObject("lab_safe_open", safe.position, safe.eulerRotation, safe.escala);
	openSafe.visible = false;
	openSafe.fisica = { true, physics::BodyType::Static, physics::BodyShape::Box,
		{ 0.5f, 0.5f, 0.05f }, { 0.0f, 0.0f, -0.45f }, 0.0f };
	const int openSafeIndex = static_cast<int>(objects.size());
	objects.push_back(openSafe);
	SceneObject water = MakeObject("obj_water", { 100.0f, 100.0f, 0.1f }, glm::vec3(0.0f), glm::vec3(1.0f));
	water.fisica = { true, physics::BodyType::Dynamic, physics::BodyShape::Box,
		{ 0.2f, 0.2f, 0.2f }, glm::vec3(0.0f), 0.25f };
	const int waterIndex = static_cast<int>(objects.size());
	objects.push_back(water);

	glb::AnimatedScene animated;
	std::string error;
	if (!scene->Create(objects, animated, {}, error)) {
		std::cerr << "PhysicsScene::Create: " << error << '\n';
		return 1;
	}

	BroomPuzzleObj puzzle(objects, *scene);
	check(puzzle.iniciar(), "initialise the broom puzzle");
	check(!scene->IsObjectEnabled(keyIndex) && !puzzle.llaveDisponible(), "key is hidden until the stain is clean");
	check(objects[safeIndex].visible && !objects[openSafeIndex].visible &&
		scene->IsObjectEnabled(safeIndex) && !scene->IsObjectEnabled(openSafeIndex) &&
		!scene->IsObjectEnabled(waterIndex),
		"the safe starts closed and its water reward is hidden");
	check(objects[stainIndex].material.runtimeTintEnabled && objects[stainIndex].material.runtimeTint.x == 1.0f,
		"the stain starts fully opaque");
	check(objects[codeIndex].material.runtimeTintEnabled && objects[codeIndex].material.runtimeTint.x == 0.0f,
		"the code under the stain starts hidden");
	check(puzzle.aplicarEstadoReplicado(0.5f, true, false, 1, false, false) &&
		std::abs(objects[stainIndex].material.runtimeTint.x - 0.5f) < 1e-5f &&
		std::abs(objects[codeIndex].material.runtimeTint.x - 0.5f) < 1e-5f && puzzle.escobaCogida(),
		"an authoritative mid-clean snapshot restores progress, code visibility, and broom history");
	const auto savedBroomState = puzzle.estado();
	check(puzzle.iniciar() && puzzle.aplicarEstado(savedBroomState) &&
		std::abs(puzzle.progresoLimpieza() - 0.5f) < 1e-5f && puzzle.escobaCogida(),
		"a physics rebuild can recreate the puzzle object without losing authoritative cleaning progress");
	{
		auto replicaObjects = objects;
			physics::PhysicsWorld replicaWorld;
			physics::PhysicsScene replicaScene(replicaWorld);
			std::string replicaError;
			glb::AnimatedScene replicaAnimated;
			check(replicaScene.Create(replicaObjects, replicaAnimated, {}, replicaError, false),
				"client replica physics with kinematic puzzle bodies can be constructed");
			if (replicaScene.BodyCount() > 0) {
				BroomPuzzleObj replicaPuzzle(replicaObjects, replicaScene);
				const bool initializedReplicaPuzzle = replicaPuzzle.iniciar();
				check(initializedReplicaPuzzle, "client initializes the same broom puzzle over kinematic bodies");
				check(initializedReplicaPuzzle && replicaPuzzle.aplicarEstado(savedBroomState) &&
					std::abs(replicaPuzzle.progresoLimpieza() - 0.5f) < 1e-5f,
					"client applies authoritative broom snapshots");
			}
	}
	check(!puzzle.aplicarEstadoReplicado(0.4f, true, true, 0, false, false),
		"a solved remote puzzle cannot have incomplete cleaning progress");
	check(puzzle.aplicarEstadoReplicado(0.0f, false, false, 0, false, false),
		"the initial authoritative puzzle snapshot restores the pristine state");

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
	const auto contact = puzzle.evaluarContacto();
	check(up.z > 0.995f, "the held broom is upright (handle up)");
	check(std::abs(bristleTip.z - 0.0f) < 0.03f, "the bristles rest on the floor, not through it");
	check(bristleTip.z > -0.02f, "the broom never sinks below the floor");
	check(glm::distance(contact.tip, bristleTip) < 0.02f,
		"the cleaning contact point matches the visible broom bristles");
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

	// Lejos de la mancha, la escoba no limpia nada.
	rayOrigin = glm::vec3(1.5f, -1.0f, 1.5f);
	rayDirection = glm::normalize(glm::vec3(0.0f, 1.0f, -0.05f));
	step(120);
	check(!puzzle.escobaSobreMancha(), "away from the stain the broom does not touch it");
	for (int i = 0; i < 30; ++i) game::interaction::UpdateBroomCleaning(context, 1.0f / 30.0f);
	check(objects[stainIndex].material.runtimeTint.x == 1.0f, "sweeping elsewhere leaves the stain intact");

	// Llevar la escoba sobre la mancha: se adelanta al jugador hasta que las cerdas la cubren.
	glm::vec3 broomPosition(0.0f);
	for (int i = 0; i < 40 && !puzzle.escobaSobreMancha(); ++i) {
		scene->DynamicObjectPosition(broomIndex, broomPosition);
		rayOrigin.y += std::clamp(3.0f - broomPosition.y, -0.5f, 0.5f);
		step(30);
	}
	check(puzzle.escobaSobreMancha(), "the held broom can be passed over the stain");

	float lastOpacity = 1.0f, lastCode = 0.0f;
	bool monotonic = true, cleanedNow = false;
	const float dt = 1.0f / 30.0f;
	const int frames = static_cast<int>(BroomPuzzleObj::kCleanSeconds / dt) + 10;
	for (int i = 0; i < frames && !cleanedNow; ++i) {
		step(1);
		cleanedNow = game::interaction::UpdateBroomCleaning(context, dt);
		const float opacity = objects[stainIndex].material.runtimeTint.x;
		const float code = objects[codeIndex].material.runtimeTint.x;
		monotonic = monotonic && opacity <= lastOpacity + 1.0e-6f && code >= lastCode - 1.0e-6f;
		lastOpacity = opacity;
		lastCode = code;
		if (i == frames / 3) check(opacity > 0.0f && opacity < 1.0f && code > 0.0f && code < 1.0f,
			"the stain fades gradually while the code appears, not instantly");
	}
	check(monotonic, "the stain only gets more transparent and the code more visible");
	check(cleanedNow && puzzle.manchaLimpia() && lastOpacity == 0.0f && lastCode == 1.0f,
		"the stain ends fully transparent and the code fully visible");
	check(puzzle.llaveDisponible() && scene->IsObjectEnabled(keyIndex), "the key appears when the stain is clean");
	check(!game::interaction::UpdateBroomCleaning(context, dt), "the completion event (puzzle3.code_found) fires only once");

	rayOrigin = glm::vec3(100.0f, 99.0f, 0.0f);
	rayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::EnterCode && target.indiceDinamico == safeIndex,
		"the closed safe uses the code-entry interaction even while the broom is held");
	rayOrigin = glm::vec3(1.5f, -1.0f, 1.5f);
	rayDirection = glm::normalize(glm::vec3(0.0f, 1.0f, -0.05f));
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::DropBroom, "a clean floor still lets E drop the broom");

	// 5) Recoger la llave una sola vez.
	game::interaction::HandleInteractInput(context);
	check(!scene->HasGrab(), "the broom is released");
	glm::vec3 keyPosition(0.0f);
	scene->DynamicObjectPosition(keyIndex, keyPosition);
	// La escoba soltada puede haber caido junto a la llave: se apunta desde arriba.
	step(60);
	scene->DynamicObjectPosition(keyIndex, keyPosition);
	rayOrigin = keyPosition + glm::vec3(0.0f, 0.0f, 1.0f);
	rayDirection = glm::vec3(0.0f, 0.0f, -1.0f);
	refreshTarget();
	check(target.indiceDinamico == keyIndex && target.texto.find("llave") != std::string::npos, "the key is reachable by the shared ray");
	game::interaction::Interact(context);
	check(puzzle.llaveRecogida() && !scene->IsObjectEnabled(keyIndex) && keyEvents == 1, "the key is collected once");
	check(!puzzle.recogerLlave(keyIndex), "duplicate pickup rejected");

	for (char digit : std::string("4695")) puzzle.cerradura().Press(digit);
	check(puzzle.cerradura().Submit() == game::puzzle3::CodeLock::Result::Correct &&
		puzzle.actualizarCajaFuerte() && !objects[safeIndex].visible && objects[openSafeIndex].visible &&
		!scene->IsObjectEnabled(safeIndex) && scene->IsObjectEnabled(openSafeIndex) && scene->IsObjectEnabled(waterIndex),
		"the correct code opens the safe, enables its floor, and reveals the water");
	for (int i = 0; i < 120; ++i) world.Update(1.0f / 60.0f);
	glm::vec3 waterPosition(0.0f);
	check(scene->DynamicObjectPosition(waterIndex, waterPosition) &&
		std::abs(waterPosition.z - (openSafe.position.z - 0.2f)) < 0.03f,
		"the revealed water rests on the open safe floor instead of falling through");
	rayOrigin = waterPosition - glm::vec3(0.0f, 1.0f, 0.0f);
	rayDirection = glm::vec3(0.0f, 1.0f, 0.0f);
	refreshTarget();
	check(target.accion == game::interaction::InteractionAction::PickUp && target.indiceDinamico == waterIndex,
		"the revealed water can be targeted for pickup inside the open safe");

	// V7.5: el vaso se guarda como objeto de mision (mano libre), sin duplicarse ni poder perderse.
	check(puzzle.vasoDisponible() && !puzzle.vasoGuardado() && !game::interaction::UpdateWaterStorage(context),
		"the glass stays in the safe until somebody takes it");
	check(scene->TryGrab(rayOrigin, rayDirection) == waterIndex, "the glass is grabbed from the open safe");
	check(game::interaction::UpdateWaterStorage(context) && puzzle.vasoGuardado() && !puzzle.vasoDisponible() &&
		!scene->HasGrab() && !scene->IsObjectEnabled(waterIndex),
		"taking the glass stores it as a mission item: hand free and body hidden");
	check(!game::interaction::UpdateWaterStorage(context) && puzzle.guardarVaso(), "storing twice is a no-op (no duplication)");
	{
		const auto stored = puzzle.estado();
		check(stored.waterStored && puzzle.aplicarEstado(stored) && puzzle.vasoGuardado() && !scene->IsObjectEnabled(waterIndex) &&
			objects[openSafeIndex].visible && !objects[safeIndex].visible,
			"a late joiner or a rebuilt scene keeps the glass stored and the safe open");
		check(!puzzle.aplicarEstadoReplicado(1.0f, true, false, 0, true, false, true),
			"the glass cannot be stored before the code is solved");
		check(puzzle.aplicarEstadoReplicado(1.0f, true, true, 0, false, true, false) && puzzle.vasoDisponible() &&
			scene->IsObjectEnabled(waterIndex), "an authoritative snapshot without the flag puts the glass back in the safe once");
		check(puzzle.aplicarEstado(stored) && puzzle.vasoGuardado() && !scene->IsObjectEnabled(waterIndex), "and stores it again");
	}

	// 6) Una partida nueva lo reinicia todo.
	check(puzzle.iniciar() && !puzzle.llaveRecogida() && !puzzle.manchaLimpia() &&
		!scene->IsObjectEnabled(keyIndex) && scene->IsObjectEnabled(safeIndex) && !objects[openSafeIndex].visible &&
		!scene->IsObjectEnabled(openSafeIndex) && !scene->IsObjectEnabled(waterIndex) &&
		objects[stainIndex].material.runtimeTint.x == 1.0f,
		"a new run restores the stain and closed safe, and hides both rewards");

	if (failures == 0) std::cout << "BroomPuzzleTests OK\n";
	return failures;
}
