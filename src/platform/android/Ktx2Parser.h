#pragma once

// Minimal, bounds-checked KTX2 container parser for ASTC LDR textures.
// Pure C++ (no GL, no Android): it is unit-tested on desktop (tests/Ktx2ParserTests.cpp).
// Supported: 2D, one layer, one face, supercompressionScheme == 0, ASTC 4x4..8x8 UNORM/SRGB.
// Anything else (BasisLZ, zstd, cube maps, arrays, 3D, other formats) is rejected so callers fall back.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace entornvgi::platform::android::ktx2 {

enum class Status {
	Ok,
	TooSmall,
	BadIdentifier,
	UnsupportedFormat,
	UnsupportedSupercompression,
	UnsupportedLayout,   // 3D, arrays, cube maps
	BadDimensions,
	BadLevelCount,
	LevelOutOfBounds,
	LevelSizeMismatch,
	BadDataFormatDescriptor,
};

inline const char* StatusName(Status status)
{
	switch (status) {
	case Status::Ok: return "ok";
	case Status::TooSmall: return "file too small";
	case Status::BadIdentifier: return "bad KTX2 identifier";
	case Status::UnsupportedFormat: return "unsupported vkFormat (only ASTC LDR 4x4..8x8)";
	case Status::UnsupportedSupercompression: return "supercompression not supported";
	case Status::UnsupportedLayout: return "unsupported layout (3D/array/cube)";
	case Status::BadDimensions: return "bad dimensions";
	case Status::BadLevelCount: return "bad level count";
	case Status::LevelOutOfBounds: return "level data outside the file";
	case Status::LevelSizeMismatch: return "level size does not match the ASTC block count";
	case Status::BadDataFormatDescriptor: return "bad data format descriptor range";
	}
	return "unknown";
}

// GL internal-format enums (values from KHR_texture_compression_astc_ldr); kept numeric to avoid a GL include.
constexpr std::uint32_t kGlCompressedRgbaAstc4x4 = 0x93B0;
constexpr std::uint32_t kGlCompressedSrgb8Alpha8Astc4x4 = 0x93D0;

struct AstcFormat {
	std::uint32_t vkUnorm;  // VK_FORMAT_ASTC_NxM_UNORM_BLOCK (sRGB is vkUnorm + 1)
	std::uint32_t glUnorm;  // GL_COMPRESSED_RGBA_ASTC_NxM_KHR (sRGB is glUnorm + 0x20)
	std::uint32_t blockW, blockH;
};

// Vulkan: 4x4=157, 5x4=159, 5x5=161, 6x5=163, 6x6=165, 8x5=167, 8x6=169, 8x8=171 (SRGB = UNORM + 1).
inline constexpr std::array<AstcFormat, 8> kAstcFormats{{
	{157, 0x93B0, 4, 4}, {159, 0x93B1, 5, 4}, {161, 0x93B2, 5, 5}, {163, 0x93B3, 6, 5},
	{165, 0x93B4, 6, 6}, {167, 0x93B5, 8, 5}, {169, 0x93B6, 8, 6}, {171, 0x93B7, 8, 8},
}};

struct Level {
	std::uint64_t offset{};  // byte offset in the file
	std::uint64_t length{};  // byte length (== blocks * 16)
	std::uint32_t width{}, height{};
};

struct Info {
	std::uint32_t vkFormat{};
	std::uint32_t glInternalFormat{};
	bool srgb{};
	std::uint32_t blockW{}, blockH{};
	std::uint32_t width{}, height{};
	std::vector<Level> levels;  // levels[0] is the largest
};

constexpr std::uint32_t kMaxDimension = 16384;

