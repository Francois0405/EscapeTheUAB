// Piezas escondidas del puzle 1 sobre la escena real: deben poder verse y cogerse desde una zona
// caminable, el tablero sigue bloqueado hasta tener las dos y el estado sobrevive a reconstrucciones.
#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/gameplay/navigation/NavGrid.h"
#include "src/gameplay/navigation/NavMap.h"
#include "src/physics/PhysicsScene.h"
#include "src/scene/SceneLoader.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>

namespace
{
	int failures = 0;
	void check(bool condition, const std::string& message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}

	int IndexOf(const SceneData& scene, const std::string& id)
	{
		for (std::size_t i = 0; i < scene.objetos.size(); ++i)
			if (scene.objetos[i].id == id) return static_cast<int>(i);
		return -1;
	}

	// Recorrido completo sin red con la misma consulta de interaccion que usan teclado, mando y Quest.
	void Gameplay(SceneData& scene, physics::PhysicsWorld& world, std::unique_ptr<physics::PhysicsScene>& physicsScene,
		glb::AnimatedScene& animated, const std::vector<int>& copies, const std::vector<glm::vec3>& eyes)
	{
		const int real6 = IndexOf(scene, "obj_pieza6"), real14 = IndexOf(scene, "obj_pieza14");
		const int key = IndexOf(scene, "obj_llave_puzle1");
		auto puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
		check(puzzle->iniciar(), "initialise the real puzzle");
		check(puzzle->piezasEscondidas() == 2 && puzzle->piezasEncontradas() == 0, "two hidden pieces, none found");
		check(physicsScene->IsObjectEnabled(copies[0]) && physicsScene->IsObjectEnabled(copies[1]), "copies visible at start");
		check(!physicsScene->IsObjectEnabled(real6) && !physicsScene->IsObjectEnabled(real14), "board pieces 6 and 14 missing at start");
		const auto initial = puzzle->estado();
		check(initial.flags == 0, "initial state carries no found bits");
		int movable = -1;
		for (int piece = 1; piece <= 15 && movable < 0; ++piece) {
			const int index = IndexOf(scene, "obj_pieza" + std::to_string(piece));
			check(!puzzle->puedeMoverObjeto(index) && !puzzle->intentarMoverObjeto(index), "board locked before finding the pieces");
		}
		check(puzzle->estado().tiles == initial.tiles, "locked board did not change");

		netgame::NetworkGame network;
		std::unique_ptr<netgame::GlbDoors> doors;
		game::interaction::InteractionTarget target;
		bool charging = false;
		float chargeSeconds = 0.0f;
		const bool debugPanels = false;
		int keyEvents = 0;
		glm::vec3 origin(0.0f), direction(0.0f, 1.0f, 0.0f);
		const auto makeContext = [&] {
			return game::interaction::InteractionContext{
				scene.objetos, puzzle.get(), nullptr, physicsScene, world, network, animated, doors, target, charging,
				chargeSeconds, debugPanels,
				[] { return true; }, [] { return false; }, [] { return false; },
				[&](glm::vec3& o, glm::vec3& d) { o = origin; d = direction; },
				[] { return 0.0; },
				[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
				[] {}, [](float) {},
				[&](game::tutorial::Event event) { if (event == game::tutorial::Event::PuzzleKey) ++keyEvents; }
			};
		};
		const auto aim = [&](std::size_t which) {
			glm::vec3 position(0.0f);
			physicsScene->DynamicObjectPosition(copies[which], position);
			origin = eyes[which];
			direction = glm::normalize(position - origin);
		};

		aim(0);
		target = game::interaction::FindInteractionTarget(makeContext());
		check(target.indiceDinamico == copies[0] && target.texto.find("Recoger pieza") != std::string::npos,
			"aiming at a hidden piece offers collecting it");
		game::interaction::Interact(makeContext());
		check(!physicsScene->HasGrab(), "collecting never grabs");
		check(puzzle->piezasEncontradas() == 1 && physicsScene->IsObjectEnabled(real6), "piece 6 appears on the board");
		glm::vec3 placed(0.0f);
		physicsScene->DynamicObjectPosition(real6, placed);
		int cell = 0;
		while (puzzle->estado().tiles[cell] != 6) ++cell;
		check(glm::distance(placed, puzzle->posicionCasilla(cell / 4, cell % 4)) < 0.1f, "piece 6 sits on its cell");

		check(physicsScene->IsObjectEnabled(copies[0]), "copy stays visible while it shrinks");
		const float full = glm::length(glm::vec3(physicsScene->VisualMatrixOf(copies[0], scene.objetos[copies[0]])[0]));
		const glm::vec3 authoredScale = scene.objetos[copies[0]].escala;
		puzzle->actualizar(0.0f);
		puzzle->actualizar(0.2f);
		const float half = glm::length(glm::vec3(physicsScene->VisualMatrixOf(copies[0], scene.objetos[copies[0]])[0]));
		check(half < full * 0.8f && half > full * 0.3f, "pickup animation progresses with time");
		check(scene.objetos[copies[0]].escala == authoredScale, "animation never edits the scene object");
		puzzle->actualizar(0.5f);
		check(!physicsScene->IsObjectEnabled(copies[0]), "copy disappears after the animation");
		check(!puzzle->recogerPiezaEscondida(copies[0]), "a found piece cannot be collected again");
		target = game::interaction::FindInteractionTarget(makeContext());
		check(target.indiceDinamico != copies[0], "a collected copy is no longer targeted");
		check(!puzzle->puedeMoverObjeto(real6), "one piece is not enough to unlock the board");
		check(!puzzle->llaveRecogida() && keyEvents == 0, "pieces are not the puzzle reward");

		// Reconstruccion de fisica a mitad de partida.
		const auto halfway = puzzle->estado();
		puzzle.reset();
		auto rebuilt = std::make_unique<physics::PhysicsScene>(world);
		std::string error;
		check(rebuilt->Create(scene.objetos, animated, {}, error), "rebuild physics");
		physicsScene = std::move(rebuilt);
		puzzle = std::make_unique<SlidingPuzzleObj>(scene.objetos, *physicsScene);
		check(puzzle->iniciar() && puzzle->aplicarEstado(halfway, &error), "restore the puzzle after the rebuild");
		check(puzzle->piezasEncontradas() == 1 && !physicsScene->IsObjectEnabled(copies[0]) &&
			physicsScene->IsObjectEnabled(copies[1]) && physicsScene->IsObjectEnabled(real6) &&
			!physicsScene->IsObjectEnabled(real14), "rebuild keeps which pieces were found");

		aim(1);
		target = game::interaction::FindInteractionTarget(makeContext());
		check(target.indiceDinamico == copies[1], "second piece is targeted");
		game::interaction::Interact(makeContext());
		puzzle->actualizar(1.0f);
		check(puzzle->todasLasPiezasEncontradas() && physicsScene->IsObjectEnabled(real14) &&
			!physicsScene->IsObjectEnabled(copies[1]), "both pieces found");

		check(puzzle->resolverDeveloper() && puzzle->estaResuelto() && puzzle->llaveDisponible(),
			"the initial board is solvable with legal moves");
		check(keyEvents == 0, "solving alone does not emit the key event");
		check(game::interaction::CollectSlidingPuzzleKey(makeContext(), key) && keyEvents == 1 && puzzle->llaveRecogida(),
			"collecting the key emits the reward event once");
		check(!game::interaction::CollectSlidingPuzzleKey(makeContext(), key) && keyEvents == 1, "key only once");
		check(puzzle->desbloquearPuerta() && puzzle->puertaDesbloqueada(), "the key unlocks the lab door");

		// Partida nueva sobre la misma fisica.
		check(puzzle->iniciar() && puzzle->estado().flags == 0 && puzzle->piezasEncontradas() == 0, "new run resets the pieces");
		check(physicsScene->IsObjectEnabled(copies[0]) && physicsScene->IsObjectEnabled(copies[1]) &&
			!physicsScene->IsObjectEnabled(real6) && !physicsScene->IsObjectEnabled(real14), "new run hides them again");

		// El salto de desarrollo tambien pasa por las piezas.
		check(puzzle->resolverDeveloper() && puzzle->llaveDisponible() && puzzle->todasLasPiezasEncontradas(),
			"developer skip collects the pieces first");
	}
}

int main()
{
	SceneData scene;
	std::string error;
	const auto path = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
	if (!LoadSceneDataJson(path, scene, error)) { std::cerr << "FAIL: scene load: " << error << '\n'; return 1; }

	physics::PhysicsWorld world;
	auto physicsSceneOwner = std::make_unique<physics::PhysicsScene>(world);
	physics::PhysicsScene& physicsScene = *physicsSceneOwner;
	glb::AnimatedScene animated;
	if (!physicsScene.Create(scene.objetos, animated, {}, error)) { std::cerr << "FAIL: physics: " << error << '\n'; return 1; }
	for (int step = 0; step < 300; ++step) world.Update(1.0f / 60.0f);

	const game::nav::NavMap map = game::nav::BuildNavMap(scene, -3.05f);
	game::nav::NavGrid grid;
	grid.Build(map);
	const glm::vec2 spawn(scene.spawn.pies.x, scene.spawn.pies.y);

	std::vector<glm::vec3> eyes;
	std::vector<int> copies;
	for (const char* id : { "obj_pieza6_copy", "obj_pieza14_copy" }) {
		int index = -1;
		for (std::size_t i = 0; i < scene.objetos.size(); ++i)
			if (scene.objetos[i].id == id) index = static_cast<int>(i);
		check(index >= 0, std::string("scene contains ") + id);
		if (index < 0) continue;
		glm::vec3 position(0.0f);
		check(physicsScene.DynamicObjectPosition(index, position), std::string("physics body for ") + id);
		const glm::vec3 authored = scene.objetos[index].position;
		std::cout << id << ": authored (" << authored.x << ", " << authored.y << ", " << authored.z << ") settled ("
			<< position.x << ", " << position.y << ", " << position.z << ")\n";

		// Busca un punto caminable desde el que un rayo desde los ojos toca la pieza dentro del alcance.
		bool reachable = false;
		float bestDistance = 1.0e9f;
		glm::vec3 bestEye(0.0f);
		for (float dx = -2.0f; dx <= 2.0f; dx += 0.1f) for (float dy = -2.0f; dy <= 2.0f; dy += 0.1f) {
			const glm::vec2 stand(position.x + dx, position.y + dy);
			if (!grid.Walkable(stand) || grid.FindPath(spawn, stand).empty()) continue;
			const glm::vec3 eye(stand, -3.05f + physics::PlayerDimensions::AlturaOjos);
			const glm::vec3 delta = position - eye;
			const float distance = glm::length(delta);
			if (distance > physics::PhysicsScene::AlcanceDeAgarre || distance >= bestDistance) continue;
			const physics::IdCuerpo body = world.BodyAtRayEnd(eye, delta / distance, physics::PhysicsScene::AlcanceDeAgarre);
			if (physicsScene.IndexObjectOfBody(body) != index) continue;
			reachable = true;
			bestDistance = distance;
			bestEye = eye;
		}
		check(reachable, std::string("visible and within interaction range from a walkable spot: ") + id);
		if (reachable) {
			std::cout << "  reachable from (" << bestEye.x << ", " << bestEye.y << ") at " << bestDistance << " m\n";
			eyes.push_back(bestEye);
			copies.push_back(index);
		}
		check(glm::distance(position, authored) < 0.1f, std::string("stays where it was placed: ") + id);
	}
	if (copies.size() == 2) Gameplay(scene, world, physicsSceneOwner, animated, copies, eyes);
	if (failures == 0) std::cout << "HiddenPieceTests: PASS\n";
	return failures;
}
