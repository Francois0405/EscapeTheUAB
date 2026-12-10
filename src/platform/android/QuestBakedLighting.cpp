#include "src/platform/android/QuestBakedLighting.h"

#include <android/log.h>

#include <algorithm>

namespace entornvgi::platform::android {
namespace {
constexpr char kTag[] = "EntornVGI_quest";
void DrainErrors() { while (glGetError() != GL_NO_ERROR) {} }
}

bool QuestBakedLightingGl::Initialize(GLuint program)
{
	usable_ = active_ = false;
	program_ = program;
	GLint units = 0, size3d = 0;
	glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
	glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &size3d);
	max3dSize_ = size3d;
	GLint previousProgram = 0;
	glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
	glUseProgram(program);
	const auto locate = [&](const char* name) { return glGetUniformLocation(program, name); };
	enabledLocation_ = locate("uBakedLighting");
	originLocation_ = locate("uLightVisOrigin");
	invSizeLocation_ = locate("uLightVisInvSize");
	voxelLocation_ = locate("uLightVisVoxel");
	channelLocation_ = locate("uLightVisChannel[0]");
	// ALWAYS give the samplers their own units, even when the grid ends up disabled: the sampler3D uniforms default to unit 0,
	// which texture0 (sampler2D) uses, and two sampler types on one unit invalidate every draw.
	for (int i = 0; i < rendering::gles::kBakedTextureCount; ++i) {
		const GLint location = locate(rendering::gles::kBakedSamplerNames[static_cast<std::size_t>(i)]);
		if (location >= 0) glUniform1i(location, rendering::gles::kBakedFirstTextureUnit + i);
	}
	if (enabledLocation_ >= 0) glUniform1i(enabledLocation_, GL_FALSE);
	glUseProgram(static_cast<GLuint>(previousProgram));
	const bool symbols = enabledLocation_ >= 0 && originLocation_ >= 0 && invSizeLocation_ >= 0 && voxelLocation_ >= 0 && channelLocation_ >= 0;
	if (!symbols) {
		__android_log_print(ANDROID_LOG_WARN, kTag, "Baked lighting: uniforms missing in the linked program (bool %d origin %d size %d voxel %d channel %d); grid disabled",
			enabledLocation_, originLocation_, invSizeLocation_, voxelLocation_, channelLocation_);
		return false;
	}
	if (!rendering::gles::BakedUnitsAvailable(units)) {
		__android_log_print(ANDROID_LOG_WARN, kTag, "Baked lighting: only %d fragment texture units (need %d); grid disabled", units, rendering::gles::kBakedRequiredTextureUnits);
		return false;
	}
	usable_ = true;
	__android_log_print(ANDROID_LOG_INFO, kTag, "Baked lighting: ready (units %d..%d of %d, max 3D size %d)",
		rendering::gles::kBakedFirstTextureUnit, rendering::gles::kBakedRequiredTextureUnits - 1, units, size3d);
	return true;
}

void QuestBakedLightingGl::SetEnabled(bool enabled)
{
	if (enabledLocation_ >= 0) glUniform1i(enabledLocation_, enabled ? GL_TRUE : GL_FALSE);
}

bool QuestBakedLightingGl::UploadPlane(std::size_t index, const rendering::LightVisibilityGrid& grid)
{
	const bool bounce = index >= 4;
	const glm::ivec3 dim = bounce ? grid.bounceDim() : grid.dim;
	const std::vector<std::uint8_t>& texels = bounce ? grid.bounce[index - 4] : grid.texels[index];
	const std::size_t expected = static_cast<std::size_t>(dim.x) * static_cast<std::size_t>(dim.y) * static_cast<std::size_t>(dim.z) * 4;
	if (texels.size() != expected) return false;
	DrainErrors();
	GLint previousAlignment = 4;
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);   // shared with the 2D texture upload path
	if (textures_[index] == 0) glGenTextures(1, &textures_[index]);
	glActiveTexture(GL_TEXTURE0 + rendering::gles::kBakedFirstTextureUnit + static_cast<int>(index));
	glBindTexture(GL_TEXTURE_3D, textures_[index]);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, dim.x, dim.y, dim.z, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
	glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
	glActiveTexture(GL_TEXTURE0);
	const GLenum error = glGetError();
	if (error != GL_NO_ERROR) {
		__android_log_print(ANDROID_LOG_WARN, kTag, "Baked lighting: texture %zu upload failed (GL error 0x%x); grid disabled", index, error);
		return false;
	}
	gpuBytes_ += expected;
	return true;
}

