#pragma once

#include "src/animation/GlbAnimatedObjects.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/scene/SceneLoader.h"

#include <limits>
#include <vector>

namespace game::interaction
{
	enum class WorldTargetKind { None, DynamicObject, AnimatedObject, SceneObject };

	struct WorldTarget
	{
		WorldTargetKind kind = WorldTargetKind::None;
		int objectIndex = -1;
		glb::AnimatedObject* animatedObject = nullptr;
		float distance = std::numeric_limits<float>::infinity();
	};

	// Select the nearest physics-visible gameplay target using the same ray for desktop and XR.
	WorldTarget FindWorldTarget(const std::vector<SceneObject>& sceneObjects,
		const physics::PhysicsScene& physicsScene, const physics::PhysicsWorld& physicsWorld,
		glb::AnimatedScene& animatedObjects, const glm::vec3& origin, const glm::vec3& direction,
		physics::IdCuerpo ignoredBody = physics::CuerpoInvalido);
}
