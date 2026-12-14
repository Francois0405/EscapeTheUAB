#include "src/platform/dualshock4/DualShock4HidDevice.h"

#include "src/platform/dualshock4/DualShock4Protocol.h"
#include <hidapi.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <initguid.h>
#include <cfgmgr32.h>
#include <devpropdef.h>
#include <devpkey.h>
#include <tlhelp32.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cwchar>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace ds4::platform {
namespace {

using Clock = std::chrono::steady_clock;

#if defined(_WIN32)
// A ViGEm pad is a child of the ROOT\ virtual bus; physical USB/Bluetooth pads never are. This is what lets the
// game tell DS4Windows' virtual DS4 from a real one: both report Sony ids, so ids alone cannot decide it.
bool PathBelongsToVirtualBus(const char* path) {
	if (!path) return false;
	const int wide = MultiByteToWideChar(CP_UTF8, 0, path, -1, nullptr, 0);
	if (wide <= 0) return false;
	std::wstring interfacePath(static_cast<std::size_t>(wide), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, path, -1, interfacePath.data(), wide);
	DEVPROPTYPE type = 0;
	ULONG bytes = 0;
	CM_Get_Device_Interface_PropertyW(interfacePath.c_str(), &DEVPKEY_Device_InstanceId, &type, nullptr, &bytes, 0);
	if (bytes == 0) return false;
	std::wstring instance(bytes / sizeof(wchar_t) + 1, L'\0');
	if (CM_Get_Device_Interface_PropertyW(interfacePath.c_str(), &DEVPKEY_Device_InstanceId, &type,
		reinterpret_cast<PBYTE>(instance.data()), &bytes, 0) != CR_SUCCESS) return false;
	DEVINST node = 0;
	if (CM_Locate_DevNodeW(&node, instance.data(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return false;
	for (int depth = 0; depth < 12; ++depth) {
		DEVINST parent = 0;
		if (CM_Get_Parent(&parent, node, 0) != CR_SUCCESS) return false;
		std::array<wchar_t, MAX_DEVICE_ID_LEN> id{};
		if (CM_Get_Device_IDW(parent, id.data(), static_cast<ULONG>(id.size()), 0) != CR_SUCCESS) return false;
		if (_wcsnicmp(id.data(), L"ROOT\\", 5) == 0) return true;
		node = parent;
	}
	return false;
}

bool IsDs4WindowsRunning() {
	HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) return false;
	PROCESSENTRY32W entry{};
	entry.dwSize = sizeof(entry);
	bool found = false;
	for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry))
		found = _wcsicmp(entry.szExeFile, L"DS4Windows.exe") == 0;
	CloseHandle(snapshot);
	return found;
}
#else
bool PathBelongsToVirtualBus(const char*) { return false; }
bool IsDs4WindowsRunning() { return false; }
#endif

struct Node {
	hid_device* handle = nullptr;
	std::string path;
	Transport transport = Transport::None;
	bool ready = false;
	bool touchpad = false;
	InputState state{};
	Clock::time_point extendedAt{}; // last extended Bluetooth report
	void close() {
		extendedAt = {};
		if (handle) hid_close(handle);
		handle = nullptr; ready = false; touchpad = false; path.clear(); transport = Transport::None;
	}
};

const char* TransportName(Transport transport) {
	switch (transport) {
	case Transport::Usb: return "USB";
	case Transport::Bluetooth: return "Bluetooth";
	case Transport::VirtualDs4: return "DS4Windows (DS4 virtual)";
	default: return "sin mando";
	}
}

} // namespace

struct HidDevice::Impl {
	bool initialized = false;
	bool forceDirect = false;
	bool routeSpeaker = false;
	bool routeDirty = true;
	bool dirty = true;
	bool ds4WindowsRunning = false;
	Node effect;  // receives lightbar/rumble when the game is allowed to write
	Node reader;  // physical pad opened for reading only (touchpad); unused when the effect node is the physical pad
	selection::HidSelection selection;
	std::map<std::string, bool> virtualCache;
	std::uint8_t red = 0, green = 0, blue = 0;
	std::uint8_t smallMotor = 0, largeMotor = 0;
	std::uint8_t speakerVolume = 0x4F;
	Clock::time_point refreshAt{};
	Clock::time_point outputAt{};
	std::string lastLog;

	void resetOutputState() { dirty = true; routeDirty = true; }

