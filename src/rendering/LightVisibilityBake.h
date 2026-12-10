#pragma once

// Baked light visibility for phong_shdrML. Pure CPU, no GL: desktop uploads the result as 3D textures.
//
// Everything baked here is GEOMETRY ONLY. Lamp state (on/off, colour, intensity, flicker) stays a runtime uniform, so
// switching, dimming or flickering a lamp never needs a new bake.
//  - visibility (fine grid, 4 RGBA8 textures, 16 channels): visibility (0..1) of lamp k from each voxel centre,
//    averaged over the same 4 area samples the shader uses. Static blockers only (12 direct boxes + wall panels).
//    Animated doors stay a runtime test in the shader.
//  - bounce (coarse grid, half resolution, 4 RGBA8 textures, 16 channels): attenuation * room fade of the old
//    per-lamp bounce probe for lamp k at UNIT luminance; the shader multiplies by the lamp's current luminance.
// Channel k belongs to a lamp identified by id + geometry (LampKey). A moved, renamed or new lamp has no matching
// channel and uses the exact per-fragment path until the next bake; deleting a lamp never shifts the others.
// The segment tests are line-by-line ports of segmentoBloqueadoPorArquitectura / segmentoBloqueadoParaRebote /
// portalBoxBlocks, so the bake sees the same boxes (and the same caps) as the live shader.

