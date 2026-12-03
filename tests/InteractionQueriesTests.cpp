#include "src/gameplay/interaction/InteractionQueries.h"

#include <iostream>

namespace
{
	int failures = 0;
	void check(bool condition, const char* message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}
}

int main()
{
	physics::PhysicsWorld world;
	physics::PhysicsScene scene(world);
	std::vector<SceneObject> objects(1);
	objects[0].id = "dynamic_test_object";
	objects[0].position = { 2.0f, 0.0f, 1.0f };
	objects[0].eulerRotation = glm::vec3(0.0f);
	objects[0].escala = glm::vec3(1.0f);
	objects[0].fisica.presente = true;
	objects[0].fisica.tipo = physics::BodyType::Dynamic;
	objects[0].fisica.forma = physics::BodyShape::Box;
	objects[0].fisica.halfExtents = glm::vec3(0.25f);
	objects[0].fisica.masa = 1.0f;
	glb::AnimatedScene animated;
	std::string error;
	check(scene.Create(objects, animated, {}, error), "create the shared dynamic test scene");
	if (failures != 0) return failures;

	const glm::vec3 origin(0.0f, 0.0f, 1.0f);
	const glm::vec3 direction(1.0f, 0.0f, 0.0f);
	auto target = game::interaction::FindWorldTarget(objects, scene, world, animated, origin, direction);
	check(target.kind == game::interaction::WorldTargetKind::DynamicObject && target.objectIndex == 0,
		"return a dynamic object selected by the gameplay ray");
	check(target.distance > 1.7f && target.distance < 1.8f, "return the nearest physics impact distance");

	check(world.CreateStaticBox({ 1.0f, 0.0f, 1.0f }, { 0.2f, 0.5f, 0.5f }) != physics::CuerpoInvalido,
		"create a static occluder in front of the dynamic object");
	target = game::interaction::FindWorldTarget(objects, scene, world, animated, origin, direction);
	check(target.kind == game::interaction::WorldTargetKind::None,
		"do not select an object behind a wall or unrelated static collider");

	if (failures == 0) std::cout << "InteractionQueriesTests: PASS\n";
	return failures;
}
