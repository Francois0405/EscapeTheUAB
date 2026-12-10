#pragma once

#include <cstddef>
#include <cstdint>

namespace scene::objtextures
{
	struct CacheStats
	{
		std::uint64_t requests = 0;
		std::uint64_t actualLoads = 0;
		std::uint64_t hits = 0;
		std::uint64_t misses = 0;
		std::uint64_t loadFailures = 0;
		std::uint64_t sharedByContent = 0;   // aciertos de una ruta distinta con contenido identico
		std::size_t uniqueLoaded = 0;
		std::size_t activeReferences = 0;
		std::uint64_t estimatedBytes = 0;
	};

	CacheStats GetCacheStats();
}
