#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace ds4 {

inline constexpr std::uint16_t VendorId = 0x054C;
inline constexpr std::uint16_t ProductId = 0x09CC;
inline constexpr std::uint8_t UsbInputReportId = 0x01;
inline constexpr std::uint8_t UsbOutputReportId = 0x05;
inline constexpr std::size_t UsbInputReportSize = 64;
inline constexpr std::size_t UsbOutputReportSize = 32;

struct InputState {
	std::array<std::uint8_t, 4> sticks{};
	std::uint8_t hat = 8;
	std::array<bool, 14> buttons{};
	std::array<std::uint8_t, 2> triggers{};
};

bool parseInputReport(const std::uint8_t* bytes, std::size_t size, InputState& out);
std::uint8_t speakerVolumePercentToRegister(int percent);
int speakerVolumeRegisterToPercent(std::uint8_t value);
std::array<std::uint8_t, UsbOutputReportSize> makeOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue,
	std::uint8_t smallMotor, std::uint8_t largeMotor, std::uint8_t speakerVolumeRegister);
bool runSelfTests();

} // namespace ds4
