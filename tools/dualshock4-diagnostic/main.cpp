#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis_compat.h"
#undef STB_VORBIS_HEADER_ONLY

#include "protocol.h"
#include "audio_math.h"
#include <hidapi.h>
#include <conio.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;
constexpr std::array<const char*, 14> ButtonNames{
	"Square", "Cross", "Circle", "Triangle", "L1", "R1", "L2 digital", "R2 digital",
	"Share", "Options", "L3", "R3", "PS", "Touchpad"
};
constexpr std::array<std::array<std::uint8_t, 3>, 6> Colors{{
	{{255, 0, 0}}, {{0, 255, 0}}, {{0, 0, 255}}, {{255, 255, 255}}, {{255, 96, 0}}, {{160, 0, 255}}
}};
constexpr std::array<const char*, 6> ColorNames{"Red", "Green", "Blue", "White", "Orange", "Purple"};

struct HidCandidate {
	std::wstring path;
	std::wstring serial;
	std::wstring product;
	int interfaceNumber = -1;
};

std::wstring widen(const std::string& value) {
	return std::wstring(value.begin(), value.end());
}

std::vector<HidCandidate> enumerateControllers() {
	std::vector<HidCandidate> found;
	hid_device_info* list = hid_enumerate(ds4::VendorId, ds4::ProductId);
	for (auto* item = list; item != nullptr; item = item->next) {
		HidCandidate c;
		c.path = widen(item->path ? item->path : "");
		c.serial = item->serial_number ? item->serial_number : L"";
		c.product = item->product_string ? item->product_string : L"";
		c.interfaceNumber = item->interface_number;
		found.push_back(std::move(c));
	}
	hid_free_enumeration(list);
	return found;
}

class Controller {
public:
	explicit Controller(std::wstring path) : path_(std::move(path)) {}
	~Controller() { shutdown(); }

