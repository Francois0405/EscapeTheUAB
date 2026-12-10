#include "framework.h"
#include "src/rendering/GpuTextureCache.h"
#include "src/rendering/TextureCacheKey.h"

#include <filesystem>
#include <iostream>

namespace
{
	using namespace rendering::texcache;

	struct State
	{
		TextureRegistry registry;
		FileHashMemo memo;
		std::uint64_t failures = 0;
	};

	State& GetState()
	{
		static State state;
		return state;
	}

	static_assert(constants::kGlRgba == GL_RGBA && constants::kGlRepeat == GL_REPEAT
		&& constants::kGlLinear == GL_LINEAR && constants::kGlLinearMipmapLinear == GL_LINEAR_MIPMAP_LINEAR,
		"constantes GL de TextureCacheKey.h desalineadas");
	static_assert(constants::kSoilMipmaps == SOIL_FLAG_MIPMAPS && constants::kSoilTextureRepeats == SOIL_FLAG_TEXTURE_REPEATS
		&& constants::kSoilInvertY == SOIL_FLAG_INVERT_Y && constants::kSoilDdsLoadDirect == SOIL_FLAG_DDS_LOAD_DIRECT,
		"banderas SOIL de TextureCacheKey.h desalineadas");
}

namespace gputexcache
{
	Acquired AcquireMaterialFile(const std::string& absolutePath, MaterialLoader loader)
	{
		State& s = GetState();
		ContentHash hash;
		if (!s.memo.Hash(std::filesystem::path(absolutePath), hash)) { ++s.failures; return {}; }
		const TextureKey key = MaterialFileKey(hash);
		if (const auto existing = s.registry.Acquire(key)) return { *existing, false };
		const GLint id = loader != nullptr ? loader(absolutePath.c_str()) : 0;
		if (id <= 0) { ++s.failures; return {}; }
		s.registry.Insert(key, static_cast<unsigned int>(id));
		return { static_cast<unsigned int>(id), true };
	}

	Acquired AcquireObjFile(const std::string& absolutePath)
	{
		State& s = GetState();
		ContentHash hash;
		if (!s.memo.Hash(std::filesystem::path(absolutePath), hash)) { ++s.failures; return {}; }
		const TextureKey key = ObjFileKey(hash);
		if (const auto existing = s.registry.Acquire(key)) return { *existing, false };
		const GLuint id = SOIL_load_OGL_texture(absolutePath.c_str(), SOIL_LOAD_AUTO, SOIL_CREATE_NEW_ID, constants::kObjSoilFlags);
		if (id == 0) { ++s.failures; return {}; }
		s.registry.Insert(key, id);
		return { id, true };
	}

	Acquired AcquireGlbImage(const unsigned char* bytes, std::size_t size)
	{
		State& s = GetState();
		if (bytes == nullptr || size == 0) { ++s.failures; return {}; }
		const TextureKey key = GlbImageKey(HashBytes(bytes, size));
		if (const auto existing = s.registry.Acquire(key)) return { *existing, false };
		const GLuint id = SOIL_load_OGL_texture_from_memory(bytes, static_cast<int>(size), SOIL_LOAD_AUTO,
			SOIL_CREATE_NEW_ID, constants::kGlbSoilFlags);
		if (id == 0) { ++s.failures; return {}; }
		s.registry.Insert(key, id);
		return { id, true };
	}

	bool AddRef(unsigned int id) { return GetState().registry.AddRef(id); }

	bool Release(unsigned int id)
	{
		if (id == 0) return false;
		if (GetState().registry.Release(id) != TextureRegistry::ReleaseResult::Destroy) return false;
		GLuint name = id;
		glDeleteTextures(1, &name);
		return true;
	}

	std::size_t DeleteAll()
	{
		const std::vector<Handle> handles = GetState().registry.Drain();
		for (const Handle handle : handles)
		{
			GLuint name = handle;
			glDeleteTextures(1, &name);
		}
		GetState().memo.Clear();
		return handles.size();
	}

	bool Contains(unsigned int id) { return GetState().registry.Contains(id); }

	Stats GetStats()
	{
		const State& s = GetState();
		Stats out;
		out.requests = s.registry.GetStats().requests;
		out.created = s.registry.GetStats().inserted;
		out.shared = s.registry.GetStats().shared;
		out.failures = s.failures;
		out.filesHashed = s.memo.GetStats().filesHashed;
		out.hashMemoHits = s.memo.GetStats().memoHits;
		out.uniqueTextures = s.registry.UniqueCount();
		out.activeReferences = s.registry.TotalRefs();
		return out;
	}
}
