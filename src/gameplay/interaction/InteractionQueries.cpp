#include "src/gameplay/interaction/InteractionQueries.h"

#include <algorithm>

namespace game::interaction
{
	WorldTarget FindWorldTarget(const std::vector<SceneObject>& sceneObjects,
		const physics::PhysicsScene& physicsScene, const physics::PhysicsWorld& physicsWorld,
		glb::AnimatedScene& animatedObjects, const glm::vec3& origin, const glm::vec3& direction)
	{
		float distance = std::numeric_limits<float>::infinity();
		const float reach = std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION);
		const physics::IdCuerpo body = physicsWorld.BodyAtRayEnd(origin, direction, reach, &distance);
		if (body == physics::CuerpoInvalido) return {};

		const int dynamicIndex = physicsScene.DynamicObjectOfBody(body);
		if (dynamicIndex >= 0 && dynamicIndex < static_cast<int>(sceneObjects.size()))
			return { WorldTargetKind::DynamicObject, dynamicIndex, nullptr, distance };

		const int sceneObjectIndex = physicsScene.IndexObjectOfBody(body);
		if (sceneObjectIndex >= 0 && sceneObjectIndex < static_cast<int>(sceneObjects.size()))
			return { WorldTargetKind::SceneObject, sceneObjectIndex, nullptr, distance };

		const int animatedIndex = physicsScene.AnimatedObjectOfBody(body);
		if (animatedIndex < 0 || animatedIndex >= static_cast<int>(animatedObjects.objetos.size())) return {};
		glb::AnimatedObject* target = glb::FindInteractableObject(animatedObjects, origin, direction);
		if (target != &animatedObjects.objetos[animatedIndex]) return {};
		return { WorldTargetKind::AnimatedObject, -1, target, distance };
	}
}
