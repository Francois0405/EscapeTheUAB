#pragma once

// Optional ASTC LDR texture sidecars (<image>.ktx2) for the Quest GLES renderer.
// The sidecar is only used when the GL context exposes ASTC LDR and the file passes the KTX2 parser;
// in every other case the caller keeps the original stb_image path.

#include "Ktx2Parser.h"

#include <GLES3/gl3.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace entornvgi::platform::android::astc {

struct Sidecar {
	ktx2::Info info;
	std::vector<std::uint8_t> bytes;
	std::size_t firstLevel{};  // first level uploaded (levels above the texture-size cap are skipped)
	std::uint64_t gpuBytes{};
};

// Render thread only (needs the current EGL context): queries GL_KHR_texture_compression_astc_ldr
// (or OpenGL ES 3.2) once and logs the result once. Cheap on later calls.
void DetectSupport();

// Thread-safe read of the result of DetectSupport (false before detection).
bool Supported();

// No GL calls; safe on worker threads. Returns nullopt when there is no sidecar (silent) or when it is
// unusable (logged once per file): bad KTX2, unsupported format, sRGB/linear mismatch with `srgb`,
// or no mip level within `maxSide`.
std::optional<Sidecar> LoadSidecar(const std::filesystem::path& imagePath, bool srgb, std::uint32_t maxSide);

// Render thread only. Returns the texture name, or 0 on GL error (the texture is deleted).
GLuint Upload(const Sidecar& sidecar);

}  // namespace entornvgi::platform::android::astc
