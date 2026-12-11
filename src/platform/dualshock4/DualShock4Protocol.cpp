#include "src/platform/dualshock4/DualShock4Protocol.h"

#include <algorithm>
#include <iostream>

namespace ds4 {

std::uint32_t crc32(const std::uint8_t* bytes, std::size_t size) {
	std::uint32_t crc = 0xFFFFFFFFu;
	for (std::size_t i = 0; i < size; ++i) {
		crc ^= bytes[i];
		for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return ~crc;
}

std::uint32_t bluetoothCrc(std::uint8_t seed, const std::uint8_t* bytes, std::size_t size) {
	std::uint32_t crc = 0xFFFFFFFFu;
	auto feed = [&crc](std::uint8_t value) {
		crc ^= value;
		for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	};
	feed(seed);
	for (std::size_t i = 0; i < size; ++i) feed(bytes[i]);
	return ~crc;
}

bool parseInputReport(const std::uint8_t* bytes, std::size_t size, InputState& out, ReportKind* kind) {
	if (kind) *kind = ReportKind::None;
	if (bytes == nullptr) return false;
	std::size_t base = 0; // BT full reports carry two extra bytes before the same common block.
	ReportKind detected = ReportKind::None;
	// Windows pads short Bluetooth reads to the largest input report of the collection, so BT sizes are lower bounds.
	if (size == UsbInputReportSize && bytes[0] == UsbInputReportId) detected = ReportKind::Usb;
	else if ((size == BluetoothMinimalInputSize || size > UsbInputReportSize) && bytes[0] == UsbInputReportId)
		detected = ReportKind::BluetoothMinimal;
	else if (size >= BluetoothFullReportSize && bytes[0] == BluetoothReportId) {
		const std::uint32_t expected = static_cast<std::uint32_t>(bytes[74]) | (static_cast<std::uint32_t>(bytes[75]) << 8) |
			(static_cast<std::uint32_t>(bytes[76]) << 16) | (static_cast<std::uint32_t>(bytes[77]) << 24);
		if (bluetoothCrc(BluetoothInputCrcSeed, bytes, BluetoothFullReportSize - 4) != expected) return false;
		detected = ReportKind::BluetoothFull;
		base = 2;
	} else return false;
	const std::uint8_t* b = bytes + base;
	out.sticks = {b[1], b[2], b[3], b[4]};
	out.hat = b[5] & 0x0F;
	for (unsigned bit = 0; bit < 4; ++bit) out.buttons[bit] = (b[5] & (0x10u << bit)) != 0;
	for (unsigned bit = 0; bit < 8; ++bit) out.buttons[4 + bit] = (b[6] & (1u << bit)) != 0;
	out.buttons[12] = (b[7] & 0x01) != 0;
	out.buttons[13] = (b[7] & 0x02) != 0;
	out.triggers = {b[8], b[9]};
	if (kind) *kind = detected;
	return true;
}

std::array<std::uint8_t, BluetoothFullReportSize> makeBluetoothOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t smallMotor, std::uint8_t largeMotor) {
	std::array<std::uint8_t, BluetoothFullReportSize> report{};
	report[0] = BluetoothReportId;
	report[1] = 0xC0; // HID (0x80) + CRC32 (0x40); poll-rate bits remain zero.
	report[3] = 0x03; // motors + lightbar valid; zeros explicitly stop/turn off.
	report[6] = smallMotor;
	report[7] = largeMotor;
	report[8] = red;
	report[9] = green;
	report[10] = blue;
	const std::uint32_t crc = bluetoothCrc(BluetoothOutputCrcSeed, report.data(), report.size() - 4);
	for (unsigned i = 0; i < 4; ++i) report[74 + i] = static_cast<std::uint8_t>(crc >> (8 * i));
	return report;
}

std::uint8_t speakerVolumePercentToRegister(int percent) {
	const int bounded = std::clamp(percent, 0, 100);
	return static_cast<std::uint8_t>((bounded * 0x4F + 50) / 100);
}

int speakerVolumeRegisterToPercent(std::uint8_t value) {
	const int bounded = std::min<int>(value, 0x4F);
	return (bounded * 100 + 0x4F / 2) / 0x4F;
}

std::array<std::uint8_t, UsbOutputReportSize> makeOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue,
	std::uint8_t smallMotor, std::uint8_t largeMotor, std::uint8_t speakerVolumeRegister) {
	std::array<std::uint8_t, UsbOutputReportSize> report{};
	report[0] = UsbOutputReportId;
	// 0x80 enables the physical speaker-volume field. Keep E0 routing in its own feature report.
	// Bits 0x01 and 0x02 validate motors and RGB; zero values explicitly stop/turn off.
	report[1] = 0x83;
	// DS4 USB common payload: flags0, flags1, reserved, right/small, left/large, RGB, blink on/off.
	report[4] = smallMotor;
	report[5] = largeMotor;
	report[6] = red;
	report[7] = green;
	report[8] = blue;
	report[22] = std::min<std::uint8_t>(speakerVolumeRegister, 0x4F);
	report[23] = 0x85;
	return report;
}

