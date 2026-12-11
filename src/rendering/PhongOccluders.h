#pragma once

// Occluder data for phong_shdrML (light/bounce blocked by static colliders). Pure and shared: desktop uploads it
// to the PhongOccludersBlock UBO each time the scene changes, Quest does the same with the identical bytes.
// std140: 80 bytes per box. Extra lists reserve aperture panels and animated doors independently.

#include "src/physics/PhysicsScene.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <cmath>
#include <vector>

namespace rendering
{
	constexpr int kMaxDirectOccluders = 12;
	constexpr int kMaxIndirectOccluders = 24;
	constexpr int kMaxFlashlightOccluders = 24;
	constexpr int kMaxPortalWallOccluders = 32;
	constexpr int kMaxAnimatedOccluders = 24;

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
		std::array<OccluderGpu, kMaxPortalWallOccluders> portalWalls{};
		std::array<OccluderGpu, kMaxAnimatedOccluders> animated{};
	};
	static_assert(sizeof(OccluderGpu) == 80, "std140: mat4 + vec4 take 80 bytes");
	static_assert(sizeof(OccluderBlock) == 9280, "12+24+24+32+24 std140 boxes");
	static_assert(sizeof(OccluderBlock) <= 16384, "Fits the guaranteed GL/GLES uniform block size");

	struct OccluderSet
	{
		OccluderBlock block;
		int direct = 0, indirect = 0;
	};

	// Encode a box using the exact local space of its rendered transform.
	inline OccluderGpu MakePortalOccluder(const glm::mat4& localToWorld, const glm::vec3& half)
	{
		OccluderGpu result{};
		const glm::mat4 inverse = glm::inverse(localToWorld);
		std::copy_n(glm::value_ptr(inverse), 16, result.worldToLocal);
		for (int axis = 0; axis < 3; ++axis) result.half[axis] = half[axis];
		result.half[3] = 1.0f;
		return result;
	}

	// The rendered leaves and frames use the named GLB nodes in the current pose.
	// This list is rebuilt every frame, independent of the static-scene cache.
	inline std::array<OccluderGpu, kMaxAnimatedOccluders> BuildAnimatedOccluders(
		const std::vector<SceneAnimatedObject>& definitions, const glb::AnimatedScene& animated)
	{
		std::array<OccluderGpu, kMaxAnimatedOccluders> result{};
		std::size_t count = 0;
		// Moving leaves first, so static frames cannot exhaust the dedicated budget.
		for (const auto type : {physics::BodyType::Kinematic, physics::BodyType::Static})
			for (const auto& definition : definitions)
			{
				const auto instance = std::find_if(animated.objetos.begin(), animated.objetos.end(),
					[&](const auto& o) { return o.id == definition.id; });
				if (instance == animated.objetos.end() || !instance->modelo || instance->escala <= 0.0f) continue;
				const glm::mat4 base = glb::ObjectBaseMatrix(*instance) * glb::YUpToZUpMatrix();
				for (const auto& collider : definition.colisionadores)
				{
					if (collider.tipo != type || glm::any(glm::lessThanEqual(collider.halfExtents, glm::vec3(0.0f)))) continue;
					const int node = glb::FindNodeByName(*instance->modelo, collider.nodo);
					if (node < 0) continue;
					const glm::mat4 world = glm::translate(base * glb::NodeWorldMatrix(*instance->modelo, instance->pose, node),
						collider.desplazamiento);
					if (std::abs(glm::determinant(world)) < 1.0e-8f) continue;
					if (count == result.size()) return result;
					result[count++] = MakePortalOccluder(world, collider.halfExtents);
				}
			}
		return result;
	}

	// SERVER enclosure: two solid boundary walls otherwise fall beyond the legacy
	// direct/indirect OBB budgets. Reserve them in the existing portal-wall list.
	// The front wall and east corridor wall already use real aperture sections.
	inline bool HasServerRoom(const std::vector<SceneObject>& objects)
	{
		return std::any_of(objects.begin(), objects.end(), [](const SceneObject& o) {
			return o.id == "hirity_core_left_wall";
		});
	}

	inline bool IsServerRoomSolidWall(const SceneObject& object)
	{
		return object.fisica.presente && object.fisica.tipo == physics::BodyType::Static &&
			(!object.pared.presente || object.pared.aperturas.empty()) &&
			(object.id == "hirity_core_left_wall" || object.id == "pared_sur_s3_copy");
	}

	// Every static physics object occludes direct light; only objects of category "architecture" block bounce,
	// so a chair under a table still gets local fill without light jumping to another room.
	inline OccluderSet BuildOccluders(const std::vector<SceneObject>& objects)
	{
		OccluderSet set;
		std::size_t portalCount = 0;
		const bool serverRoom = HasServerRoom(objects);
		if (serverRoom) {
			for (const SceneObject& object : objects) {
				if (!IsServerRoomSolidWall(object)) continue;
				if (portalCount == set.block.portalWalls.size()) break;
				// Full scaled transform maps the collider offset and half size exactly.
				const glm::mat4 collider = glm::translate(physics::ObjectMatrix(object), object.fisica.desplazamiento);
				set.block.portalWalls[portalCount++] = MakePortalOccluder(collider, object.fisica.halfExtents);
			}
		}
		for (const SceneObject& object : objects) {
			if (!object.fisica.presente || object.fisica.tipo != physics::BodyType::Static) continue;
			if (serverRoom && IsServerRoomSolidWall(object)) continue;
			const glm::mat4 objectMatrix = physics::ObjectMatrix(object);
			glm::mat4 rotation(1.0f);
			rotation = glm::rotate(rotation, glm::radians(object.eulerRotation.z), glm::vec3(0, 0, 1));
			rotation = glm::rotate(rotation, glm::radians(object.eulerRotation.y), glm::vec3(0, 1, 0));
			rotation = glm::rotate(rotation, glm::radians(object.eulerRotation.x), glm::vec3(1, 0, 0));
			// Keep apertures empty. A single solid OBB would block open doors and windows.
			if (object.pared.presente && !object.pared.aperturas.empty()) {
				std::vector<SceneWallSection> sections;
				std::string error;
				if (GenerateWallSections(glm::abs(object.escala) * object.fisica.halfExtents,
					object.pared.aperturas, sections, error)) {
					for (const auto& section : sections) {
						if (portalCount == set.block.portalWalls.size()) break;
						const glm::vec3 center = object.position + glm::vec3(rotation * glm::vec4(section.centroLocal, 0.0f));
						set.block.portalWalls[portalCount++] = MakePortalOccluder(
							glm::translate(glm::mat4(1.0f), center) * rotation, section.mitad);
					}
					continue;
				}
			}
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