	void refresh(bool force) {
		const auto now = Clock::now();
		if (!force && now < refreshAt) return;
		refreshAt = now + std::chrono::milliseconds(1000);
		ds4WindowsRunning = IsDs4WindowsRunning();
		std::vector<selection::HidCandidate> list;
		std::vector<std::string> paths;
		hid_device_info* head = hid_enumerate(VendorId, 0);
		for (auto* item = head; item != nullptr; item = item->next) {
			if (!item->path) continue;
			if (item->product_id != ProductId && item->product_id != VirtualProductId) continue;
			selection::HidCandidate candidate;
			candidate.vendor = item->vendor_id;
			candidate.product = item->product_id;
			candidate.bus = item->bus_type == HID_API_BUS_BLUETOOTH ? selection::Bus::Bluetooth
				: item->bus_type == HID_API_BUS_USB ? selection::Bus::Usb : selection::Bus::Unknown;
			auto cached = virtualCache.find(item->path);
			if (cached == virtualCache.end()) cached = virtualCache.emplace(item->path, PathBelongsToVirtualBus(item->path)).first;
			candidate.viaViGEm = cached->second;
			candidate.path = item->path;
			list.push_back(candidate);
			paths.push_back(item->path);
		}
		hid_free_enumeration(head);
		selection = selection::ChooseHid(list, ds4WindowsRunning, forceDirect);
		const std::string effectPath = selection.effectIndex >= 0 ? paths[selection.effectIndex] : std::string();
		std::string readerPath = selection.readerIndex >= 0 ? paths[selection.readerIndex] : std::string();
		if (readerPath == effectPath) readerPath.clear();
		syncNode(effect, effectPath, selection.transport);
		const Transport readerTransport = selection.readerIndex >= 0 &&
			list[selection.readerIndex].bus == selection::Bus::Usb ? Transport::Usb : Transport::Bluetooth;
		syncNode(reader, readerPath, readerTransport);
		logSelection();
	}

	void syncNode(Node& node, const std::string& wanted, Transport transport) {
		if (!node.path.empty() && node.path != wanted) {
			node.close();
			resetOutputState();
		}
		if (wanted.empty() || node.handle) return;
		node.handle = hid_open_path(wanted.c_str());
		if (!node.handle) return; // exclusive owner (DS4Windows exclusive mode / HidHide): retry on next refresh
		node.path = wanted;
		node.transport = transport;
		node.ready = false;
		resetOutputState();
	}

	void logSelection() {
		const std::string line = std::string(TransportName(selection.transport)) +
			" owner=" + (selection.owner == selection::EffectOwner::Game ? "juego" :
				selection.owner == selection::EffectOwner::DS4Windows ? "DS4Windows" : "-") +
			" virtual=" + (selection.virtualPresent ? "si" : "no") + " fisico=" + (selection.physicalPresent ? "si" : "no") +
			" DS4Windows=" + (ds4WindowsRunning ? "activo" : "no");
		if (line == lastLog) return;
		lastLog = line;
		std::cout << "DualShock 4: " << line << '\n';
	}

	// Drains every pending report so the newest state wins; returns false if the node was lost.
	void poll(Node& node) {
		if (!node.handle) return;
		std::array<unsigned char, 560> report{};
		for (int guard = 0; guard < 24; ++guard) {
			const int count = hid_read_timeout(node.handle, report.data(), report.size(), 0);
			if (count < 0) {
				std::cerr << "DualShock 4 HID node lost (" << TransportName(node.transport) << "); retrying.\n";
				node.close();
				resetOutputState();
				refreshAt = Clock::now() + std::chrono::milliseconds(300);
				return;
			}
			if (count == 0) break;
			InputState state;
			ReportKind kind = ReportKind::None;
			if (!parseInputReport(report.data(), static_cast<std::size_t>(count), state, &kind)) continue;
			node.state = state;
			if (kind == ReportKind::BluetoothFull) node.extendedAt = Clock::now();
			if (!node.ready) {
				node.ready = true;
				resetOutputState();
				std::cout << "DualShock 4 " << TransportName(node.transport) << " reports confirmed; restoring output state.\n";
			}
			node.touchpad = state.buttons[13];
		}
	}

	bool sendRoute() {
		const unsigned char feature[]{0xE0, 0x00, static_cast<unsigned char>(routeSpeaker ? 0x03 : 0x00)};
		if (!effect.handle || !effect.ready || effect.transport != Transport::Usb) return false;
		if (hid_send_feature_report(effect.handle, feature, sizeof(feature)) != static_cast<int>(sizeof(feature))) return false;
		routeDirty = false;
		return true;
	}

