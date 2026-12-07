#pragma once

// Occluder data for phong_shdrML (light/bounce blocked by static colliders). Pure and shared: desktop uploads it
// to the PhongOccludersBlock UBO each time the scene changes, Quest does the same with the identical bytes.
// std140 layout: mat4 + vec4 = 80 bytes per occluder, 12 direct + 24 indirect + 24 handheld = 4800 bytes.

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
	constexpr int kMaxFlashlightOccluders = 24;

	struct alignas(16) OccluderGpu
	{
		float worldToLocal[16]{};
		float half[4]{};
	};
	struct alignas(16) OccluderBlock
	{
		std::array<OccluderGpu, kMaxDirectOccluders> direct{};
		std::array<OccluderGpu, kMaxIndirectOccluders> indirect{};
		// Separate moving light list: room-lamp and bounce lists stay unchanged.
		std::array<OccluderGpu, kMaxFlashlightOccluders> flashlight{};
	};
	static_assert(sizeof(OccluderGpu) == 80, "std140: mat4 + vec4 take 80 bytes");
	static_assert(sizeof(OccluderBlock) == 4800, "12+24+24 occluders in std140 take 4800 bytes");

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
	// Use live physics boxes: wall openings are already split into panels;
	// doors and movable objects follow their current poses. The player capsule
	// is separate from CollisionBoxes(). Keep the nearest potential blockers,
	// not whichever objects happened to be first in the scene JSON.
	inline std::array<OccluderGpu, kMaxFlashlightOccluders> BuildFlashlightOccluders(
		const std::vector<physics::CollisionBox>& boxes, const glm::vec3& origin,
		const glm::vec3& direction)
	{
		struct Candidate { float distanceSquared; OccluderGpu box; };
		std::vector<Candidate> candidates;
		candidates.reserve(boxes.size());
		const float length = glm::length(direction);
		if (length < 0.0001f) return {};
		const glm::vec3 forward = direction / length;
		for (const auto& box : boxes)
		{
			const glm::vec3 half = box.halfExtents;
			if (glm::any(glm::lessThanEqual(half, glm::vec3(0.0f)))) continue;
			const glm::mat4 worldToLocal = glm::mat4_cast(glm::conjugate(box.pose.eulerRotation)) *
				glm::translate(glm::mat4(1.0f), -box.pose.position);
			const glm::vec3 local(worldToLocal * glm::vec4(origin, 1.0f));
			// A coarse box containing the source must not black out the entire view.
			if (glm::all(glm::lessThanEqual(glm::abs(local), half))) continue;
			const glm::vec3 gap = glm::max(glm::abs(local) - half, glm::vec3(0.0f));
			const float distanceSquared = glm::dot(gap, gap);
			if (distanceSquared > 144.0f) continue;
			// Conservative cone/sphere test. Enlarging by the bounding radius
			// avoids discarding the ends of wide walls and tabletops.
			const glm::vec3 offset = box.pose.position - origin;
			const float along = glm::dot(offset, forward), radius = glm::length(half);
			if (along + radius < 0.0f) continue;
			const float side = glm::length(offset - along * forward);
			if (side > std::max(along, 0.0f) * 1.43f + radius * 1.75f) continue;
			OccluderGpu gpu{};
			std::copy_n(glm::value_ptr(worldToLocal), 16, gpu.worldToLocal);
			for (int axis = 0; axis < 3; ++axis) gpu.half[axis] = half[axis];
			gpu.half[3] = 1.0f; // active entry; zero-initialized tail terminates shader loop.
			candidates.push_back({distanceSquared, gpu});
		}
		std::stable_sort(candidates.begin(), candidates.end(),
			[](const Candidate& a, const Candidate& b) { return a.distanceSquared < b.distanceSquared; });
		std::array<OccluderGpu, kMaxFlashlightOccluders> result{};
		for (std::size_t i = 0; i < std::min(result.size(), candidates.size()); ++i)
			result[i] = candidates[i].box;
		return result;
	}

}
