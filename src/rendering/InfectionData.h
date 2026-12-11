#pragma once
// Parser for infection_roots.bin (written by tools/hirity_infection/generate.py). No OpenGL here.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace rendering::infection
{
	struct RootVertex
	{
		float center[3];
		float direction[3];   // radial unit vector; final position = center + direction * radius * grow
		float radius;
		float appear;         // run seconds at which this ring starts to exist
		float phase;          // per-chain pulse phase 0..1
		float along;          // metres along the chain
		float angle;          // ring angle (0 = side facing away from the surface)
	};
	static_assert(sizeof(RootVertex) == 44, "binary layout");

	struct RootSector { std::uint32_t firstIndex, indexCount; float center[3]; float radius; };

	struct RootsData
	{
		std::vector<RootVertex> vertices;
		std::vector<std::uint32_t> indices;
		std::vector<RootSector> sectors;
		std::size_t Triangles() const { return indices.size() / 3; }
	};

	inline bool ParseRoots(const std::vector<char>& bytes, RootsData& out, std::string& error)
	{
		auto fail = [&](const char* m) { error = m; return false; };
		if (bytes.size() < 20 || std::memcmp(bytes.data(), "HIN9", 4) != 0) return fail("bad magic");
		std::uint32_t head[4];
		std::memcpy(head, bytes.data() + 4, sizeof(head));
		if (head[0] != 1) return fail("unsupported version");
		const std::size_t vc = head[1], ic = head[2], sc = head[3];
		const std::size_t need = 20 + sc * 24 + vc * sizeof(RootVertex) + ic * 4;
		if (bytes.size() != need || ic % 3 != 0) return fail("size mismatch");
		RootsData d;
		const char* p = bytes.data() + 20;
		d.sectors.resize(sc);
		for (auto& s : d.sectors) { std::memcpy(&s, p, 24); p += 24; }
		d.vertices.resize(vc);
		std::memcpy(d.vertices.data(), p, vc * sizeof(RootVertex)); p += vc * sizeof(RootVertex);
		d.indices.resize(ic);
		std::memcpy(d.indices.data(), p, ic * 4);
		for (const auto i : d.indices) if (i >= vc) return fail("index out of range");
		for (const auto& s : d.sectors) if (std::size_t(s.firstIndex) + s.indexCount > ic) return fail("sector out of range");
		out = std::move(d);
		return true;
	}

	inline bool LoadRoots(const std::filesystem::path& path, RootsData& out, std::string& error)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) { error = "cannot open " + path.string(); return false; }
		std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		return ParseRoots(bytes, out, error);
	}
}
