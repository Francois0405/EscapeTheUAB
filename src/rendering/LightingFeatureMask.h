#pragma once

// Benchmark kill switches for phong_shdrML (uniform uLightingFeatureMask). 0 = original behaviour, so a renderer
// that never sets the uniform (Quest, tests) is unchanged. A set bit really removes that work from the shader;
// the diagnostic views (uLightingDebugMode 1-4) still compute everything and only change what is returned.
// Only for measurement: ENTORNVGI_LIGHT_MASK=<integer or 0x hex>. Nothing here ships a different look by default.

#include <cstdlib>

namespace rendering
{
	enum LightingFeatureBit : int
	{
		kDisableSceneLamps      = 1 << 0,   // slots 4..16: direct light, area samples, bounce probes
		kDisableBounceProbe     = 1 << 1,   // indirect probe + its 24 architectural occluders
		kDisableDirectOccluders = 1 << 2,   // OBB shadows of the scene lamps (static architecture)
		kForceSingleAreaSample  = 1 << 3,   // area lamps use their centre only
		kDisableFlashlightShadow= 1 << 4,   // slot 3 occlusion (depth atlas / box fallback)
		kDisableNormalMap       = 1 << 5,
		kDisableSpecular        = 1 << 6,
		kDisablePortalOccluders = 1 << 7,   // wall sections with apertures + animated doors
		kDisableBakedGrid       = 1 << 8,   // desktop: ignore the baked visibility grid (live ray casts, as master)
	};

	inline int BenchLightingFeatureMask()
	{
		static const int mask = []
		{
			const char* value = std::getenv("ENTORNVGI_LIGHT_MASK");
			return value && *value ? static_cast<int>(std::strtol(value, nullptr, 0)) : 0;
		}();
		return mask;
	}
}
