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
// Bluetooth: full reports use ID 0x11 and end in a CRC32; the minimal fallback is the USB 0x01 layout in 10 bytes.
inline constexpr std::uint8_t BluetoothReportId = 0x11;
inline constexpr std::size_t BluetoothFullReportSize = 78;
inline constexpr std::size_t BluetoothMinimalInputSize = 10;
inline constexpr std::uint8_t BluetoothInputCrcSeed = 0xA1;
inline constexpr std::uint8_t BluetoothOutputCrcSeed = 0xA2;
inline constexpr std::uint16_t VirtualProductId = 0x05C4; // DS4 V1 id, also used by ViGEm virtual DS4 pads.

enum class Transport { None, Usb, Bluetooth, VirtualDs4 };
enum class ReportKind { None, Usb, BluetoothMinimal, BluetoothFull };

struct InputState {
	std::array<std::uint8_t, 4> sticks{};
	std::uint8_t hat = 8;
	std::array<bool, 14> buttons{};
	std::array<std::uint8_t, 2> triggers{};
};

// Accepts the USB report (0x01, 64 bytes), the Bluetooth minimal report (0x01, 10 bytes) and the Bluetooth full
// report (0x11, 78 bytes, CRC32 validated). A DS4Windows virtual DS4 uses the USB layout.
bool parseInputReport(const std::uint8_t* bytes, std::size_t size, InputState& out, ReportKind* kind = nullptr);
// Standard reflected CRC-32. Sony prepends a one-byte seed (0xA1 input, 0xA2 output) to the report bytes.
std::uint32_t crc32(const std::uint8_t* bytes, std::size_t size);
std::uint32_t bluetoothCrc(std::uint8_t seed, const std::uint8_t* bytes, std::size_t size);
std::array<std::uint8_t, BluetoothFullReportSize> makeBluetoothOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t smallMotor, std::uint8_t largeMotor);
std::uint8_t speakerVolumePercentToRegister(int percent);
int speakerVolumeRegisterToPercent(std::uint8_t value);
std::array<std::uint8_t, UsbOutputReportSize> makeOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue,
	std::uint8_t smallMotor, std::uint8_t largeMotor, std::uint8_t speakerVolumeRegister);
// Output report for a ViGEm virtual DS4: USB layout without the speaker fields, so nothing physical-only leaks to DS4Windows.
std::array<std::uint8_t, UsbOutputReportSize> makeVirtualOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t smallMotor, std::uint8_t largeMotor);
bool runSelfTests();

} // namespace ds4