std::array<std::uint8_t, UsbOutputReportSize> makeVirtualOutputReport(
	std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t smallMotor, std::uint8_t largeMotor) {
	std::array<std::uint8_t, UsbOutputReportSize> report{};
	report[0] = UsbOutputReportId;
	report[1] = 0x03;
	report[4] = smallMotor;
	report[5] = largeMotor;
	report[6] = red;
	report[7] = green;
	report[8] = blue;
	return report;
}

bool runSelfTests() {
	bool ok = true;
	auto check = [&ok](bool condition, const char* message) {
		if (!condition) { std::cerr << "FAIL: " << message << '\n'; ok = false; }
	};
	std::array<std::uint8_t, UsbInputReportSize> input{};
	input[0] = UsbInputReportId;
	input[1] = 0; input[2] = 128; input[3] = 255; input[4] = 64;
	input[5] = 0xA2; // hat east, Cross and Triangle
	input[6] = 0x89; // L1, R2, R3
	input[7] = 0x03; // PS and touchpad
	input[8] = 12; input[9] = 245;
	InputState state;
	check(parseInputReport(input.data(), input.size(), state), "accept USB input report 0x01 / 64 bytes");
	check(!parseInputReport(input.data(), input.size() - 1, state), "reject truncated input report");
	check(state.sticks == std::array<std::uint8_t, 4>{0, 128, 255, 64}, "decode all four sticks");
	check(state.hat == 2, "decode D-pad hat");
	check(state.buttons[1] && state.buttons[3], "decode face buttons");
	check(state.buttons[4] && state.buttons[7] && state.buttons[11], "decode shoulders and stick buttons");
	check(state.buttons[12] && state.buttons[13], "decode PS and touchpad buttons");
	check(state.triggers == std::array<std::uint8_t, 2>{12, 245}, "decode analog triggers");
	input[5] = 0xF8;
	input[6] = 0xFF;
	input[7] = 0x03;
	check(parseInputReport(input.data(), input.size(), state), "accept all-buttons input report");
	check(std::all_of(state.buttons.begin(), state.buttons.end(), [](bool pressed) { return pressed; }), "map every physical button bit");
	check(speakerVolumePercentToRegister(0) == 0, "map speaker volume 0 percent");
	check(speakerVolumePercentToRegister(100) == 0x4F, "map speaker volume 100 percent to maximum register");
	check(speakerVolumePercentToRegister(-20) == 0 && speakerVolumePercentToRegister(120) == 0x4F, "clamp speaker volume input percent");
	check(speakerVolumeRegisterToPercent(0xFF) == 100, "clamp out-of-range volume register when displaying");
	const auto output = makeOutputReport(255, 32, 16, 87, 190, 0x4F);
	check(output.size() == UsbOutputReportSize && output[0] == UsbOutputReportId, "build USB output report 0x05 / 32 bytes");
	check(output[1] == 0x83, "set motor, lightbar, and speaker-volume valid flags");
	check(output[4] == 87 && output[5] == 190, "set small and large motors independently");
	check(output[6] == 255 && output[7] == 32 && output[8] == 16, "set RGB channels");
	check(output[22] == 0x4F && output[23] == 0x85, "encode bounded physical speaker volume and audio config byte");
	check(output[2] == 0 && output[3] == 0 && output[9] == 0, "keep reserved and blink fields zero");
	const auto changedRgbAndRumble = makeOutputReport(0, 255, 0, 0, 255, 0x4F);
	check(changedRgbAndRumble[22] == output[22] && changedRgbAndRumble[23] == output[23], "preserve physical volume while RGB/rumble change");
	const auto stop = makeOutputReport(0, 0, 0, 0, 0, 0);
	check(stop[1] == 0x83 && stop[4] == 0 && stop[5] == 0, "send explicit motor stop and lightbar-off values");
	check(stop[22] == 0 && stop[23] == 0x85, "volume zero remains bounded with compatibility byte set");
	const auto overRange = makeOutputReport(1, 2, 3, 4, 5, 0xFF);
	check(overRange[22] == 0x4F, "clamp physical volume register to documented maximum");
	{
		const std::uint8_t digits[] = {'1','2','3','4','5','6','7','8','9'};
		check(crc32(digits, sizeof(digits)) == 0xCBF43926u, "CRC-32 known-answer vector");
		auto bt = makeBluetoothOutputReport(10, 20, 30, 40, 50);
		check(bt.size() == 78 && bt[0] == 0x11 && bt[1] == 0xC0, "BT output report 0x11 / 78 bytes / HID+CRC header");
		check(bt[3] == 0x03 && bt[6] == 40 && bt[7] == 50 && bt[8] == 10 && bt[9] == 20 && bt[10] == 30, "BT common payload offsets are USB offsets + 2");
		const std::uint32_t crc = bluetoothCrc(BluetoothOutputCrcSeed, bt.data(), 74);
		check(bt[74] == (crc & 0xFF) && bt[77] == (crc >> 24), "BT output CRC32 stored little-endian over seed 0xA2");
		check(bluetoothCrc(0xA1, bt.data(), 74) != crc, "input and output CRC seeds differ");
		std::array<std::uint8_t, 78> in{};
		in[0] = 0x11; in[3] = 1; in[4] = 2; in[5] = 3; in[6] = 4; in[7] = 0xA8; in[8] = 0x08; in[9] = 0x02; in[10] = 77; in[11] = 99;
		const std::uint32_t inCrc = bluetoothCrc(BluetoothInputCrcSeed, in.data(), 74);
		for (unsigned i = 0; i < 4; ++i) in[74 + i] = static_cast<std::uint8_t>(inCrc >> (8 * i));
		ReportKind kind = ReportKind::None;
		InputState parsed;
		check(parseInputReport(in.data(), in.size(), parsed, &kind) && kind == ReportKind::BluetoothFull, "accept valid BT 0x11 input");
		check(parsed.sticks == std::array<std::uint8_t, 4>{1, 2, 3, 4} && parsed.hat == 8 && parsed.buttons[1] && parsed.buttons[3], "decode BT sticks/hat/face (+2 offset)");
		check(parsed.buttons[7] && parsed.buttons[13] && parsed.triggers == std::array<std::uint8_t, 2>{77, 99}, "decode BT R2 and touchpad click");
		in[20] ^= 0xFF;
		check(!parseInputReport(in.data(), in.size(), parsed, &kind) && kind == ReportKind::None, "reject BT report with bad CRC");
		std::array<std::uint8_t, 547> padded{};
		std::copy(in.begin(), in.end(), padded.begin());
		in[20] ^= 0xFF; // restore the byte corrupted above
		std::copy(in.begin(), in.end(), padded.begin());
		check(parseInputReport(padded.data(), padded.size(), parsed, &kind) && kind == ReportKind::BluetoothFull,
			"accept Windows-padded 547-byte BT 0x11 read");
		std::array<std::uint8_t, 10> minimal{};
		minimal[0] = 1; minimal[5] = 0x28; minimal[7] = 0x02; minimal[8] = 5; minimal[9] = 6;
		check(parseInputReport(minimal.data(), minimal.size(), parsed, &kind) && kind == ReportKind::BluetoothMinimal && parsed.buttons[13] && parsed.triggers[1] == 6,
			"decode BT minimal 0x01 report");
	}
	{
		const auto virt = makeVirtualOutputReport(1, 2, 3, 4, 5);
		check(virt[0] == 5 && virt[1] == 0x03 && virt[4] == 4 && virt[5] == 5 && virt[6] == 1 && virt[22] == 0 && virt[23] == 0,
			"virtual DS4 report carries only motors and lightbar");
	}
	if (ok) std::cout << "DualShock 4 protocol self-tests passed.\n";
	return ok;
}

} // namespace ds4
