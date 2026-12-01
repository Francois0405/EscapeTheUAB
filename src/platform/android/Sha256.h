#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace entornvgi::platform::android {

class Sha256 {
public:
	void Update(const void* data, std::size_t size);
	[[nodiscard]] std::string FinalHex();

private:
	void Transform(const std::uint8_t* block);
	std::array<std::uint32_t, 8> state_{0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
		0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
	std::array<std::uint8_t, 64> buffer_{};
	std::uint64_t bitCount_{};
	std::size_t buffered_{};
	bool finalized_{};
};

} // namespace entornvgi::platform::android