	bool sendOutput() {
		if (!effect.handle || !effect.ready) return false;
		int result = -1, expected = 0;
		switch (effect.transport) {
		case Transport::Usb: {
			const auto report = makeOutputReport(red, green, blue, smallMotor, largeMotor, speakerVolume);
			expected = static_cast<int>(report.size()); result = hid_write(effect.handle, report.data(), report.size()); break;
		}
		case Transport::VirtualDs4: {
			const auto report = makeVirtualOutputReport(red, green, blue, smallMotor, largeMotor);
			expected = static_cast<int>(report.size()); result = hid_write(effect.handle, report.data(), report.size()); break;
		}
		case Transport::Bluetooth: {
			const auto report = makeBluetoothOutputReport(red, green, blue, smallMotor, largeMotor);
			expected = static_cast<int>(report.size()); result = hid_write(effect.handle, report.data(), report.size()); break;
		}
		default: return false;
		}
		if (result != expected) return false;
		dirty = false;
		outputAt = Clock::now();
		return true;
	}

	bool motorsActive() const { return smallMotor != 0 || largeMotor != 0; }
};

HidDevice::HidDevice() : impl_(std::make_unique<Impl>()) {}
HidDevice::~HidDevice() { shutdown(); }

bool HidDevice::initialize() {
	if (impl_->initialized) return true;
	if (hid_init() != 0) return false;
	impl_->initialized = true;
	impl_->refresh(true);
	return true;
}

void HidDevice::shutdown() {
	if (!impl_ || !impl_->initialized) return;
	impl_->smallMotor = impl_->largeMotor = 0;
	impl_->red = impl_->green = impl_->blue = 0;
	impl_->dirty = true;
	if (impl_->effect.ready) impl_->sendOutput();
	if (impl_->routeSpeaker) {
		impl_->routeSpeaker = false;
		impl_->routeDirty = true;
		impl_->sendRoute();
	}
	impl_->effect.close();
	impl_->reader.close();
	hid_exit();
	impl_->initialized = false;
}

bool HidDevice::update() {
	if (!impl_->initialized) return false;
	impl_->refresh(false);
	impl_->poll(impl_->effect);
	impl_->poll(impl_->reader);
	const auto now = Clock::now();
	const bool keepAlive = impl_->motorsActive() && now - impl_->outputAt >= std::chrono::milliseconds(500);
	if (impl_->effect.ready && (impl_->dirty || impl_->routeDirty || keepAlive) &&
		now - impl_->outputAt >= std::chrono::milliseconds(33)) {
		// The feature route stays retryable even when the last output report succeeded.
		if (impl_->dirty || keepAlive) impl_->sendOutput();
		if (impl_->routeDirty && impl_->effect.transport == Transport::Usb) impl_->sendRoute();
	}
	return impl_->effect.touchpad || impl_->reader.touchpad;
}

bool HidDevice::extendedBluetoothState(InputState& out) const {
	for (const Node* node : {&impl_->effect, &impl_->reader}) {
		if (node->transport != Transport::Bluetooth || node->extendedAt == Clock::time_point{} ||
			Clock::now() - node->extendedAt > std::chrono::seconds(1)) continue;
		out = node->state;
		return true;
	}
	return false;
}

bool HidDevice::connected() const { return impl_->effect.ready || impl_->reader.ready; }
bool HidDevice::effectsDeliverable() const { return impl_->effect.ready; }
bool HidDevice::usbSpeakerRoutable() const { return impl_->effect.ready && impl_->effect.transport == Transport::Usb; }

Status HidDevice::status() const {
	Status out;
	out.transport = impl_->selection.transport;
	out.owner = impl_->selection.owner;
	out.physicalPresent = impl_->selection.physicalPresent;
	out.virtualPresent = impl_->selection.virtualPresent;
	out.virtualProduct = impl_->selection.virtualProduct;
	out.physicalProduct = impl_->selection.physicalProduct;
	out.ds4WindowsRunning = impl_->ds4WindowsRunning;
	using selection::EffectOwner;
	if (out.transport == Transport::None && !out.ds4WindowsRunning) out.text = "Sin acceso HID al mando";
	else if (out.owner == EffectOwner::DS4Windows && impl_->effect.ready)
		out.text = "DS4Windows controla el mando; luz y vibracion pasan por su DS4 virtual (perfil: Lightbar > Passthru)";
	else if (out.owner == EffectOwner::DS4Windows)
		out.text = "DS4Windows controla el mando; luz y vibracion no disponibles desde el juego";
	else if (impl_->effect.ready)
		out.text = std::string("Mando directo por ") + TransportName(out.transport);
	else out.text = std::string("Mando ") + TransportName(out.transport) + ": esperando informes";
	return out;
}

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

void HidDevice::setForceDirectEffects(bool force) {
	if (impl_->forceDirect == force) return;
	impl_->forceDirect = force;
	impl_->refresh(true);
}

} // namespace ds4::platform
