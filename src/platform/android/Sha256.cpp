#include "Sha256.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace entornvgi::platform::android {
namespace {
constexpr std::array<std::uint32_t, 64> kRound{
	0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
	0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
	0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
	0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
	0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
	0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
	0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
	0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u};

constexpr std::uint32_t RotateRight(std::uint32_t value, unsigned amount)
{
	return (value >> amount) | (value << (32 - amount));
}
}

void Sha256::Transform(const std::uint8_t* block)
{
	std::uint32_t words[64]{};
	for (unsigned i = 0; i < 16; ++i)
		words[i] = (static_cast<std::uint32_t>(block[i * 4]) << 24) |
			(static_cast<std::uint32_t>(block[i * 4 + 1]) << 16) |
			(static_cast<std::uint32_t>(block[i * 4 + 2]) << 8) | block[i * 4 + 3];
	for (unsigned i = 16; i < 64; ++i) {
		const auto s0 = RotateRight(words[i - 15], 7) ^ RotateRight(words[i - 15], 18) ^ (words[i - 15] >> 3);
		const auto s1 = RotateRight(words[i - 2], 17) ^ RotateRight(words[i - 2], 19) ^ (words[i - 2] >> 10);
		words[i] = words[i - 16] + s0 + words[i - 7] + s1;
	}
	auto a = state_[0], b = state_[1], c = state_[2], d = state_[3];
	auto e = state_[4], f = state_[5], g = state_[6], h = state_[7];
	for (unsigned i = 0; i < 64; ++i) {
		const auto sum1 = RotateRight(e, 6) ^ RotateRight(e, 11) ^ RotateRight(e, 25);
		const auto choice = (e & f) ^ (~e & g);
		const auto t1 = h + sum1 + choice + kRound[i] + words[i];
		const auto sum0 = RotateRight(a, 2) ^ RotateRight(a, 13) ^ RotateRight(a, 22);
		const auto majority = (a & b) ^ (a & c) ^ (b & c);
		const auto t2 = sum0 + majority;
		h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
	}
	state_[0] += a; state_[1] += b; state_[2] += c; state_[3] += d;
	state_[4] += e; state_[5] += f; state_[6] += g; state_[7] += h;
}

void Sha256::Update(const void* data, std::size_t size)
{
	if (finalized_) throw std::logic_error("SHA-256 already finalized");
	const auto* bytes = static_cast<const std::uint8_t*>(data);
	bitCount_ += static_cast<std::uint64_t>(size) * 8;
	while (size > 0) {
		const std::size_t amount = std::min(size, buffer_.size() - buffered_);
		std::memcpy(buffer_.data() + buffered_, bytes, amount);
		buffered_ += amount; bytes += amount; size -= amount;
		if (buffered_ == buffer_.size()) { Transform(buffer_.data()); buffered_ = 0; }
	}
}

std::string Sha256::FinalHex()
{
	if (finalized_) throw std::logic_error("SHA-256 already finalized");
	const std::uint64_t originalBits = bitCount_;
	const std::uint8_t marker = 0x80;
	Update(&marker, 1);
	const std::uint8_t zero = 0;
	while (buffered_ != 56) Update(&zero, 1);
	std::uint8_t length[8]{};
	for (unsigned i = 0; i < 8; ++i) length[7 - i] = static_cast<std::uint8_t>(originalBits >> (i * 8));
	Update(length, sizeof(length));
	finalized_ = true;
	static constexpr char digits[] = "0123456789abcdef";
	std::string result;
	result.reserve(64);
	for (std::uint32_t word : state_)
		for (int shift = 28; shift >= 0; shift -= 4) result.push_back(digits[(word >> shift) & 0xf]);
	return result;
}

} // namespace entornvgi::platform::android
