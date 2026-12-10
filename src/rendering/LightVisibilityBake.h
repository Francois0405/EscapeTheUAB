#pragma once

// Baked light visibility for phong_shdrML. Pure CPU, no GL: desktop uploads the result as four RGBA8 3D textures.
//
// What it replaces: the per-fragment ray casts of phong_shdrML.frag against the static occluder boxes.
//  - channels 0..12: visibility (0..1) of scene lamp k (shader slot 4+k) from each voxel centre, averaged over the
//    same 4 area samples the shader used. Static blockers only: the 12 direct boxes + wall panels of OccluderBlock.
//    Animated doors stay a runtime test in the shader.
//  - channel 13: the bounce "probe" availability (the old per-lamp probe under each luminaire), summed over lamps
//    and stored as clamp(2*sum, 0, 1) - exactly the value the shader feeds into its indirect term.
// The segment tests are line-by-line ports of segmentoBloqueadoPorArquitectura / segmentoBloqueadoParaRebote /
// portalBoxBlocks, so the bake sees the same boxes (and the same caps) as the live shader did.

#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace rendering
{
	constexpr int kBakedLampChannels = kMaxLights - kFirstSceneLightSlot; // 13
	constexpr int kBakedBounceChannel = kBakedLampChannels;               // channel 13 (texture 3, .g)

	struct LightVisibilityGrid
	{
		bool valid = false;
		glm::vec3 origin{0.0f};
		float voxel = 0.2f;
		glm::ivec3 dim{0};
		int lampCount = 0;
		std::array<std::vector<std::uint8_t>, 4> texels; // RGBA8, x fastest, then y, then z
		glm::vec3 size() const { return glm::vec3(dim) * voxel; }
		glm::vec3 voxelCentre(int x, int y, int z) const { return origin + (glm::vec3(x, y, z) + 0.5f) * voxel; }
	};

	namespace bake_detail
	{
		struct Box { glm::mat4 worldToLocal; glm::vec3 half; };

		inline Box ToBox(const OccluderGpu& gpu)
		{
			return { glm::make_mat4(gpu.worldToLocal), glm::vec3(gpu.half[0], gpu.half[1], gpu.half[2]) };
		}

		inline float Smoothstep(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		// Port of the "direct" / "indirect" box loop (same quirks: emitter inside the box blocks, parallel-axis rule).
		inline bool BlockedByBoxes(const std::vector<Box>& boxes, const glm::vec3& from, const glm::vec3& to, float margenT)
		{
			for (const Box& box : boxes)
			{
				const glm::vec3 origen = glm::vec3(box.worldToLocal * glm::vec4(from, 1.0f));
				const glm::vec3 destino = glm::vec3(box.worldToLocal * glm::vec4(to, 1.0f));
				const glm::vec3 direccion = destino - origen;
				const glm::vec3 slack = box.half + glm::vec3(1.0e-5f);
				const bool origenDentro = glm::all(glm::lessThanEqual(glm::abs(origen), slack));
				const bool destinoDentro = glm::all(glm::lessThanEqual(glm::abs(destino), slack));
				if (origenDentro && !destinoDentro) return true;
				float entrada = 0.0f, salida = 1.0f;
				bool interseca = true;
				for (int eje = 0; eje < 3; ++eje)
				{
					if (std::abs(direccion[eje]) < 1.0e-7f)
					{
						if (origen[eje] < -box.half[eje] || origen[eje] > box.half[eje]) interseca = false;
					}
					else
					{
						const float t0 = (-box.half[eje] - origen[eje]) / direccion[eje];
						const float t1 = ( box.half[eje] - origen[eje]) / direccion[eje];
						entrada = std::max(entrada, std::min(t0, t1));
						salida = std::min(salida, std::max(t0, t1));
					}
				}
				if (interseca && entrada <= salida && salida > margenT && salida < 1.0f - margenT) return true;
			}
			return false;
		}

		// Port of portalBoxBlocks() over the wall panels (animated doors are NOT baked).
		inline bool BlockedByPortalWalls(const std::vector<Box>& boxes, const glm::vec3& origin, const glm::vec3& target)
		{
			const float distance = glm::length(target - origin);
			if (distance < 1.0e-4f) return false;
			const float margin = 0.005f / distance;
			for (const Box& box : boxes)
			{
				const glm::vec3 a = glm::vec3(box.worldToLocal * glm::vec4(origin, 1.0f));
				const glm::vec3 b = glm::vec3(box.worldToLocal * glm::vec4(target, 1.0f));
				const glm::vec3& h = box.half;
				if (glm::any(glm::greaterThan(glm::min(a, b), h)) || glm::any(glm::lessThan(glm::max(a, b), -h))) continue;
				const glm::vec3 ray = b - a;
				float enter = 0.0f, leave = 1.0f;
				bool miss = false;
				for (int axis = 0; axis < 3 && !miss; ++axis)
				{
					if (std::abs(ray[axis]) < 1.0e-7f)
					{
						if (std::abs(a[axis]) > h[axis]) miss = true;
					}
					else
					{
						const float t0 = (-h[axis] - a[axis]) / ray[axis];
						const float t1 = ( h[axis] - a[axis]) / ray[axis];
						enter = std::max(enter, std::min(t0, t1));
						leave = std::min(leave, std::max(t0, t1));
						if (leave < enter) miss = true;
					}
				}
				if (!miss && leave > std::max(enter, margin) && leave < 1.0f - margin) return true;
			}
			return false;
		}

		struct StaticOccluders
		{
			std::vector<Box> direct, indirect, portalWalls;
		};

		inline StaticOccluders Gather(const OccluderSet& set)
		{
			StaticOccluders result;
			for (int i = 0; i < set.direct; ++i) result.direct.push_back(ToBox(set.block.direct[static_cast<std::size_t>(i)]));
			for (int i = 0; i < set.indirect; ++i) result.indirect.push_back(ToBox(set.block.indirect[static_cast<std::size_t>(i)]));
			for (const OccluderGpu& wall : set.block.portalWalls)
			{
				if (wall.half[3] < 0.5f) break; // same terminator the shader uses
				result.portalWalls.push_back(ToBox(wall));
			}
			return result;
		}

		// segmentoBloqueadoPorArquitectura() without the animated doors.
		inline bool DirectBlocked(const StaticOccluders& o, const glm::vec3& from, const glm::vec3& to)
		{
			const float length = glm::length(to - from);
			if (length < 1.0e-4f) return false;
			if (BlockedByBoxes(o.direct, from, to, 0.01f / length)) return true;
			return BlockedByPortalWalls(o.portalWalls, from, to);
		}

		// segmentoBloqueadoParaRebote() without the animated doors.
		inline bool BounceBlocked(const StaticOccluders& o, const glm::vec3& from, const glm::vec3& to)
		{
			const float length = glm::length(to - from);
			if (length < 1.0e-4f) return false;
			if (BlockedByBoxes(o.indirect, from, to, 0.01f / length)) return true;
			return BlockedByPortalWalls(o.portalWalls, from, to);
		}

		struct Lamp
		{
			glm::vec3 position{0.0f};
			std::array<glm::vec3, 4> samples{};
			int sampleCount = 1;
			bool restricted = false;
			glm::vec3 direction{0.0f, 0.0f, -1.0f};
			float cosCull = -2.0f;
			glm::vec2 attenuationQL{0.0f}; // x quadratic, y linear
			float luminance = 0.0f;
		};

		inline Lamp MakeLamp(const SceneLight& light)
		{
			Lamp lamp;
			lamp.position = glm::vec3(light.position);
			lamp.restricted = light.restricted;
			lamp.direction = glm::normalize(light.spotDirection);
			// Cull voxels clearly outside the cone (12 degrees of slack for the trilinear footprint).
			if (light.restricted)
				lamp.cosCull = std::cos(std::min(std::acos(std::clamp(light.spotCosCutoff, -1.0f, 1.0f)) + glm::radians(12.0f), glm::pi<float>()));
			lamp.attenuationQL = {light.attenuation.x, light.attenuation.y};
			const glm::vec3 diffuse = glm::max(glm::vec3(light.diffuse), glm::vec3(0.0f));
			lamp.luminance = std::clamp(glm::dot(diffuse, glm::vec3(0.2126f, 0.7152f, 0.0722f)), 0.0f, 1.0f);
			// Same pattern the shader uses: (+-0.5, +-0.5) times the lamp half size along its axes.
			static constexpr glm::vec2 pattern[4] = {{-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f}};
			lamp.sampleCount = light.areaSource ? 4 : 1;
			for (int s = 0; s < lamp.sampleCount; ++s)
			{
				const glm::vec2 p = light.areaSource ? pattern[s] : glm::vec2(0.0f);
				lamp.samples[static_cast<std::size_t>(s)] = lamp.position +
					(light.areaSource ? light.areaAxisU * p.x * light.areaHalfSize.x + light.areaAxisV * p.y * light.areaHalfSize.y
					                  : glm::vec3(0.0f));
			}
			return lamp;
		}

		inline std::uint8_t ToByte(float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }
	}

	// `lights` must be the exact list uploaded to slots 4.. (BuildSceneLights), in the same order.
	inline LightVisibilityGrid BakeLightVisibility(const OccluderSet& occluders, const std::vector<SceneLight>& lights,
		float voxel = 0.2f, std::size_t maxVoxels = 1500000)
	{
		using namespace bake_detail;
		LightVisibilityGrid grid;
		if (lights.empty() || voxel <= 0.0f) return grid;
		const std::size_t lampCount = std::min<std::size_t>(lights.size(), kBakedLampChannels);

		glm::vec3 lo(1.0e9f), hi(-1.0e9f);
		for (std::size_t k = 0; k < lampCount; ++k)
		{
			lo = glm::min(lo, glm::vec3(lights[k].position));
			hi = glm::max(hi, glm::vec3(lights[k].position));
		}
		// Coverage: rooms around the lamps, the floor below them (probe radius is 6 m) and a little above.
		lo -= glm::vec3(2.75f, 2.75f, 4.0f);
		hi += glm::vec3(2.75f, 2.75f, 0.6f);
		const glm::vec3 extent = hi - lo;
		glm::ivec3 dim;
		for (;;)
		{
			dim = glm::max(glm::ivec3(glm::ceil(extent / voxel)), glm::ivec3(1));
			if (static_cast<std::size_t>(dim.x) * static_cast<std::size_t>(dim.y) * static_cast<std::size_t>(dim.z) <= maxVoxels) break;
			voxel *= 1.1f;
		}
		grid.origin = lo; grid.voxel = voxel; grid.dim = dim; grid.lampCount = static_cast<int>(lampCount);

		const StaticOccluders blockers = Gather(occluders);
		std::vector<Lamp> lamps;
		for (std::size_t k = 0; k < lampCount; ++k) lamps.push_back(MakeLamp(lights[k]));

		const std::size_t voxelCount = static_cast<std::size_t>(dim.x) * dim.y * dim.z;
		for (auto& plane : grid.texels) plane.assign(voxelCount * 4, 0);

		constexpr float probeDrop = 0.75f, probeRadius = 6.0f;
		const auto bakeSlice = [&](int z)
		{
			for (int y = 0; y < dim.y; ++y)
				for (int x = 0; x < dim.x; ++x)
				{
					const glm::vec3 p = grid.voxelCentre(x, y, z);
					std::array<float, 16> channel{};
					float bounce = 0.0f;
					for (std::size_t k = 0; k < lamps.size(); ++k)
					{
						const Lamp& lamp = lamps[k];
						const glm::vec3 toVoxel = p - lamp.position;
						const float distance = glm::length(toVoxel);
						if (!lamp.restricted || distance < 1.0e-4f ||
							glm::dot(toVoxel / distance, lamp.direction) >= lamp.cosCull)
						{
							int visible = 0;
							for (int s = 0; s < lamp.sampleCount; ++s)
								if (!DirectBlocked(blockers, lamp.samples[static_cast<std::size_t>(s)], p)) ++visible;
							channel[k] = static_cast<float>(visible) / static_cast<float>(lamp.sampleCount);
						}
						const glm::vec3 probe = lamp.position - glm::vec3(0.0f, 0.0f, probeDrop);
						const float probeDistance = glm::length(p - probe);
						if (probeDistance < probeRadius && !BounceBlocked(blockers, probe, p))
						{
							const float attenuation = 1.0f / (1.0f + lamp.attenuationQL.y * probeDistance +
								lamp.attenuationQL.x * probeDistance * probeDistance);
							const float roomFade = 1.0f - Smoothstep(probeRadius * 0.68f, probeRadius, probeDistance);
							bounce += attenuation * roomFade * lamp.luminance;
						}
					}
					channel[kBakedBounceChannel] = std::clamp(bounce * 2.0f, 0.0f, 1.0f);
					const std::size_t texel = ((static_cast<std::size_t>(z) * dim.y + y) * dim.x + x) * 4;
					for (int c = 0; c < 16; ++c)
						grid.texels[static_cast<std::size_t>(c / 4)][texel + static_cast<std::size_t>(c % 4)] = ToByte(channel[static_cast<std::size_t>(c)]);
				}
		};

		const unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
		std::vector<std::thread> threads;
		for (unsigned w = 0; w < workers; ++w)
			threads.emplace_back([&, w] { for (int z = static_cast<int>(w); z < dim.z; z += static_cast<int>(workers)) bakeSlice(z); });
		for (auto& t : threads) t.join();
		grid.valid = true;
		return grid;
	}
}
