#pragma once

#include "src/platform/dualshock4/DualShock4DeviceSelection.h"

#include <cstdint>
#include <string>

#if defined(ENTORNVGI_HAS_HIDAPI)
#include <memory>
#endif

namespace ds4::platform {

struct Status {
	Transport transport = Transport::None;                 // where effects go (or would go)
	selection::EffectOwner owner = selection::EffectOwner::None;
	bool physicalPresent = false;
	bool virtualPresent = false;
	bool ds4WindowsRunning = false;
	std::uint16_t virtualProduct = 0;
	std::uint16_t physicalProduct = 0;
	std::string text;                                       // one-line, user-facing summary
};

class HidDevice {
public:
	#if !defined(ENTORNVGI_HAS_HIDAPI)
	bool initialize() { return false; }
	void shutdown() {}
	bool update() { return false; }
	bool extendedBluetoothState(InputState&) const { return false; }
	bool connected() const { return false; }
	bool effectsDeliverable() const { return false; }
	bool usbSpeakerRoutable() const { return false; }
	Status status() const { return {}; }
	void setLightbar(std::uint8_t, std::uint8_t, std::uint8_t) {}
	void setMotors(std::uint8_t, std::uint8_t) {}
	void setSpeakerVolumePercent(int) {}
	void setSpeakerRoute(bool) {}
	void setForceDirectEffects(bool) {}
	#else
	HidDevice();
	~HidDevice();
	HidDevice(const HidDevice&) = delete;
	HidDevice& operator=(const HidDevice&) = delete;

	bool initialize();
	void shutdown();
	// Non-blocking polling. Returns the *level* of the physical touchpad click seen by any open HID node; the
	// caller derives the edge once so a duplicated source can never toggle twice.
	bool update();
	// Sticks and buttons of a pad that is sending the extended Bluetooth report (the OS joystick is stale then).
	bool extendedBluetoothState(InputState& out) const;
	// A DualShock 4 is present and delivering valid reports on any transport.
	bool connected() const;
	// The game may write lightbar/rumble (it owns the pad or the virtual DS4Windows pad accepts them).
	bool effectsDeliverable() const;
	// Built-in speaker routing (E0 feature report) exists only for the pad wired over USB.
	bool usbSpeakerRoutable() const;
	Status status() const;
	void setLightbar(std::uint8_t red, std::uint8_t green, std::uint8_t blue);
	void setMotors(std::uint8_t smallMotor, std::uint8_t largeMotor);
	void setSpeakerVolumePercent(int percent);
	void setSpeakerRoute(bool builtInSpeaker);
	// Force writing to the physical pad even when DS4Windows is active (may fight with it).
	void setForceDirectEffects(bool force);
	#endif

private:
#if defined(ENTORNVGI_HAS_HIDAPI)
	struct Impl;
	std::unique_ptr<Impl> impl_;
#endif
};

} // namespace ds4::platform
