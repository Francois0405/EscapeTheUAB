#pragma once

#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <span>

namespace app
{
	inline bool RebuildEditedPhysics(std::unique_ptr<physics::PhysicsScene>& scene, physics::PhysicsWorld& world,
		const std::vector<SceneObject>& objects, std::span<const std::string> previousIds,
		const std::function<bool()>& rebuild)
	{
		const int grabbed = scene ? scene->GrabbedObject() : -1;
		if (grabbed < 0 || static_cast<std::size_t>(grabbed) >= previousIds.size()) return rebuild();

		const std::string id = previousIds[grabbed];
		const glm::vec3 center = world.PoseOf(world.HeldBody()).position;
		const glm::vec3 destination = world.HoldDestination();
		if (!rebuild()) return false;

		const auto object = std::find_if(objects.begin(), objects.end(), [&](const SceneObject& item) { return item.id == id; });
		if (object == objects.end()) return true;
		const int index = static_cast<int>(object - objects.begin());
		if (scene->IsObjectEnabled(index) && scene->TeleportDynamicObject(index, center))
			scene->HoldDynamicObject(index, destination, glm::vec3(0.0f));
		return true;
	}
}
