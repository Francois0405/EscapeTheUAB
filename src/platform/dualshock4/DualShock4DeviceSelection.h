#pragma once

// Pure device arbitration for DualShock 4 pads. A physical pad, DS4Windows' ViGEm virtual pad and an XInput
// virtual pad can all be visible at once; this decides which one feeds input and which one receives effects so
// that nothing is read twice and two programs never overwrite the same lightbar/motor state.
#include "src/platform/dualshock4/DualShock4Protocol.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ds4::selection {

enum class Bus { Unknown, Usb, Bluetooth };
enum class EffectOwner { None, Game, DS4Windows };

struct HidCandidate {
	std::uint16_t vendor = 0;
	std::uint16_t product = 0;
	Bus bus = Bus::Unknown;
	bool viaViGEm = false; // an ancestor of the HID node is ROOT\... (virtual bus), never inferred from ids alone
	std::string path;
};

struct HidSelection {
	int effectIndex = -1;  // HID node that receives lightbar/rumble; -1 when the game must not write
	int readerIndex = -1;  // physical node opened read-only to observe the touchpad click
	Transport transport = Transport::None;
	EffectOwner owner = EffectOwner::None;
	bool virtualPresent = false;
	bool physicalPresent = false;
	std::uint16_t virtualProduct = 0;
	std::uint16_t physicalProduct = 0;
};

inline bool IsDualShock4(const HidCandidate& c) {
	return c.vendor == VendorId && (c.product == ProductId || c.product == VirtualProductId);
}

inline HidSelection ChooseHid(const std::vector<HidCandidate>& list, bool ds4WindowsRunning, bool forceDirect) {
	HidSelection out;
	int virtualIdx = -1, physicalIdx = -1;
	for (int i = 0; i < static_cast<int>(list.size()); ++i) {
		const auto& c = list[i];
		if (!IsDualShock4(c)) continue;
		if (c.viaViGEm) { if (virtualIdx < 0) virtualIdx = i; }
		else if (physicalIdx < 0 || (c.bus == Bus::Usb && list[physicalIdx].bus != Bus::Usb)) physicalIdx = i;
	}
	out.virtualPresent = virtualIdx >= 0;
	out.physicalPresent = physicalIdx >= 0;
	if (out.virtualPresent) out.virtualProduct = list[virtualIdx].product;
	if (out.physicalPresent) out.physicalProduct = list[physicalIdx].product;
	out.readerIndex = physicalIdx;
	auto physicalTransport = [&]() { return list[physicalIdx].bus == Bus::Usb ? Transport::Usb : Transport::Bluetooth; };
	if (out.virtualPresent && !forceDirect) {
		out.effectIndex = virtualIdx; out.transport = Transport::VirtualDs4; out.owner = EffectOwner::DS4Windows;
	} else if (out.physicalPresent) {
		out.transport = physicalTransport();
		if (ds4WindowsRunning && !forceDirect) out.owner = EffectOwner::DS4Windows; // e.g. Xbox emulation: it owns the pad
		else { out.effectIndex = physicalIdx; out.owner = EffectOwner::Game; }
	} else if (out.virtualPresent) { // forced direct but only a virtual pad exists
		out.effectIndex = virtualIdx; out.transport = Transport::VirtualDs4; out.owner = EffectOwner::DS4Windows;
	}
	return out;
}

struct JoystickCandidate {
	int id = -1;
	bool gamepad = false;
	std::uint16_t vendor = 0, product = 0;
	bool xinput = false;
};

struct GamepadHint {
	bool preferVirtual = false; // a DS4Windows virtual pad or the DS4Windows process owns the physical pad
	std::uint16_t virtualProduct = 0, physicalProduct = 0;
};

inline bool LooksVirtual(const JoystickCandidate& c, const GamepadHint& h) {
	if (c.xinput) return true;
	return c.vendor == VendorId && h.virtualProduct != 0 && c.product == h.virtualProduct &&
		h.virtualProduct != h.physicalProduct;
}

// Exactly one joystick feeds the game. Prefers the virtual pad when DS4Windows owns the physical one, keeps the
// previous choice while it is still eligible, and never merges several pads.
inline int ChooseGamepad(const std::vector<JoystickCandidate>& list, const GamepadHint& hint, int previous) {
	std::vector<const JoystickCandidate*> eligible;
	for (const auto& c : list) if (c.gamepad) eligible.push_back(&c);
	if (hint.preferVirtual) {
		std::vector<const JoystickCandidate*> virt;
		for (auto* c : eligible) if (LooksVirtual(*c, hint)) virt.push_back(c);
		if (!virt.empty()) eligible = virt;
	}
	for (auto* c : eligible) if (c->id == previous) return previous;
	return eligible.empty() ? -1 : eligible.front()->id;
}

} // namespace ds4::selection
