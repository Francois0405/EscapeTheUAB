#include "src/platform/dualshock4/DualShock4Protocol.h"

#include <algorithm>
#include <iostream>

namespace ds4 {

bool parseInputReport(const std::uint8_t* bytes, std::size_t size, InputState& out) {
	if (bytes == nullptr || size != UsbInputReportSize || bytes[0] != UsbInputReportId) return false;
	out.sticks = {bytes[1], bytes[2], bytes[3], bytes[4]};
	out.hat = bytes[5] & 0x0F;
	for (unsigned bit = 0; bit < 4; ++bit) out.buttons[bit] = (bytes[5] & (0x10u << bit)) != 0;
	for (unsigned bit = 0; bit < 8; ++bit) out.buttons[4 + bit] = (bytes[6] & (1u << bit)) != 0;
	out.buttons[12] = (bytes[7] & 0x01) != 0;
	out.buttons[13] = (bytes[7] & 0x02) != 0;
	out.triggers = {bytes[8], bytes[9]};
	return true;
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
	if (ok) std::cout << "DualShock 4 protocol self-tests passed.\n";
	return ok;
}

} // namespace ds4
