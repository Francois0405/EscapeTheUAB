#include "QuestAstcTexture.h"

#include <android/log.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_set>

namespace entornvgi::platform::android::astc {
namespace {
constexpr char kTag[] = "EntornVGI_quest";
constexpr std::uintmax_t kMaxSidecarBytes = 64ull * 1024 * 1024;
std::atomic<bool> gDetected{false};
std::atomic<bool> gSupported{false};

void LogOnce(const std::string& key, const char* message)
{
	static std::mutex mutex;
	static std::unordered_set<std::string> seen;
	{
		std::lock_guard lock(mutex);
		if (!seen.insert(key).second) return;
	}
	__android_log_print(ANDROID_LOG_WARN, kTag, "Quest ASTC sidecar ignored (%s): %s", message, key.c_str());
}
}  // namespace

void DetectSupport()
{
	if (gDetected.exchange(true)) return;
	bool extension = false;
	GLint count = 0;
	glGetIntegerv(GL_NUM_EXTENSIONS, &count);
	for (GLint i = 0; i < count && !extension; ++i) {
		const auto* name = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
		extension = name != nullptr && std::strcmp(name, "GL_KHR_texture_compression_astc_ldr") == 0;
	}
	// OpenGL ES 3.2 makes ASTC LDR core. Query the version numbers, not the string.
	GLint major = 0, minor = 0;
	glGetIntegerv(GL_MAJOR_VERSION, &major);
	glGetIntegerv(GL_MINOR_VERSION, &minor);
	const bool core = major > 3 || (major == 3 && minor >= 2);
	while (glGetError() != GL_NO_ERROR) {}
	gSupported.store(extension || core);
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest ASTC LDR textures: %s (GL_KHR_texture_compression_astc_ldr=%d, GLES %d.%d)",
		extension || core ? "enabled, <image>.ktx2 sidecars are used when present" : "unavailable, original images are used",
		extension ? 1 : 0, major, minor);
}

bool Supported() { return gSupported.load(); }

std::optional<Sidecar> LoadSidecar(const std::filesystem::path& imagePath, bool srgb, std::uint32_t maxSide)
{
	if (!Supported()) return std::nullopt;
	std::filesystem::path sidecarPath = imagePath;
	sidecarPath += ".ktx2";
	std::error_code error;
	if (!std::filesystem::is_regular_file(sidecarPath, error)) return std::nullopt;
	const std::string key = sidecarPath.string();
	const std::uintmax_t size = std::filesystem::file_size(sidecarPath, error);
	if (error || size == 0 || size > kMaxSidecarBytes) { LogOnce(key, "unreadable or too large"); return std::nullopt; }
	Sidecar sidecar;
	sidecar.bytes.resize(static_cast<std::size_t>(size));
	std::ifstream stream(sidecarPath, std::ios::binary);
	if (!stream.read(reinterpret_cast<char*>(sidecar.bytes.data()), static_cast<std::streamsize>(size))) {
		LogOnce(key, "read failed");
		return std::nullopt;
	}
	const ktx2::Status status = ktx2::Parse(sidecar.bytes.data(), sidecar.bytes.size(), sidecar.info);
	if (status != ktx2::Status::Ok) { LogOnce(key, ktx2::StatusName(status)); return std::nullopt; }
	if (sidecar.info.srgb != srgb) {
		LogOnce(key, srgb ? "file is linear but the texture is albedo" : "file is sRGB but the texture is linear data");
		return std::nullopt;
	}
	sidecar.firstLevel = ktx2::FirstLevelWithin(sidecar.info, maxSide);
	if (sidecar.firstLevel >= sidecar.info.levels.size()) { LogOnce(key, "no mip level within the size cap"); return std::nullopt; }
	for (std::size_t i = sidecar.firstLevel; i < sidecar.info.levels.size(); ++i) sidecar.gpuBytes += sidecar.info.levels[i].length;
	return sidecar;
}

GLuint Upload(const Sidecar& sidecar)
{
	while (glGetError() != GL_NO_ERROR) {}
	const std::size_t levelCount = sidecar.info.levels.size() - sidecar.firstLevel;
	GLuint name = 0;
	glGenTextures(1, &name);
	glBindTexture(GL_TEXTURE_2D, name);
	// A chain shorter than the full pyramid is legal in KTX2; clamp sampling to what exists.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levelCount > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(levelCount - 1));
	for (std::size_t i = 0; i < levelCount; ++i) {
		const ktx2::Level& level = sidecar.info.levels[sidecar.firstLevel + i];
		glCompressedTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(i), sidecar.info.glInternalFormat,
			static_cast<GLsizei>(level.width), static_cast<GLsizei>(level.height), 0, static_cast<GLsizei>(level.length),
			sidecar.bytes.data() + level.offset);
	}
	if (glGetError() != GL_NO_ERROR) {
		glDeleteTextures(1, &name);
		return 0;
	}
	return name;
}

}  // namespace entornvgi::platform::android::astc