namespace detail {
inline std::uint32_t Rd32(const std::uint8_t* p)
{
	return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
		(static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
inline std::uint64_t Rd64(const std::uint8_t* p)
{
	return static_cast<std::uint64_t>(Rd32(p)) | (static_cast<std::uint64_t>(Rd32(p + 4)) << 32);
}
}  // namespace detail

constexpr std::size_t kHeaderSize = 80;
constexpr std::size_t kLevelIndexEntrySize = 24;
constexpr std::uint8_t kIdentifier[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
constexpr std::uint64_t kAstcBlockBytes = 16;

// Validates the whole container against `size`. Never reads outside [data, data+size).
inline Status Parse(const std::uint8_t* data, std::size_t size, Info& out)
{
	out = Info{};
	if (data == nullptr || size < kHeaderSize) return Status::TooSmall;
	for (std::size_t i = 0; i < sizeof(kIdentifier); ++i)
		if (data[i] != kIdentifier[i]) return Status::BadIdentifier;
	using detail::Rd32;
	using detail::Rd64;
	const std::uint32_t vkFormat = Rd32(data + 12);
	const std::uint32_t width = Rd32(data + 20), height = Rd32(data + 24), depth = Rd32(data + 28);
	const std::uint32_t layers = Rd32(data + 32), faces = Rd32(data + 36), levelCount = Rd32(data + 40);
	const std::uint32_t supercompression = Rd32(data + 44);
	const std::uint32_t dfdOffset = Rd32(data + 48), dfdLength = Rd32(data + 52);
	const std::uint32_t kvdOffset = Rd32(data + 56), kvdLength = Rd32(data + 60);
	const std::uint64_t sgdOffset = Rd64(data + 64), sgdLength = Rd64(data + 72);

	const AstcFormat* format = nullptr;
	bool srgb = false;
	for (const AstcFormat& candidate : kAstcFormats) {
		if (vkFormat == candidate.vkUnorm || vkFormat == candidate.vkUnorm + 1) {
			format = &candidate;
			srgb = vkFormat == candidate.vkUnorm + 1;
			break;
		}
	}
	if (format == nullptr) return Status::UnsupportedFormat;
	if (supercompression != 0) return Status::UnsupportedSupercompression;
	if (depth > 1 || layers > 1 || faces != 1) return Status::UnsupportedLayout;
	if (width == 0 || height == 0 || width > kMaxDimension || height > kMaxDimension) return Status::BadDimensions;

	std::uint32_t maxLevels = 1;
	for (std::uint32_t extent = width > height ? width : height; extent > 1; extent >>= 1) ++maxLevels;
	if (levelCount == 0 || levelCount > maxLevels) return Status::BadLevelCount;

	// The DFD/KVD/SGD are not interpreted; only require that their declared ranges lie inside the file.
	auto inside = [size](std::uint64_t offset, std::uint64_t length) {
		return offset <= size && length <= size - offset;
	};
	if (!inside(dfdOffset, dfdLength) || !inside(kvdOffset, kvdLength) || !inside(sgdOffset, sgdLength))
		return Status::BadDataFormatDescriptor;

	const std::uint64_t indexBytes = static_cast<std::uint64_t>(levelCount) * kLevelIndexEntrySize;
	if (!inside(kHeaderSize, indexBytes)) return Status::TooSmall;

	out.levels.reserve(levelCount);
	for (std::uint32_t level = 0; level < levelCount; ++level) {
		const std::uint8_t* entry = data + kHeaderSize + static_cast<std::size_t>(level) * kLevelIndexEntrySize;
		Level info;
		info.offset = Rd64(entry);
		info.length = Rd64(entry + 8);
		const std::uint64_t uncompressed = Rd64(entry + 16);
		info.width = (width >> level) ? (width >> level) : 1;
		info.height = (height >> level) ? (height >> level) : 1;
		const std::uint64_t blocksX = (info.width + format->blockW - 1) / format->blockW;
		const std::uint64_t blocksY = (info.height + format->blockH - 1) / format->blockH;
		const std::uint64_t expected = blocksX * blocksY * kAstcBlockBytes;
		if (info.length != expected || uncompressed != expected) return Status::LevelSizeMismatch;
		if (!inside(info.offset, info.length)) return Status::LevelOutOfBounds;
		out.levels.push_back(info);
	}
	out.vkFormat = vkFormat;
	out.glInternalFormat = format->glUnorm + (srgb ? 0x20u : 0u);
	out.srgb = srgb;
	out.blockW = format->blockW;
	out.blockH = format->blockH;
	out.width = width;
	out.height = height;
	return Status::Ok;
}

// Index of the first level whose larger side is <= maxSide, or levels.size() when none qualifies.
inline std::size_t FirstLevelWithin(const Info& info, std::uint32_t maxSide)
{
	for (std::size_t i = 0; i < info.levels.size(); ++i)
		if (info.levels[i].width <= maxSide && info.levels[i].height <= maxSide) return i;
	return info.levels.size();
}

}  // namespace entornvgi::platform::android::ktx2