void QuestBakedLightingGl::Step(rendering::BakedLightingController& controller, const std::vector<rendering::SceneLight>& slotLamps)
{
	if (!usable_) return;
	controller.PollJob();   // publish a finished background build on this (render) thread
	const std::uint64_t generation = controller.Generation();
	const rendering::LightVisibilityGrid* grid = controller.Grid();
	if (generation != uploadGeneration_) {
		// A new grid arrived or the old one was dropped: stop reading the old textures at once (exact path) and restart.
		SetEnabled(false);
		active_ = false;
		uploadGeneration_ = generation;
		nextPlane_ = 0;
		gpuBytes_ = 0;
	}
	if (active_ || !grid || !grid->valid) return;
	if (nextPlane_ == 0 && !rendering::gles::BakedGridFitsDevice(max3dSize_, grid->dim.x, grid->dim.y, grid->dim.z)) {
		__android_log_print(ANDROID_LOG_WARN, kTag, "Baked lighting: grid %dx%dx%d exceeds GL_MAX_3D_TEXTURE_SIZE %d; grid disabled",
			grid->dim.x, grid->dim.y, grid->dim.z, max3dSize_);
		usable_ = false;
		controller.Disable();   // frees the CPU copy (about 12 MB) of a grid that can never be used
		return;
	}
	if (!UploadPlane(nextPlane_, *grid)) { usable_ = false; SetEnabled(false); controller.Disable(); return; }
	if (++nextPlane_ < textures_.size()) return;
	// All eight resident: publish the grid frame and the slot -> channel table together.
	const glm::vec3 invSize = 1.0f / grid->size();
	glUniform3f(originLocation_, grid->origin.x, grid->origin.y, grid->origin.z);
	glUniform3f(invSizeLocation_, invSize.x, invSize.y, invSize.z);
	glUniform1f(voxelLocation_, grid->voxel);
	const std::array<int, rendering::kMaxLights> channels = controller.ChannelTable(slotLamps);
	std::array<GLint, rendering::kMaxLights> table{};
	std::copy(channels.begin(), channels.end(), table.begin());
	glUniform1iv(channelLocation_, static_cast<GLsizei>(table.size()), table.data());
	SetEnabled(true);
	active_ = true;
	const rendering::GridMemory memory = rendering::GridTextureBytes(grid->dim);
	int baked = 0;
	for (const int channel : channels) if (channel >= 0) ++baked;
	__android_log_print(ANDROID_LOG_INFO, kTag, "Baked lighting: grid %dx%dx%d (voxel %.3f m), %d lamps, %d slots on the grid, %.1f MB of textures, source %d, built in %.0f ms",
		grid->dim.x, grid->dim.y, grid->dim.z, grid->voxel, grid->lampCount, baked, static_cast<double>(memory.total()) / (1024.0 * 1024.0),
		static_cast<int>(controller.GridSource()), controller.LastBuildMilliseconds());
	controller.DiscardTexels();   // the CPU copy is as large as the GPU one
}

void QuestBakedLightingGl::Bind() const
{
	if (!usable_ || !active_) return;
	for (int i = 0; i < rendering::gles::kBakedTextureCount; ++i) {
		glActiveTexture(GL_TEXTURE0 + rendering::gles::kBakedFirstTextureUnit + i);
		glBindTexture(GL_TEXTURE_3D, textures_[static_cast<std::size_t>(i)]);
	}
	glActiveTexture(GL_TEXTURE0);
}

void QuestBakedLightingGl::Release()
{
	for (GLuint& texture : textures_) {
		if (texture) glDeleteTextures(1, &texture);
		texture = 0;
	}
	usable_ = active_ = false;
	gpuBytes_ = 0;
}

} // namespace entornvgi::platform::android
