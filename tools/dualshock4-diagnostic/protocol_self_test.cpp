#include "src/platform/dualshock4/DualShock4Protocol.h"
#include "src/platform/dualshock4/DualShock4AudioProcessing.h"

#include <cmath>
#include <iostream>

int main() {
	if (!ds4::runSelfTests()) return 1;
	const std::int16_t stereo[] = {32767, -32768};
	const float mono = ds4::audio::downmixFrameToMono(stereo, 2);
	if (std::abs(mono) > 0.0001f) { std::cerr << "FAIL: stereo downmix must preserve both channels\n"; return 1; }
	const float stereoFloat[] = {0.6f, -0.2f};
	if (std::abs(ds4::audio::downmixFrameToMono(stereoFloat, 2) - 0.2f) > 0.0001f) {
		std::cerr << "FAIL: decoded float stereo downmix\n"; return 1;
	}
	const float limited = ds4::audio::applyGainWithSoftLimit(0.9f, 3.0f);
	if (!std::isfinite(limited) || std::abs(limited) > 0.95f) { std::cerr << "FAIL: digital gain limiter must prevent clipping\n"; return 1; }
	std::cout << "Audio downmix/limiter self-tests passed.\n";
	return 0;
}