#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace rendering
{
	constexpr int kBakedLampChannels = 16;   // 4 RGBA8 textures; lamps beyond this use the exact path

	struct LightVisibilityGrid
	{
		bool valid = false;
		glm::vec3 origin{0.0f};
		float voxel = 0.2f;
		glm::ivec3 dim{0};                 // fine grid; always even so the bounce grid covers exactly the same extent
		int lampCount = 0;
		std::array<std::uint64_t, kBakedLampChannels> lampKeys{};   // 0 = channel unused
		std::array<std::vector<std::uint8_t>, 4> texels;   // visibility, RGBA8, x fastest, then y, then z
		std::array<std::vector<std::uint8_t>, 4> bounce;   // coarse (dim / 2) bounce at unit luminance
		glm::ivec3 bounceDim() const { return dim / 2; }
		glm::vec3 size() const { return glm::vec3(dim) * voxel; }
		glm::vec3 voxelCentre(int x, int y, int z) const { return origin + (glm::vec3(x, y, z) + 0.5f) * voxel; }
		glm::vec3 bounceCentre(int x, int y, int z) const { return origin + (glm::vec3(x, y, z) + 0.5f) * (2.0f * voxel); }
		// Channel of the lamp with this key, or -1 (not baked, moved or edited).
		int ChannelOf(std::uint64_t key) const
		{
			if (!valid || key == 0) return -1;
			for (int k = 0; k < lampCount && k < kBakedLampChannels; ++k) if (lampKeys[static_cast<std::size_t>(k)] == key) return k;
			return -1;
		}
	};

	// Identity + geometry of a lamp, everything the bake reads and nothing that is runtime state. Never 0.
	inline std::uint64_t LampGeometryKey(const SceneLight& l)
	{
		std::uint64_t h = 1469598103934665603ull;
		const auto bytes = [&h](const void* data, std::size_t size) {
			const auto* p = static_cast<const unsigned char*>(data);
			for (std::size_t i = 0; i < size; ++i) { h ^= p[i]; h *= 1099511628211ull; }
		};
		bytes(l.id.data(), l.id.size());
		const float values[] = {l.position.x, l.position.y, l.position.z, l.spotDirection.x, l.spotDirection.y, l.spotDirection.z,
			l.spotCosCutoff, l.areaAxisU.x, l.areaAxisU.y, l.areaAxisU.z, l.areaAxisV.x, l.areaAxisV.y, l.areaAxisV.z,
			l.areaHalfSize.x, l.areaHalfSize.y, l.attenuation.x, l.attenuation.y};
		bytes(values, sizeof(values));
		const unsigned char flags[2] = {static_cast<unsigned char>(l.restricted), static_cast<unsigned char>(l.areaSource)};
		bytes(flags, sizeof(flags));
		return h ? h : 1ull;
	}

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

	// `lamps` = BuildDeclaredLamps (every declared lamp, scene order); only the first kBakedLampChannels are baked.
	// `maxWorkers` only limits how many threads share the slices; the result is bit-identical for any value (each slice is
	// independent). The default keeps the desktop behaviour; Quest passes a small number so the bake does not starve the XR threads.
	inline LightVisibilityGrid BakeLightVisibility(const OccluderSet& occluders, const std::vector<SceneLight>& lamps_,
		float voxel = 0.2f, std::size_t maxVoxels = 1500000, unsigned maxWorkers = 8)
	{
		using namespace bake_detail;
		LightVisibilityGrid grid;
		if (lamps_.empty() || voxel <= 0.0f) return grid;
		const std::size_t lampCount = std::min<std::size_t>(lamps_.size(), kBakedLampChannels);

		glm::vec3 lo(1.0e9f), hi(-1.0e9f);
		for (std::size_t k = 0; k < lampCount; ++k)
		{
			lo = glm::min(lo, glm::vec3(lamps_[k].position));
			hi = glm::max(hi, glm::vec3(lamps_[k].position));
		}
		// Coverage: rooms around the lamps, the floor below them (probe radius is 6 m) and a little above.
		lo -= glm::vec3(2.75f, 2.75f, 4.0f);
		hi += glm::vec3(2.75f, 2.75f, 0.6f);
		const glm::vec3 extent = hi - lo;
		glm::ivec3 dim;
		for (;;)
		{
			dim = glm::max(glm::ivec3(glm::ceil(extent / voxel)), glm::ivec3(1));
			dim = (dim + glm::ivec3(1)) / 2 * 2;   // even: the half-resolution bounce grid spans exactly the same box
			if (static_cast<std::size_t>(dim.x) * static_cast<std::size_t>(dim.y) * static_cast<std::size_t>(dim.z) <= maxVoxels) break;
			voxel *= 1.1f;
		}
		grid.origin = lo; grid.voxel = voxel; grid.dim = dim; grid.lampCount = static_cast<int>(lampCount);

		const StaticOccluders blockers = Gather(occluders);
		std::vector<Lamp> lamps;
		for (std::size_t k = 0; k < lampCount; ++k)
		{
			lamps.push_back(MakeLamp(lamps_[k]));
			grid.lampKeys[k] = LampGeometryKey(lamps_[k]);
		}

		const std::size_t voxelCount = static_cast<std::size_t>(dim.x) * dim.y * dim.z;
		for (auto& plane : grid.texels) plane.assign(voxelCount * 4, 0);
		const glm::ivec3 cdim = grid.bounceDim();
		const std::size_t coarseCount = static_cast<std::size_t>(cdim.x) * cdim.y * cdim.z;
		for (auto& plane : grid.bounce) plane.assign(coarseCount * 4, 0);

		constexpr float probeDrop = 0.75f, probeRadius = 6.0f;
		const auto bakeSlice = [&](int z)
		{
			for (int y = 0; y < dim.y; ++y)
				for (int x = 0; x < dim.x; ++x)
				{
					const glm::vec3 p = grid.voxelCentre(x, y, z);
					std::array<float, 16> channel{};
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
					}
					const std::size_t texel = ((static_cast<std::size_t>(z) * dim.y + y) * dim.x + x) * 4;
					for (int c = 0; c < 16; ++c)
						grid.texels[static_cast<std::size_t>(c / 4)][texel + static_cast<std::size_t>(c % 4)] = ToByte(channel[static_cast<std::size_t>(c)]);
				}
		};
		const auto bakeBounceSlice = [&](int z)
		{
			for (int y = 0; y < cdim.y; ++y)
				for (int x = 0; x < cdim.x; ++x)
				{
					const glm::vec3 p = grid.bounceCentre(x, y, z);
					const std::size_t texel = ((static_cast<std::size_t>(z) * cdim.y + y) * cdim.x + x) * 4;
					for (std::size_t k = 0; k < lamps.size(); ++k)
					{
						const glm::vec3 probe = lamps[k].position - glm::vec3(0.0f, 0.0f, probeDrop);
						const float probeDistance = glm::length(p - probe);
						if (probeDistance >= probeRadius || BounceBlocked(blockers, probe, p)) continue;
						const float attenuation = 1.0f / (1.0f + lamps[k].attenuationQL.y * probeDistance +
							lamps[k].attenuationQL.x * probeDistance * probeDistance);
						const float roomFade = 1.0f - Smoothstep(probeRadius * 0.68f, probeRadius, probeDistance);
						grid.bounce[k / 4][texel + k % 4] = ToByte(attenuation * roomFade);   // unit luminance
					}
				}
		};

		const unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, std::max(1u, maxWorkers));
		std::vector<std::thread> threads;
		for (unsigned w = 0; w < workers; ++w)
			threads.emplace_back([&, w]
			{
				for (int z = static_cast<int>(w); z < dim.z; z += static_cast<int>(workers)) bakeSlice(z);
				for (int z = static_cast<int>(w); z < cdim.z; z += static_cast<int>(workers)) bakeBounceSlice(z);
			});
		for (auto& t : threads) t.join();
		grid.valid = true;
		return grid;
	}
}