	bool start() {
		if (hid_init() != 0) return false;
		initialized_ = true;
		thread_ = std::thread([this] { readLoop(); });
		return true;
	}
	void shutdown() {
		if (stopping_.exchange(true)) return;
		setMotors(0, 0);
		if (thread_.joinable()) thread_.join();
		{
			std::lock_guard lock(ioMutex_);
			if (handle_) hid_close(handle_);
			handle_ = nullptr;
		}
		if (initialized_) { hid_exit(); initialized_ = false; }
	}
	bool connected() const { return connected_.load(); }
	bool usbProtocolReady() const { return usbProtocolReady_.load(); }
	ds4::InputState state() const {
		std::lock_guard lock(stateMutex_);
		return state_;
	}
	bool setColor(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
		{ std::lock_guard lock(outputMutex_); red_ = r; green_ = g; blue_ = b; }
		return sendOutput();
	}
	bool setMotors(std::uint8_t small, std::uint8_t large) {
		{ std::lock_guard lock(outputMutex_); smallMotor_ = small; largeMotor_ = large; }
		return sendOutput();
	}
	bool setSpeakerVolumePercent(int percent) {
		const auto reg = ds4::speakerVolumePercentToRegister(percent);
		{ std::lock_guard lock(outputMutex_); speakerVolumeRegister_ = reg; }
		const bool sent = sendOutput();
		std::cout << "Physical speaker volume " << ds4::speakerVolumeRegisterToPercent(reg)
			<< "% (report 0x05 byte 22 = 0x" << std::hex << int(reg) << std::dec << ").\n";
		return sent;
	}
	bool enableSpeakerRouting() {
		const unsigned char feature[]{0xE0, 0x00, 0x03};
		std::lock_guard lock(ioMutex_);
		if (!handle_ || !usbProtocolReady_) return false;
		const int result = hid_send_feature_report(handle_, feature, sizeof(feature));
		if (result < 0) std::wcerr << L"HID feature E0 failed: " << hid_error(handle_) << L'\n';
		const bool sent = result == static_cast<int>(sizeof(feature));
		if (sent) speakerRoutingEnabled_ = true;
		return sent;
	}
	bool sendOutput() {
		std::array<std::uint8_t, 6> output{};
		{ std::lock_guard lock(outputMutex_); output = {red_, green_, blue_, smallMotor_, largeMotor_, speakerVolumeRegister_}; }
		const auto report = ds4::makeOutputReport(output[0], output[1], output[2], output[3], output[4], output[5]);
		std::lock_guard lock(ioMutex_);
		if (!handle_ || !usbProtocolReady_) return false;
		const int result = hid_write(handle_, report.data(), report.size());
		if (result < 0) std::wcerr << L"HID output report failed: " << hid_error(handle_) << L'\n';
		return result == static_cast<int>(report.size());
	}

private:
	void readLoop() {
		std::array<unsigned char, 128> buffer{};
		while (!stopping_) {
			if (!connected_) {
				const auto candidates = enumerateControllers();
				auto it = std::find_if(candidates.begin(), candidates.end(), [this](const auto& c) { return c.path == path_; });
				if (it == candidates.end() && candidates.size() == 1) it = candidates.begin();
				if (it != candidates.end()) {
					std::lock_guard lock(ioMutex_);
					handle_ = hid_open_path(std::string(it->path.begin(), it->path.end()).c_str());
					if (handle_) {
						path_ = it->path;
						connected_ = true;
						std::wcout << L"DS4 USB connected: VID=0x054C PID=0x09CC, interface=" << it->interfaceNumber << L'\n';
					}
				}
				if (!connected_) { std::this_thread::sleep_for(500ms); continue; }
			}
			int count = 0;
			{
				std::lock_guard lock(ioMutex_);
				if (handle_) count = hid_read_timeout(handle_, buffer.data(), buffer.size(), 100);
				else count = -1;
			}
			if (count < 0) {
				std::lock_guard lock(ioMutex_);
				if (handle_) hid_close(handle_);
				handle_ = nullptr;
				connected_ = false;
				usbProtocolReady_ = false;
				{ std::lock_guard outputLock(outputMutex_); red_ = green_ = blue_ = smallMotor_ = largeMotor_ = 0; }
				std::wcerr << L"DS4 disconnected; audio playback to its endpoint must stop. Reconnect USB to retry.\n";
				continue;
			}
			if (count > 0) {
				ds4::InputState next;
				if (ds4::parseInputReport(buffer.data(), static_cast<std::size_t>(count), next)) {
					if (!usbProtocolReady_.exchange(true)) {
						{ std::lock_guard outputLock(outputMutex_); red_ = green_ = blue_ = smallMotor_ = largeMotor_ = 0; }
						sendOutput(); // Safe initial state after attach/reconnect.
						if (speakerRoutingEnabled_) {
							const unsigned char feature[]{0xE0, 0x00, 0x03};
							std::lock_guard ioLock(ioMutex_);
							if (handle_ && hid_send_feature_report(handle_, feature, sizeof(feature)) == static_cast<int>(sizeof(feature)))
								std::cout << "Restored DS4 speaker route and physical volume after USB reconnect.\n";
						}
						std::cout << "USB report 0x01 / 64 bytes confirmed; report 0x05 output is enabled.\n";
					}
					std::lock_guard lock(stateMutex_);
					state_ = next;
				}
			}
		}
	}

	std::wstring path_;
	hid_device* handle_ = nullptr;
	std::thread thread_;
	std::atomic<bool> stopping_{false};
	std::atomic<bool> connected_{false};
	std::atomic<bool> usbProtocolReady_{false};
	std::atomic<bool> speakerRoutingEnabled_{false};
	bool initialized_ = false;
	mutable std::mutex stateMutex_;
	std::mutex ioMutex_;
	std::mutex outputMutex_;
	ds4::InputState state_{};
	std::uint8_t red_ = 0, green_ = 0, blue_ = 0;
	std::uint8_t smallMotor_ = 0, largeMotor_ = 0;
	std::uint8_t speakerVolumeRegister_ = 0x4F;
};

struct Playback {
	std::vector<float> pcm;
	std::atomic<std::size_t> cursor{0};
	std::atomic<bool> ended{false};
	bool tone = false;
	double phase = 0.0;
};

