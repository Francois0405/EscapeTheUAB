// Teleport safety against the REAL scene physics: a valid destination always has floor and a free capsule,
// the straight path to it is clear, and closed doors / walls can never be crossed (open doors can).
#include "src/gameplay/player/Teleport.h"
#include "src/gameplay/interaction/InteractionQueries.h"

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
}

int main()
{
	const std::filesystem::path scenePath = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
	SceneData scene;
	std::string error;
	check(LoadSceneDataJson(scenePath, scene, error), "load scene: " + error);
	if (failures) return failures;
	glb::AnimatedScene animated;
	for (const SceneAnimatedObject& object : scene.animados) {
		const auto modelPath = (scenePath.parent_path() / object.modelo).lexically_normal();
		check(glb::AddAnimatedObject(animated, object.id, modelPath.string(), object.position, object.yawDegrees, error), "load " + object.id);
		if (!object.animation.empty()) {
			auto* instance = glb::FindAnimatedObject(animated, object.id);
			check(instance && glb::SelectAnimation(*instance, object.animation, error), "animation " + object.id);
		}
	}
	physics::PhysicsWorld world;
	physics::PhysicsScene physicsScene(world);
	check(physicsScene.Create(scene.objetos, animated, scene.animados, error), "physics: " + error);
	if (failures) return failures;

	gameplay::player::TeleportQueries queries;
	queries.segmentHit = [&](const glm::vec3& a, const glm::vec3& b, glm::vec3& hit) {
		const glm::vec3 delta = b - a;
		const float length = glm::length(delta);
		if (length < 1.0e-5f) return false;
		float distance = 0.0f;
		if (world.BodyAtRayEnd(a, delta / length, length, &distance) == physics::CuerpoInvalido) return false;
		hit = a + delta / length * distance;
		return true;
	};
	queries.validateFeet = [&](const glm::vec3& candidate, glm::vec3& adjusted) {
		glm::vec3 normal; std::string why;
		return world.ValidatePlayerSpawn(candidate, adjusted, normal, why);
	};
	const gameplay::player::TeleportConfig config;

	glm::vec3 spawnFeet, normal;
	check(world.ValidatePlayerSpawn(scene.spawn.pies, spawnFeet, normal, error), "spawn is valid: " + error);
	if (failures) return failures;

	// 1) Property test: every accepted destination re-validates, is within range, and the path is clear.
	int valid = 0, tried = 0;
	for (int yawStep = 0; yawStep < 24; ++yawStep) {
		for (const float pitchDegrees : {-10.0f, -20.0f, -30.0f, -45.0f}) {
			const float yaw = glm::radians(yawStep * 15.0f), pitch = glm::radians(pitchDegrees);
			const glm::vec3 direction(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
			const auto result = gameplay::player::EvaluateTeleport(queries, config, spawnFeet, spawnFeet + glm::vec3(0.0f, 0.0f, 1.2f), direction);
			++tried;
			if (!result.valid) continue;
			++valid;
			glm::vec3 again, n;
			check(world.ValidatePlayerSpawn(result.feet, again, n, error), "accepted destination keeps floor and a free capsule");
			check(glm::length(glm::vec2(result.feet.x - spawnFeet.x, result.feet.y - spawnFeet.y)) <= config.maxRange + 1e-3f, "accepted destination is within range");
			glm::vec3 blocker;
			check(!queries.segmentHit(spawnFeet + glm::vec3(0, 0, 1.0f), result.feet + glm::vec3(0, 0, 1.0f), blocker), "accepted destination has a clear path");
			check(std::abs(result.feet.z - spawnFeet.z) <= config.maxStep + 1e-3f, "accepted destination is on a comparable floor level");
			check(!result.arc.empty() && glm::length(result.arc.back() - result.hitPoint) < 1e-4f, "the drawn arc ends at the hit");
		}
	}
	std::cout << "teleport property test: " << valid << " valid destinations out of " << tried << " aims\n";
	check(valid > 0, "at least one aim from the spawn lands on valid floor (the open classroom)");
	check(valid < tried, "not every aim is valid (walls, furniture, range and ceiling reject some)");

	// 2) Aiming straight up never produces a destination.
	check(!gameplay::player::EvaluateTeleport(queries, config, spawnFeet, spawnFeet + glm::vec3(0, 0, 1.2f), glm::vec3(0, 0, 1)).valid, "aiming at the ceiling is rejected");
	// 3) Out of range is rejected.
	{
		glm::vec3 adjusted;
		check(!gameplay::player::ValidateTeleportTarget(queries, config, spawnFeet, spawnFeet + glm::vec3(config.maxRange + 3.0f, 0, 0), adjusted), "destinations beyond the range are rejected");
	}

	// 4) Doors: closed doors block the path, open doors allow it.
	int doorsChecked = 0;
	for (std::size_t index = 0; index < animated.objetos.size(); ++index) {
		glb::AnimatedObject& door = animated.objetos[index];
		const glm::vec3 point = glb::InteractionPoint(door);
		const glm::vec3 axes[] = {{1, 0, 0}, {0, 1, 0}};
		bool tested = false;
		for (const glm::vec3& axis : axes) {
			const glm::vec3 sideA = glm::vec3(point.x, point.y, spawnFeet.z) - axis * 1.6f;
			const glm::vec3 sideB = glm::vec3(point.x, point.y, spawnFeet.z) + axis * 1.6f;
			glm::vec3 feetA, feetB, n;
			if (!world.ValidatePlayerSpawn(sideA, feetA, n, error) || !world.ValidatePlayerSpawn(sideB, feetB, n, error)) continue;
			glm::vec3 hit;
			if (!queries.segmentHit(feetA + glm::vec3(0, 0, 1.0f), feetB + glm::vec3(0, 0, 1.0f), hit)) continue;   // this axis does not cross the door
			glm::vec3 adjusted;
			check(!gameplay::player::ValidateTeleportTarget(queries, config, feetA, feetB, adjusted), "closed door '" + door.id + "' blocks teleporting through it");
			glb::ToggleDoor(door);
			for (int step = 0; step < 600; ++step) {
				glb::UpdateAnimatedObjects(animated, 1.0f / 60.0f);
				physicsScene.SyncKinematics(animated);
				world.Update(1.0f / 60.0f);
			}
			if (!queries.segmentHit(feetA + glm::vec3(0, 0, 1.0f), feetB + glm::vec3(0, 0, 1.0f), hit)) {
				check(gameplay::player::ValidateTeleportTarget(queries, config, feetA, feetB, adjusted), "open door '" + door.id + "' allows teleporting through it");
				tested = true;
			}
			break;
		}
		if (tested) { ++doorsChecked; std::cout << "  door '" << door.id << "': blocked closed, passable open\n"; }
	}
	check(doorsChecked >= 1, "at least one door crossing was verified in both states");

	// 5) Regression (independent audit): a barrier that only the knee or head ray touches still blocks the jump.
	{
		gameplay::player::TeleportQueries synthetic;
		synthetic.validateFeet = [](const glm::vec3& c, glm::vec3& adjusted) { adjusted = c; return true; };
		const glm::vec3 from(0, 0, 0), to(3, 0, 0);
		glm::vec3 out;
		synthetic.segmentHit = [](const glm::vec3&, const glm::vec3&, glm::vec3&) { return false; };
		check(gameplay::player::ValidateTeleportTarget(synthetic, config, from, to, out), "with nothing in the way the jump is accepted");
		synthetic.segmentHit = [](const glm::vec3& a, const glm::vec3&, glm::vec3& hit) { hit = a; return a.z < 0.5f; };
		check(!gameplay::player::ValidateTeleportTarget(synthetic, config, from, to, out), "a low barrier (knee ray) blocks the jump");
		synthetic.segmentHit = [](const glm::vec3& a, const glm::vec3&, glm::vec3& hit) { hit = a; return a.z > 1.4f; };
		check(!gameplay::player::ValidateTeleportTarget(synthetic, config, from, to, out), "an overhead obstruction (head ray) blocks the jump");
	}

	if (failures == 0) std::cout << "TeleportTests: PASS\n";
	return failures;
}
