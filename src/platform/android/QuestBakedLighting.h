#pragma once

// GLES side of the baked light-visibility grid on Quest: capability checks, progressive upload of the eight RGBA8 3D
// textures (units 4..11, same sampler names as desktop) and the uniforms of the shared phong_shdrML program.
// All data decisions (where the grid comes from, invalidation, slot -> channel) live in the pure
// src/rendering/BakedLightingController.h; this class only moves its result to the GPU.

#include "src/rendering/BakedLightingController.h"
#include "src/rendering/GlesPhongPatch.h"

#include <GLES3/gl3.h>

#include <array>
#include <cstdint>
#include <vector>

namespace entornvgi::platform::android {

class QuestBakedLightingGl {
public:
	// Program must be linked from the shader patched with bakedLighting = true. Sets the eight sampler uniforms to units
	// 4..11 and uBakedLighting = false (a sampler left at unit 0 next to texture0 would make every draw invalid).
	// Returns false when the device cannot host the grid; the object then stays inert and the exact path is used.
	bool Initialize(GLuint program);
	// Render thread, GL context current, program IN USE. Uploads at most ONE texture per call so a 10 MB grid never costs a
	// frame, and flips uBakedLighting on only when all eight are resident.
	void Step(rendering::BakedLightingController& controller, const std::vector<rendering::SceneLight>& slotLamps);
	// Binds the eight textures to units 4..11 (cheap; called once per draw because other renderers share the units).
	void Bind() const;
	void Release();
	[[nodiscard]] bool Usable() const { return usable_; }
	[[nodiscard]] bool Active() const { return active_; }
	[[nodiscard]] std::uint64_t GpuBytes() const { return gpuBytes_; }

private:
	bool UploadPlane(std::size_t index, const rendering::LightVisibilityGrid& grid);
	void SetEnabled(bool enabled);
	GLuint program_{};
	GLint enabledLocation_{-1}, originLocation_{-1}, invSizeLocation_{-1}, voxelLocation_{-1}, channelLocation_{-1};
	std::array<GLuint, rendering::gles::kBakedTextureCount> textures_{};
	bool usable_{}, active_{};
	int max3dSize_{};
	std::uint64_t uploadGeneration_{~0ull};
	std::size_t nextPlane_{};
	std::uint64_t gpuBytes_{};
};

} // namespace entornvgi::platform::android