void audioCallback(ma_device* device, void* output, const void*, ma_uint32 frameCount) {
	auto* playback = static_cast<Playback*>(device->pUserData);
	auto* out = static_cast<float*>(output);
	if (playback == nullptr || out == nullptr) return;
	if (playback->tone) {
		const double increment = 2.0 * 3.14159265358979323846 * 330.0 / device->sampleRate;
		for (ma_uint32 i = 0; i < frameCount; ++i) {
			const float sample = static_cast<float>(std::sin(playback->phase) * 0.08);
			out[2 * i] = sample; out[2 * i + 1] = sample;
			playback->phase += increment;
			if (playback->phase >= 2.0 * 3.14159265358979323846) playback->phase -= 2.0 * 3.14159265358979323846;
		}
		return;
	}
	const auto start = playback->cursor.fetch_add(frameCount);
	const std::size_t frames = playback->pcm.size() / 2;
	for (ma_uint32 i = 0; i < frameCount; ++i) {
		const auto source = start + i;
		if (source < frames) { out[2 * i] = playback->pcm[2 * source]; out[2 * i + 1] = playback->pcm[2 * source + 1]; }
		else { out[2 * i] = 0.0f; out[2 * i + 1] = 0.0f; playback->ended = true; }
	}
}

class AudioProbe {
public:
	~AudioProbe() { stopAll(); if (initialized_) ma_context_uninit(&context_); }
	bool init() {
		if (ma_context_init(nullptr, 0, nullptr, &context_) != MA_SUCCESS) return false;
		initialized_ = true;
		return refresh();
	}
	bool refresh() {
		controllerDevice_ = nullptr;
		return ma_context_get_devices(&context_, &playbackInfos_, &playbackCount_, nullptr, nullptr) == MA_SUCCESS;
	}
	void printDevices() const {
		std::cout << "\nMiniaudio playback devices (default Windows device remains unchanged):\n";
		for (ma_uint32 i = 0; i < playbackCount_; ++i)
			std::cout << "  [" << i << "] " << playbackInfos_[i].name << (playbackInfos_[i].isDefault ? " (default)" : "") << '\n';
		if (playbackCount_ == 0) std::cout << "  (none found)\n";
	}
	bool selectControllerDevice(unsigned index) {
		if (index >= playbackCount_) return false;
		controllerDevice_ = &playbackInfos_[index].id;
		std::cout << "Selected for DS4 speaker playback: " << playbackInfos_[index].name << '\n';
		return true;
	}
	void setDigitalGainPercent(int percent) {
		digitalGainPercent_ = std::clamp(percent, 0, 300);
		std::cout << "Miniaudio digital gain set to " << digitalGainPercent_ << "% (controller voice only).\n";
	}
	int digitalGainPercent() const { return digitalGainPercent_; }
	bool playVoiceOnController(const std::filesystem::path& path, bool normalize) {
		if (controllerDevice_ == nullptr) { std::cout << "Select the DS4 audio playback endpoint first (menu 6).\n"; return false; }
		stopControllerVoice();
		controllerVoicePlaybackStorage_.pcm.clear();
		controllerVoicePlaybackStorage_.cursor = 0;
		controllerVoicePlaybackStorage_.ended = false;
		controllerVoicePlaybackStorage_.tone = false;
		controllerVoicePlaybackStorage_.phase = 0.0;
		int channels = 0, sampleRate = 0;
		short* decoded = nullptr;
		const std::string pathString = path.string();
		const int frames = stb_vorbis_decode_filename(pathString.c_str(), &channels, &sampleRate, &decoded);
		if (frames <= 0 || decoded == nullptr || channels <= 0 || sampleRate <= 0) {
			std::cerr << "Could not decode Hirity voice OGG: " << pathString << '\n';
			if (decoded) std::free(decoded);
			return false;
		}
		const std::size_t sourceFrames = static_cast<std::size_t>(frames);
		auto& playback = controllerVoicePlaybackStorage_;
		std::vector<float> mono(sourceFrames);
		float peak = 0.0f;
		for (std::size_t i = 0; i < sourceFrames; ++i) {
			mono[i] = ds4::audio::downmixFrameToMono(decoded + i * static_cast<std::size_t>(channels), static_cast<std::size_t>(channels));
			peak = std::max(peak, std::abs(mono[i]));
		}
		std::free(decoded);
		if (normalize && peak > 0.0f) {
			const float scale = 0.85f / peak;
			for (auto& sample : mono) sample *= scale;
		}
		const unsigned targetRate = 32000;
		if (sampleRate != static_cast<int>(targetRate)) {
			std::vector<float> resampled(static_cast<std::size_t>(std::ceil(sourceFrames * targetRate / static_cast<double>(sampleRate))));
			for (std::size_t i = 0; i < resampled.size(); ++i) {
				const double pos = i * static_cast<double>(sampleRate) / targetRate;
				const std::size_t a = std::min(static_cast<std::size_t>(pos), sourceFrames - 1);
				const std::size_t b = std::min(a + 1, sourceFrames - 1);
				const float t = static_cast<float>(pos - a);
				resampled[i] = mono[a] * (1 - t) + mono[b] * t;
			}
			mono = std::move(resampled);
		}
		const float gain = static_cast<float>(digitalGainPercent_) / 100.0f;
		playback.pcm.resize(mono.size() * 2);
		for (std::size_t i = 0; i < mono.size(); ++i) {
			const float sample = ds4::audio::applyGainWithSoftLimit(mono[i], gain);
			playback.pcm[2 * i] = sample;
			playback.pcm[2 * i + 1] = sample;
		}
		std::cout << "Playing " << (normalize ? "normalized" : "original-level")
			<< " Hirity voice; mono duplicated to L/R; digital gain=" << digitalGainPercent_
			<< "%; peak limiter ceiling=0.95.\n";
		controllerVoicePlayback_ = &playback;
		return startDevice(playback, controllerDevice_, targetRate, controllerVoice_);
	}
	bool startMainTone() {
		mainTonePlayback_.cursor = 0;
		mainTonePlayback_.ended = false;
		mainTonePlayback_.tone = true;
		return startDevice(mainTonePlayback_, nullptr, 48000, mainTone_);
	}
	void stopControllerVoice() { stopDevice(controllerVoice_); }
	void stopMainTone() { stopDevice(mainTone_); }
	void stopAll() { stopControllerVoice(); stopMainTone(); }
	bool voiceEnded() const { return controllerVoicePlayback_ && controllerVoicePlayback_->ended.load(); }
	void serviceDisconnect(bool connected) {
		if (wasConnected_ && !connected) {
			stopControllerVoice();
			std::cout << "Stopped DS4 audio after USB disconnect. Reconnect, then select its playback endpoint again.\n";
		}
		wasConnected_ = connected;
	}
private:
	bool startDevice(Playback& playback, const ma_device_id* id, unsigned sampleRate, ma_device& device) {
		stopDevice(device);
		auto config = ma_device_config_init(ma_device_type_playback);
		config.playback.pDeviceID = id;
		config.playback.format = ma_format_f32;
		config.playback.channels = 2;
		config.sampleRate = sampleRate;
		config.dataCallback = audioCallback;
		config.pUserData = &playback;
		if (ma_device_init(&context_, &config, &device) != MA_SUCCESS) {
			std::cerr << "Could not initialize playback device at " << sampleRate << " Hz. Check endpoint selection and USB audio availability.\n";
			return false;
		}
		if (ma_device_start(&device) != MA_SUCCESS) { ma_device_uninit(&device); return false; }
		return true;
	}
	static void stopDevice(ma_device& device) {
		if (device.pContext != nullptr) { ma_device_stop(&device); ma_device_uninit(&device); device = {}; }
	}
	ma_context context_{};
	bool initialized_ = false, wasConnected_ = false;
	ma_device_info* playbackInfos_ = nullptr;
	ma_uint32 playbackCount_ = 0;
	const ma_device_id* controllerDevice_ = nullptr;
	ma_device controllerVoice_{}, mainTone_{};
	Playback controllerVoicePlaybackStorage_{};
	Playback mainTonePlayback_{};
	Playback* controllerVoicePlayback_ = nullptr;
	int digitalGainPercent_ = 100;
};

