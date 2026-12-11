#pragma once

// Chooses the Windows playback endpoint that reaches the DualShock 4 speaker, without touching the default device.
// A DS4Windows build that streams audio over Bluetooth exposes a virtual endpoint ("DS4Windows Controller N Audio",
// possibly followed by the emulated model in parentheses). A pad wired over USB exposes "Wireless Controller".
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace ds4::audio {

enum class EndpointKind { None, DS4WindowsVirtual, WiredController };

struct EndpointChoice {
	int index = -1;
	EndpointKind kind = EndpointKind::None;
};

inline std::string LowerCopy(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

inline EndpointChoice ChooseEndpoint(const std::vector<std::string>& playbackNames) {
	EndpointChoice wired;
	for (int i = 0; i < static_cast<int>(playbackNames.size()); ++i) {
		const std::string name = LowerCopy(playbackNames[i]);
		if (name.find("microphone") != std::string::npos || name.find("micro") != std::string::npos) continue;
		if (name.find("ds4windows controller") != std::string::npos && name.find("audio") != std::string::npos)
			return {i, EndpointKind::DS4WindowsVirtual};
		if (wired.index < 0 && (name.find("wireless controller") != std::string::npos ||
			name.find("dualshock") != std::string::npos))
			wired = {i, EndpointKind::WiredController};
	}
	return wired;
}

} // namespace ds4::audio
