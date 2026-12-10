#include "src/platform/android/Ktx2Parser.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

namespace ktx2 = entornvgi::platform::android::ktx2;

namespace {
int failures = 0;
void Check(bool condition, const char* what)
{
	if (!condition) { std::cerr << "FAIL: " << what << '\n'; ++failures; }
}

void Put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) { for (int i = 0; i < 4; ++i) b[at + i] = (v >> (8 * i)) & 0xFF; }
void Put64(std::vector<std::uint8_t>& b, std::size_t at, std::uint64_t v) { for (int i = 0; i < 8; ++i) b[at + i] = (v >> (8 * i)) & 0xFF; }

// Builds a valid ASTC KTX2 in memory (filler bytes as payload; the parser never decodes blocks).
std::vector<std::uint8_t> Build(std::uint32_t vk, std::uint32_t w, std::uint32_t h, std::uint32_t bw, std::uint32_t bh, std::uint32_t levels)
{
	std::vector<std::uint8_t> file(80 + levels * 24, 0);
	std::memcpy(file.data(), ktx2::kIdentifier, 12);
	Put32(file, 12, vk); Put32(file, 16, 1); Put32(file, 20, w); Put32(file, 24, h);
	Put32(file, 28, 0); Put32(file, 32, 0); Put32(file, 36, 1); Put32(file, 40, levels); Put32(file, 44, 0);
	std::uint64_t cursor = file.size();
	for (std::uint32_t l = 0; l < levels; ++l) {
		const std::uint32_t lw = std::max(1u, w >> l), lh = std::max(1u, h >> l);
		const std::uint64_t len = static_cast<std::uint64_t>((lw + bw - 1) / bw) * ((lh + bh - 1) / bh) * 16;
		Put64(file, 80 + l * 24, cursor); Put64(file, 88 + l * 24, len); Put64(file, 96 + l * 24, len);
		cursor += len;
	}
	file.resize(cursor, 0xFF);
	return file;
}

ktx2::Status ParseVec(const std::vector<std::uint8_t>& v, ktx2::Info& info) { return ktx2::Parse(v.data(), v.size(), info); }
}  // namespace