void printInput(const ds4::InputState& state) {
	std::cout << "sticks L(" << int(state.sticks[0]) << ',' << int(state.sticks[1]) << ") R("
		<< int(state.sticks[2]) << ',' << int(state.sticks[3]) << ") triggers L2=" << int(state.triggers[0])
		<< " R2=" << int(state.triggers[1]) << " hat=" << int(state.hat) << " buttons:";
	for (std::size_t i = 0; i < state.buttons.size(); ++i) if (state.buttons[i]) std::cout << ' ' << ButtonNames[i];
	std::cout << '\r' << std::flush;
}

void monitorInput(Controller& controller, AudioProbe& audio) {
	std::cout << "Move every button/stick/trigger. Press any key to return.\n";
	while (!_kbhit()) {
		audio.serviceDisconnect(controller.connected());
		if (controller.connected()) printInput(controller.state());
		else std::cout << "Waiting for USB controller...\r" << std::flush;
		std::this_thread::sleep_for(60ms);
	}
	_getch();
	std::cout << "\n";
}

bool runAudioStress(Controller& controller, AudioProbe& audio, const std::filesystem::path& voicePath) {
	if (!controller.connected()) { std::cout << "Connect the controller first.\n"; return false; }
	if (!audio.playVoiceOnController(voicePath, true)) return false;
	// Retain the playback state pointer for completion queries; AudioProbe owns device timing.
	if (!audio.startMainTone()) { audio.stopControllerVoice(); return false; }
	const auto started = std::chrono::steady_clock::now();
	std::size_t color = 0;
	while (!audio.voiceEnded() && controller.connected() && std::chrono::steady_clock::now() - started < 60s) {
		const auto& rgb = Colors[color++ % Colors.size()];
		controller.setColor(rgb[0], rgb[1], rgb[2]);
		controller.setMotors(100, 0);
		for (int tick = 0; tick < 18 && controller.connected(); ++tick) std::this_thread::sleep_for(10ms);
		controller.setMotors(0, 0);
		controller.setColor(rgb[0], rgb[1], rgb[2]);
		for (int tick = 0; tick < 82 && controller.connected(); ++tick) std::this_thread::sleep_for(10ms);
		audio.serviceDisconnect(controller.connected());
	}
	controller.setMotors(0, 0);
	controller.setColor(0, 0, 0);
	audio.stopAll();
	std::cout << "Stress playback ended. Listen for interruptions from the DS4 speaker and main output.\n";
	return true;
}

