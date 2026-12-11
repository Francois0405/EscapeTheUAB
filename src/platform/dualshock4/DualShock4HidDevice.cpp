#include "src/platform/dualshock4/DualShock4HidDevice.h"

#include "src/platform/dualshock4/DualShock4Protocol.h"
#include <hidapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <string>

namespace ds4::platform {

struct HidDevice::Impl {
	hid_device* handle = nullptr;
	bool initialized = false;
	bool usbReady = false;
	bool dirty = true;
	bool routeDirty = true;
	bool routeSpeaker = false;
	bool previousTouchpad = false;
	std::uint8_t red = 0, green = 0, blue = 0;
	std::uint8_t smallMotor = 0, largeMotor = 0;
	std::uint8_t speakerVolume = 0x4F;
	std::chrono::steady_clock::time_point retryAt{};
	std::chrono::steady_clock::time_point outputAt{};

	void closeHandle() {
		if (handle) hid_close(handle);
		handle = nullptr;
		usbReady = false;
		previousTouchpad = false;
		smallMotor = largeMotor = 0;
		dirty = true;
		routeDirty = true;
	}
	void tryOpen() {
		const auto now = std::chrono::steady_clock::now();
		if (handle || now < retryAt) return;
		retryAt = now + std::chrono::milliseconds(500);
		hid_device_info* list = hid_enumerate(VendorId, ProductId);
		for (auto* item = list; item != nullptr; item = item->next) {
			if (!item->path) continue;
			handle = hid_open_path(item->path);
			if (handle) {
				std::wcerr << L"DualShock 4 HID opened; validating USB input report.\n";
				break;
			}
		}
		hid_free_enumeration(list);
	}
	bool sendRoute() {
		const unsigned char feature[]{0xE0, 0x00, static_cast<unsigned char>(routeSpeaker ? 0x03 : 0x00)};
		if (!handle || !usbReady) return false;
		const int result = hid_send_feature_report(handle, feature, sizeof(feature));
		if (result != static_cast<int>(sizeof(feature))) return false;
		routeDirty = false;
		return true;
	}
	bool sendOutput() {
		if (!handle || !usbReady) return false;
		const auto report = makeOutputReport(red, green, blue, smallMotor, largeMotor, speakerVolume);
		const int result = hid_write(handle, report.data(), report.size());
		if (result != static_cast<int>(report.size())) return false;
		dirty = false;
		outputAt = std::chrono::steady_clock::now();
		return true;
	}
};

HidDevice::HidDevice() : impl_(std::make_unique<Impl>()) {}
HidDevice::~HidDevice() { shutdown(); }

bool HidDevice::initialize() {
	if (impl_->initialized) return true;
	if (hid_init() != 0) return false;
	impl_->initialized = true;
	impl_->tryOpen();
	return true;
}

void HidDevice::shutdown() {
	if (!impl_ || !impl_->initialized) return;
	impl_->smallMotor = impl_->largeMotor = 0;
	impl_->red = impl_->green = impl_->blue = 0;
	impl_->dirty = true;
	if (impl_->usbReady) impl_->sendOutput();
	if (impl_->routeSpeaker) {
		impl_->routeSpeaker = false;
		impl_->routeDirty = true;
		impl_->sendRoute();
	}
	impl_->closeHandle();
	hid_exit();
	impl_->initialized = false;
}

bool HidDevice::update() {
	if (!impl_->initialized) return false;
	impl_->tryOpen();
	if (!impl_->handle) return false;
	std::array<unsigned char, 128> report{};
	const int count = hid_read_timeout(impl_->handle, report.data(), report.size(), 0);
	if (count < 0) {
		std::cerr << "DualShock 4 HID disconnected; waiting for USB reconnect.\n";
		impl_->closeHandle();
		return false;
	}
	bool touchpadPressed = false;
	if (count > 0) {
		InputState state;
		if (parseInputReport(report.data(), static_cast<std::size_t>(count), state)) {
			if (!impl_->usbReady) {
				impl_->usbReady = true;
				impl_->dirty = impl_->routeDirty = true;
				std::cout << "DualShock 4 USB report 0x01 confirmed; restoring saved output state.\n";
			}
			touchpadPressed = state.buttons[13] && !impl_->previousTouchpad;
			impl_->previousTouchpad = state.buttons[13];
		}
	}
	if (impl_->usbReady && (impl_->dirty || impl_->routeDirty) &&
		(std::chrono::steady_clock::now() - impl_->outputAt) >= std::chrono::milliseconds(33)) {
		// Keep the feature route retryable even when the last 0x05 output report succeeded.
		if (impl_->dirty) impl_->sendOutput();
		if (impl_->routeDirty) impl_->sendRoute();
	}
	return touchpadPressed;
}

bool HidDevice::connected() const { return impl_->usbReady; }

void HidDevice::setLightbar(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
	if (impl_->red == red && impl_->green == green && impl_->blue == blue) return;
	impl_->red = red; impl_->green = green; impl_->blue = blue; impl_->dirty = true;
}

void HidDevice::setMotors(std::uint8_t smallMotor, std::uint8_t largeMotor) {
	if (impl_->smallMotor == smallMotor && impl_->largeMotor == largeMotor) return;
	impl_->smallMotor = smallMotor; impl_->largeMotor = largeMotor; impl_->dirty = true;
}

void HidDevice::setSpeakerVolumePercent(int percent) {
	const auto volume = speakerVolumePercentToRegister(std::clamp(percent, 0, 100));
	if (impl_->speakerVolume == volume) return;
	impl_->speakerVolume = volume; impl_->dirty = true;
}

void HidDevice::setSpeakerRoute(bool builtInSpeaker) {
	if (impl_->routeSpeaker == builtInSpeaker) return;
	impl_->routeSpeaker = builtInSpeaker; impl_->routeDirty = true;
}

} // namespace ds4::platform
