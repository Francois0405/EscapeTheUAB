#include "src/platform/dualshock4/DualShock4AudioEndpoint.h"
#include "src/platform/dualshock4/DualShock4DeviceSelection.h"

#include <iostream>

using namespace ds4::selection;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cerr << "FAIL: " << msg << '\n'; ++failures; } } while (0)

static HidCandidate Pad(std::uint16_t pid, Bus bus, bool virt) {
	HidCandidate c; c.vendor = ds4::VendorId; c.product = pid; c.bus = bus; c.viaViGEm = virt; return c;
}

int main() {
	// The measured setup: physical V2 over Bluetooth (09CC) plus DS4Windows' virtual DS4 (05C4).
	const std::vector<HidCandidate> measured{Pad(0x05C4, Bus::Usb, true), Pad(0x09CC, Bus::Bluetooth, false)};
	auto s = ChooseHid(measured, true, false);
	CHECK(s.owner == EffectOwner::DS4Windows && s.transport == ds4::Transport::VirtualDs4 && s.effectIndex == 0,
		"with DS4Windows virtual pad, effects go to the virtual pad, not the physical one");
	CHECK(s.readerIndex == 1, "physical BT pad is only a read-only touchpad observer");
	CHECK(s.virtualProduct == 0x05C4 && s.physicalProduct == 0x09CC, "report both product ids for joystick arbitration");
	s = ChooseHid({Pad(0x09CC, Bus::Bluetooth, false)}, false, false);
	CHECK(s.owner == EffectOwner::Game && s.transport == ds4::Transport::Bluetooth && s.effectIndex == 0, "native Bluetooth is written directly");
	s = ChooseHid({Pad(0x09CC, Bus::Usb, false)}, false, false);
	CHECK(s.owner == EffectOwner::Game && s.transport == ds4::Transport::Usb, "native USB is written directly");
	s = ChooseHid({Pad(0x09CC, Bus::Bluetooth, false), Pad(0x09CC, Bus::Usb, false)}, false, false);
	CHECK(s.readerIndex == 1 && s.transport == ds4::Transport::Usb, "USB wins when the same pad is visible twice");
	s = ChooseHid({Pad(0x09CC, Bus::Bluetooth, false)}, true, false);
	CHECK(s.owner == EffectOwner::DS4Windows && s.effectIndex == -1 && s.readerIndex == 0,
		"DS4Windows running with Xbox emulation: the game never writes to the physical pad");
	s = ChooseHid({Pad(0x09CC, Bus::Bluetooth, false)}, true, true);
	CHECK(s.owner == EffectOwner::Game && s.effectIndex == 0, "explicit direct-effects override");
	CHECK(ChooseHid({}, false, false).transport == ds4::Transport::None, "no pad");
	HidCandidate other; other.vendor = 0x045E; other.product = 0x028E;
	CHECK(ChooseHid({other}, false, false).transport == ds4::Transport::None, "non-DS4 devices are ignored");

	GamepadHint hint{true, 0x05C4, 0x09CC};
	std::vector<JoystickCandidate> joy{{0, true, 0x054C, 0x09CC, false}, {1, true, 0x054C, 0x05C4, false}};
	CHECK(ChooseGamepad(joy, hint, -1) == 1, "DS4Windows virtual pad is chosen regardless of GLFW ordering");
	CHECK(ChooseGamepad(joy, hint, 0) == 1, "a previous physical choice does not keep a duplicate alive");
	CHECK(ChooseGamepad(joy, GamepadHint{}, 0) == 0, "without DS4Windows the previous pad stays selected");
	CHECK(ChooseGamepad(joy, GamepadHint{}, -1) == 0, "first pad by default");
	std::vector<JoystickCandidate> xbox{{0, true, 0x054C, 0x09CC, false}, {1, true, 0x045E, 0x028E, true}};
	CHECK(ChooseGamepad(xbox, GamepadHint{true, 0, 0x09CC}, -1) == 1, "XInput virtual pad wins over the physical pad");
	CHECK(ChooseGamepad({{0, false, 0, 0, false}}, hint, -1) == -1, "non-gamepad mappings are ignored");
	using ds4::audio::EndpointKind;
	auto e = ds4::audio::ChooseEndpoint({"Speakers (Realtek)", "Wireless Controller", "DS4Windows Controller 1 Audio (DualShock 4)"});
	CHECK(e.index == 2 && e.kind == EndpointKind::DS4WindowsVirtual, "the DS4Windows virtual Bluetooth endpoint wins over a wired one");
	e = ds4::audio::ChooseEndpoint({"Speakers (Realtek)", "Wireless Controller"});
	CHECK(e.index == 1 && e.kind == EndpointKind::WiredController, "USB speaker endpoint");
	e = ds4::audio::ChooseEndpoint({"Speakers", "DS4Windows Controller 1 Microphone", "Headset"});
	CHECK(e.index == -1 && e.kind == EndpointKind::None, "microphones and unrelated devices never match");
	if (failures == 0) std::cout << "DualShock 4 selection tests passed.\n";
	return failures == 0 ? 0 : 1;
}