std::filesystem::path executablePath() {
	std::array<wchar_t, 32768> buffer{};
	const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
	return length > 0 && length < buffer.size() ? std::filesystem::path(buffer.data()) : std::filesystem::current_path();
}

} // namespace

int main(int argc, char** argv) {
	if (argc > 1 && std::string(argv[1]) == "--self-test") return ds4::runSelfTests() ? 0 : 1;
	std::cout << "DualShock 4 USB diagnostic (Windows only)\n";
	std::cout << "Target VID=0x054C PID=0x09CC. Connect the controller by USB.\n";
	const auto devices = enumerateControllers();
	if (devices.empty()) {
		std::cout << "No matching HID device detected at startup; background detection will keep retrying.\n";
	} else {
		std::wcout << L"Matching HID devices:\n";
		for (std::size_t i = 0; i < devices.size(); ++i)
			std::wcout << L"  [" << i << L"] VID=0x054C PID=0x09CC interface=" << devices[i].interfaceNumber
				<< L" product='" << devices[i].product << L"' path=" << devices[i].path << L'\n';
	}
	std::wstring path = devices.empty() ? L"" : devices.front().path;
	if (devices.size() > 1) {
		std::cout << "Select controller number: ";
		std::size_t index = 0; std::cin >> index; std::cin.ignore(1024, '\n');
		if (index >= devices.size()) { std::cerr << "Invalid selection.\n"; return 2; }
		path = devices[index].path;
	}
	Controller controller(path);
	if (!controller.start()) { std::cerr << "hid_init failed.\n"; return 3; }
	AudioProbe audio;
	if (audio.init()) audio.printDevices(); else std::cerr << "Miniaudio context initialization failed. HID checks remain available.\n";
	std::filesystem::path repo = std::filesystem::current_path();
	// Locate the repository assets relative to this executable, with cwd as a convenient development fallback.
	const auto executableDir = executablePath().parent_path();
	for (auto candidate : {executableDir / "assets", executableDir.parent_path().parent_path().parent_path() / "assets", repo / "assets"})
		if (std::filesystem::exists(candidate / "audio/hirity/story/holahirity.ogg")) { repo = candidate.parent_path(); break; }
	const auto voice = repo / "assets/audio/hirity/story/holahirity.ogg";
	std::cout << "\nVoice sample: " << voice.string() << '\n';
	std::cout << "Audio routing uses the selected playback endpoint; Windows default output is never changed.\n";
	bool running = true;
	while (running) {
		audio.serviceDisconnect(controller.connected());
		std::cout << "\nMenu: 1 input monitor | 2 RGB | 3 stop light | 4 small motor | 5 large motor | 6 enumerate/select audio | 7 enable DS4 speaker | 8 original Hirity voice | 9 normalized Hirity voice | 10 simultaneous/stress RGB+rumble | 11 physical speaker volume 0-100% | 12 digital gain 0-300% | 0 quit\n> ";
		std::string choice;
		if (!std::getline(std::cin, choice)) break;
		if (choice == "1") monitorInput(controller, audio);
		else if (choice == "2") {
			for (std::size_t i = 0; i < ColorNames.size(); ++i) std::cout << i + 1 << ": " << ColorNames[i] << "\n";
			std::cout << "Select color: "; std::string value; std::getline(std::cin, value);
			try { const auto i = std::stoul(value); if (i > 0 && i <= Colors.size()) { const auto& c = Colors[i - 1]; controller.setColor(c[0], c[1], c[2]); } } catch (...) {}
		}
		else if (choice == "3") controller.setColor(0, 0, 0);
		else if (choice == "4" || choice == "5") {
			std::cout << "Intensity 1-255 (0 stops): "; std::string value; std::getline(std::cin, value);
			try { const auto level = static_cast<std::uint8_t>(std::clamp(std::stoi(value), 0, 255)); if (level == 0) controller.setMotors(0, 0); else { controller.setMotors(choice == "4" ? level : 0, choice == "5" ? level : 0); std::this_thread::sleep_for(700ms); controller.setMotors(0, 0); std::cout << "Motors stopped.\n"; } } catch (...) {}
		}
		else if (choice == "6") {
			audio.refresh(); audio.printDevices();
			std::cout << "Select the DS4 headset/speaker playback device index: "; std::string value; std::getline(std::cin, value);
			try { const auto index = std::stoul(value); if (!audio.selectControllerDevice(static_cast<unsigned>(index))) std::cout << "Invalid device index.\n"; } catch (...) {}
		}
		else if (choice == "7") std::cout << (controller.enableSpeakerRouting() ? "Sent feature report E0 00 03.\n" : "Could not send E0 00 03; check USB connection and retry.\n");
		else if (choice == "8" || choice == "9") {
			const bool normalize = choice == "9";
			if (controller.connected() && audio.playVoiceOnController(voice, normalize)) {
				std::cout << "Playing actual Hirity voice on selected DS4 audio output. Press any key to stop.\n";
				while (!audio.voiceEnded() && controller.connected() && !_kbhit()) {
					audio.serviceDisconnect(controller.connected());
					std::this_thread::sleep_for(50ms);
				}
				if (_kbhit()) _getch();
				audio.stopControllerVoice();
				std::cout << "Controller voice playback stopped.\n";
			} else std::cout << "Voice playback did not start. Enable E0 and select the DS4 audio endpoint.\n";
		}
		else if (choice == "10") runAudioStress(controller, audio, voice);
		else if (choice == "11" || choice == "12") {
			std::cout << (choice == "11" ? "Physical speaker volume 0-100%: " : "Miniaudio digital gain 0-300%: ");
			std::string value; std::getline(std::cin, value);
			try {
				const int percent = std::stoi(value);
				if (choice == "11") {
					if (!controller.setSpeakerVolumePercent(percent)) std::cout << "Volume stored locally but HID output could not be sent; it will be applied when USB reconnects.\n";
				} else audio.setDigitalGainPercent(percent);
			} catch (...) { std::cout << "Enter a whole-number percentage.\n"; }
		}
		else if (choice == "0") running = false;
		else std::cout << "Unknown option.\n";
	}
	audio.stopAll();
	controller.setMotors(0, 0);
	controller.setColor(0, 0, 0);
	controller.shutdown();
	std::cout << "Audio stopped, both motors sent zero, lightbar turned off. Goodbye.\n";
	return 0;
}
