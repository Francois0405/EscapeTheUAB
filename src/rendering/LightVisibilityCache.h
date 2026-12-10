#pragma once

// Persistent cache for the baked lamp-visibility grid (LightVisibilityBake.h). Pure CPU, no GL, no globals.
//
// The key hashes everything the bake reads: the static occluder boxes, every baked lamp (id, position, cone, area,
// attenuation) and the bake parameters. Lamp state (on/off, colour, intensity, flicker), the animated doors and the
// flashlight do not enter the key: they never reach the grid. Any change to the bake maths
// must bump kLightVisibilityBakeVersion so old files are ignored instead of trusted.
// Files are machine-local (raw float bytes, native endianness); a damaged, truncated or foreign file is rejected.

#include "src/rendering/LightVisibilityBake.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace rendering
{
	constexpr std::uint32_t kLightVisibilityBakeVersion = 2;

	namespace cache_detail
	{
		struct Fnv
		{
			std::uint64_t h = 1469598103934665603ull;
			void Bytes(const void* data, std::size_t size)
			{
				const auto* p = static_cast<const unsigned char*>(data);
				for (std::size_t i = 0; i < size; ++i) { h ^= p[i]; h *= 1099511628211ull; }
			}
			template <class T> void Value(const T& v) { Bytes(&v, sizeof(T)); }
		};

		struct Header
		{
			char magic[8];
			std::uint32_t version;
			std::uint32_t reserved;
			std::uint64_t key;
			std::int32_t dim[3];
			std::int32_t lampCount;
			float origin[3];
			float voxel;
			std::uint64_t dataHash;
			std::uint64_t lampKeys[kBakedLampChannels];
		};
		constexpr char kMagic[8] = {'L', 'V', 'I', 'S', 'G', 'R', 'D', '2'};
		constexpr std::size_t kMaxVoxels = 4u * 1000u * 1000u;

		inline std::uint64_t HashPlanes(const LightVisibilityGrid& grid)
		{
			Fnv f;
			for (const auto& plane : grid.texels) f.Bytes(plane.data(), plane.size());
			for (const auto& plane : grid.bounce) f.Bytes(plane.data(), plane.size());
			return f.h;
		}
	}

	inline std::uint64_t LightVisibilityKey(const OccluderSet& occluders, const std::vector<SceneLight>& lights,
		float voxel = 0.2f, std::size_t maxVoxels = 1500000)
	{
		cache_detail::Fnv f;
		f.Value(kLightVisibilityBakeVersion);
		f.Value(voxel); f.Value(static_cast<std::uint64_t>(maxVoxels));
		f.Value(occluders.direct); f.Value(occluders.indirect);
		for (int i = 0; i < occluders.direct; ++i) f.Value(occluders.block.direct[static_cast<std::size_t>(i)]);
		for (int i = 0; i < occluders.indirect; ++i) f.Value(occluders.block.indirect[static_cast<std::size_t>(i)]);
		for (const OccluderGpu& wall : occluders.block.portalWalls)
		{
			if (wall.half[3] < 0.5f) break;   // same terminator as the shader and the baker
			f.Value(wall);
		}
		const std::size_t lamps = std::min<std::size_t>(lights.size(), kBakedLampChannels);
		f.Value(static_cast<std::uint64_t>(lamps));
		for (std::size_t k = 0; k < lamps; ++k) f.Value(LampGeometryKey(lights[k]));
		return f.h;
	}

	inline std::string LightVisibilityFileName(std::uint64_t key)
	{
		char name[40];
		std::snprintf(name, sizeof(name), "lightvis_%016llx.bin", static_cast<unsigned long long>(key));
		return name;
	}

	// Atomic: written to a temporary file and renamed, so a crash never leaves a half file under the final name.
	inline bool SaveLightVisibility(const std::filesystem::path& directory, std::uint64_t key, const LightVisibilityGrid& grid)
	{
		using namespace cache_detail;
		if (!grid.valid) return false;
		std::error_code ec;
		std::filesystem::create_directories(directory, ec);
		if (ec) return false;
		Header header{};
		std::memcpy(header.magic, kMagic, sizeof(kMagic));
		header.version = kLightVisibilityBakeVersion; header.key = key;
		header.dim[0] = grid.dim.x; header.dim[1] = grid.dim.y; header.dim[2] = grid.dim.z;
		header.lampCount = grid.lampCount;
		header.origin[0] = grid.origin.x; header.origin[1] = grid.origin.y; header.origin[2] = grid.origin.z;
		header.voxel = grid.voxel; header.dataHash = HashPlanes(grid);
		for (std::size_t k = 0; k < kBakedLampChannels; ++k) header.lampKeys[k] = grid.lampKeys[k];
		const std::filesystem::path finalPath = directory / LightVisibilityFileName(key);
		const std::filesystem::path tempPath = finalPath.string() + ".tmp";
		{
			std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
			if (!out) return false;
			out.write(reinterpret_cast<const char*>(&header), sizeof(header));
			for (const auto& plane : grid.texels) out.write(reinterpret_cast<const char*>(plane.data()), static_cast<std::streamsize>(plane.size()));
			for (const auto& plane : grid.bounce) out.write(reinterpret_cast<const char*>(plane.data()), static_cast<std::streamsize>(plane.size()));
			if (!out) { out.close(); std::filesystem::remove(tempPath, ec); return false; }
		}
		std::filesystem::rename(tempPath, finalPath, ec);
		if (ec) { std::filesystem::remove(tempPath, ec); return false; }
		return true;
	}

	inline bool LoadLightVisibility(const std::filesystem::path& directory, std::uint64_t key, LightVisibilityGrid& grid)
	{
		using namespace cache_detail;
		std::ifstream in(directory / LightVisibilityFileName(key), std::ios::binary);
		if (!in) return false;
		Header header{};
		in.read(reinterpret_cast<char*>(&header), sizeof(header));
		if (!in || std::memcmp(header.magic, kMagic, sizeof(kMagic)) != 0 || header.version != kLightVisibilityBakeVersion || header.key != key) return false;
		if (header.dim[0] <= 0 || header.dim[1] <= 0 || header.dim[2] <= 0 || !(header.voxel > 0.0f)) return false;
		constexpr std::int32_t kMaxDim = 4096;   // per axis, so the product below cannot wrap before it is checked
		if (header.dim[0] > kMaxDim || header.dim[1] > kMaxDim || header.dim[2] > kMaxDim) return false;
		const std::size_t voxels = static_cast<std::size_t>(header.dim[0]) * static_cast<std::size_t>(header.dim[1]) * static_cast<std::size_t>(header.dim[2]);
		if (voxels > kMaxVoxels || header.dim[0] % 2 != 0 || header.dim[1] % 2 != 0 || header.dim[2] % 2 != 0) return false;   // checked before allocating
		if (header.lampCount < 0 || header.lampCount > kBakedLampChannels) return false;
		LightVisibilityGrid loaded;
		for (auto& plane : loaded.texels)
		{
			plane.resize(voxels * 4);
			in.read(reinterpret_cast<char*>(plane.data()), static_cast<std::streamsize>(plane.size()));
			if (!in) return false;
		}
		for (auto& plane : loaded.bounce)
		{
			plane.resize(voxels / 8 * 4);
			in.read(reinterpret_cast<char*>(plane.data()), static_cast<std::streamsize>(plane.size()));
			if (!in) return false;
		}
		char extra = 0;
		if (in.read(&extra, 1) || in.gcount() != 0) return false;   // trailing bytes: not our file
		if (HashPlanes(loaded) != header.dataHash) return false;
		loaded.dim = {header.dim[0], header.dim[1], header.dim[2]};
		loaded.origin = {header.origin[0], header.origin[1], header.origin[2]};
		loaded.voxel = header.voxel; loaded.lampCount = header.lampCount;
		for (std::size_t k = 0; k < kBakedLampChannels; ++k) loaded.lampKeys[k] = header.lampKeys[k];
		loaded.valid = true;
		grid = std::move(loaded);
		return true;
	}
}
