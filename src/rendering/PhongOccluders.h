#pragma once

// Occluder data for phong_shdrML (light/bounce blocked by static colliders). Pure and shared: desktop uploads it
// to the PhongOccludersBlock UBO each time the scene changes, Quest does the same with the identical bytes.
// std140 layout: mat4 + vec4 = 80 bytes per occluder, 12 direct + 24 indirect = 2880 bytes.

#include "src/physics/PhysicsScene.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace rendering
{
	constexpr int kMaxDirectOccluders = 12;
	constexpr int kMaxIndirectOccluders = 24;

	struct alignas(16) OccluderGpu
	{
		float worldToLocal[16]{};
		float half[4]{};
	};
	struct alignas(16) OccluderBlock
	{
		std::array<OccluderGpu, kMaxDirectOccluders> direct{};
		std::array<OccluderGpu, kMaxIndirectOccluders> indirect{};
	};
	static_assert(sizeof(OccluderGpu) == 80, "std140: mat4 + vec4 take 80 bytes");
	static_assert(sizeof(OccluderBlock) == 2880, "12+24 occluders in std140 take 2880 bytes");

	struct OccluderSet
	{
		OccluderBlock block;
		int direct = 0, indirect = 0;
	};

	// Every static physics object occludes direct light; only objects of category "architecture" block bounce,
	// so a chair under a table still gets local fill without light jumping to another room.
	inline OccluderSet BuildOccluders(const std::vector<SceneObject>& objects)
	{
		OccluderSet set;
		for (const SceneObject& object : objects) {
			if (!object.fisica.presente || object.fisica.tipo != physics::BodyType::Static) continue;
			const glm::mat4 objectMatrix = physics::ObjectMatrix(object);
			glm::mat4 rotation(1.0f);
			rotation = glm::rotate(rotation, glm::radians(object.eulerRotation.z), glm::vec3(0, 0, 1));
			rotation = glm::rotate(rotation, glm::radians(object.eulerRotation.y), glm::vec3(0, 1, 0));
			rotation = glm::rotate(rotation, glm::radians(object.eulerRotation.x), glm::vec3(1, 0, 0));
			const glm::vec3 center = glm::vec3(objectMatrix * glm::vec4(object.fisica.desplazamiento, 1.0f));
			const glm::mat4 colliderWorld = glm::translate(glm::mat4(1.0f), center) * rotation;
			const glm::vec3 half = glm::abs(object.escala) * object.fisica.halfExtents;
			const glm::mat4 inverse = glm::inverse(colliderWorld);
			const auto write = [&](OccluderGpu& slot) {
				std::copy_n(glm::value_ptr(inverse), 16, slot.worldToLocal);
				for (int axis = 0; axis < 3; ++axis) slot.half[axis] = half[axis];
			};
			if (set.direct < kMaxDirectOccluders) write(set.block.direct[static_cast<std::size_t>(set.direct++)]);
			if (object.categoria == "architecture" && set.indirect < kMaxIndirectOccluders) write(set.block.indirect[static_cast<std::size_t>(set.indirect++)]);
		}
		return set;
	}
}
