#pragma once

#include <cstdint>

#if defined(ENTORNVGI_HAS_HIDAPI)
#include <memory>
#endif

namespace ds4::platform {

class HidDevice {
public:
	#if !defined(ENTORNVGI_HAS_HIDAPI)
	bool initialize() { return false; }
	void shutdown() {}
	bool update() { return false; }
	bool connected() const { return false; }
	void setLightbar(std::uint8_t, std::uint8_t, std::uint8_t) {}
	void setMotors(std::uint8_t, std::uint8_t) {}
	void setSpeakerVolumePercent(int) {}
	void setSpeakerRoute(bool) {}
	#else
	HidDevice();
	~HidDevice();
	HidDevice(const HidDevice&) = delete;
	HidDevice& operator=(const HidDevice&) = delete;

	bool initialize();
	void shutdown();
	// Non-blocking polling; true means the USB touchpad was pressed this frame.
	bool update();
	bool connected() const;
	void setLightbar(std::uint8_t red, std::uint8_t green, std::uint8_t blue);
	void setMotors(std::uint8_t smallMotor, std::uint8_t largeMotor);
	void setSpeakerVolumePercent(int percent);
	void setSpeakerRoute(bool builtInSpeaker);
	#endif

private:
#if defined(ENTORNVGI_HAS_HIDAPI)
	struct Impl;
	std::unique_ptr<Impl> impl_;
#endif
};

} // namespace ds4::platform