int main()
{
	ktx2::Info info;
	// Valid: 6x6 sRGB, 64x32, full chain of 7 levels.
	auto good = Build(166, 64, 32, 6, 6, 7);
	Check(ParseVec(good, info) == ktx2::Status::Ok, "valid 6x6 sRGB");
	Check(info.srgb && info.glInternalFormat == 0x93D4 && info.blockW == 6 && info.levels.size() == 7, "6x6 sRGB fields");
	Check(info.levels[0].width == 64 && info.levels[6].width == 1 && info.levels[6].height == 1, "mip dimensions");
	Check(info.levels[0].length == 11u * 6u * 16u, "level 0 block count");
	Check(ParseVec(Build(157, 16, 16, 4, 4, 5), info) == ktx2::Status::Ok && !info.srgb && info.glInternalFormat == 0x93B0, "4x4 unorm");
	Check(ParseVec(Build(172, 8, 8, 8, 8, 4), info) == ktx2::Status::Ok && info.glInternalFormat == 0x93D7, "8x8 sRGB");
	Check(ParseVec(Build(165, 100, 50, 6, 6, 1), info) == ktx2::Status::Ok, "single level");
	Check(ParseVec(Build(165, 4096, 4096, 6, 6, 13), info) == ktx2::Status::Ok && ktx2::FirstLevelWithin(info, 2048) == 1, "cap skips level 0");
	Check(ktx2::FirstLevelWithin(info, 0) == info.levels.size(), "no level fits");

	Check(ktx2::Parse(nullptr, 0, info) == ktx2::Status::TooSmall, "null");
	Check(ktx2::Parse(good.data(), 79, info) == ktx2::Status::TooSmall, "short header");
	{ auto b = good; b[1] = 'X'; Check(ParseVec(b, info) == ktx2::Status::BadIdentifier, "identifier"); }
	{ auto b = good; Put32(b, 12, 37); Check(ParseVec(b, info) == ktx2::Status::UnsupportedFormat, "RGBA8 vkFormat"); }
	{ auto b = good; Put32(b, 12, 0); Check(ParseVec(b, info) == ktx2::Status::UnsupportedFormat, "undefined vkFormat (Basis)"); }
	{ auto b = good; Put32(b, 44, 3); Check(ParseVec(b, info) == ktx2::Status::UnsupportedSupercompression, "zstd"); }
	{ auto b = good; Put32(b, 44, 1); Check(ParseVec(b, info) == ktx2::Status::UnsupportedSupercompression, "BasisLZ"); }
	{ auto b = good; Put32(b, 36, 6); Check(ParseVec(b, info) == ktx2::Status::UnsupportedLayout, "cube map"); }
	{ auto b = good; Put32(b, 32, 4); Check(ParseVec(b, info) == ktx2::Status::UnsupportedLayout, "array"); }
	{ auto b = good; Put32(b, 28, 8); Check(ParseVec(b, info) == ktx2::Status::UnsupportedLayout, "3D"); }
	{ auto b = good; Put32(b, 20, 0); Check(ParseVec(b, info) == ktx2::Status::BadDimensions, "zero width"); }
	{ auto b = good; Put32(b, 20, 0xFFFFFFFFu); Check(ParseVec(b, info) == ktx2::Status::BadDimensions, "huge width"); }
	{ auto b = good; Put32(b, 40, 0); Check(ParseVec(b, info) == ktx2::Status::BadLevelCount, "zero levels (runtime mip generation)"); }
	{ auto b = good; Put32(b, 40, 99); Check(ParseVec(b, info) == ktx2::Status::BadLevelCount, "too many levels"); }
	{ auto b = good; Put32(b, 40, 0xFFFFFFFFu); Check(ParseVec(b, info) == ktx2::Status::BadLevelCount, "overflowing level count"); }
	{ auto b = good; Put64(b, 80, 0xFFFFFFFFFFFFFFF0ull); Check(ParseVec(b, info) == ktx2::Status::LevelOutOfBounds, "offset overflow"); }
	{ auto b = good; Put64(b, 88, 0xFFFFFFFFFFFFFFFFull); Put64(b, 96, 0xFFFFFFFFFFFFFFFFull); Check(ParseVec(b, info) == ktx2::Status::LevelSizeMismatch, "length overflow"); }
	{ auto b = good; Put64(b, 88, 16); Check(ParseVec(b, info) == ktx2::Status::LevelSizeMismatch, "wrong length"); }
	{ auto b = good; Put64(b, 96, 16); Check(ParseVec(b, info) == ktx2::Status::LevelSizeMismatch, "uncompressed length differs"); }
	{ auto b = good; b.resize(b.size() - 1); Check(ParseVec(b, info) == ktx2::Status::LevelOutOfBounds, "truncated payload"); }
	{ auto b = good; b.resize(80 + 24 * 3); Check(ParseVec(b, info) == ktx2::Status::TooSmall, "truncated level index"); }
	{ auto b = good; Put32(b, 48, 0xFFFFFFF0u); Put32(b, 52, 0x100); Check(ParseVec(b, info) == ktx2::Status::BadDataFormatDescriptor, "DFD out of range"); }
	{ auto b = good; Put64(b, 64, 0xFFFFFFFFFFFFFFFFull); Put64(b, 72, 2); Check(ParseVec(b, info) == ktx2::Status::BadDataFormatDescriptor, "SGD offset overflow"); }

	// Hostile fuzz: overwrite every header/index byte; the parser must never accept out-of-bounds levels.
	for (std::size_t i = 0; i < 80 + 7 * 24; ++i) {
		for (std::uint8_t v : {std::uint8_t{0}, std::uint8_t{0xFF}, std::uint8_t{0x80}}) {
			auto b = good; b[i] = v;
			if (ParseVec(b, info) == ktx2::Status::Ok)
				for (const auto& l : info.levels) Check(l.offset + l.length <= b.size(), "accepted level stays inside file");
		}
	}
	if (failures == 0) std::cout << "Ktx2ParserTests passed\n";
	return failures == 0 ? 0 : 1;
}
