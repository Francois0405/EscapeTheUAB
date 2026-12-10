#include "protocol.h"
#include "audio_math.h"

#include <cmath>
#include <iostream>

int main() {
	if (!ds4::runSelfTests()) return 1;
	const std::int16_t stereo[] = {32767, -32768};
	const float mono = ds4::audio::downmixFrameToMono(stereo, 2);
	if (std::abs(mono) > 0.0001f) { std::cerr << "FAIL: stereo downmix must preserve both channels\n"; return 1; }
	const float limited = ds4::audio::applyGainWithSoftLimit(0.9f, 3.0f);
	if (!std::isfinite(limited) || std::abs(limited) > 0.95f) { std::cerr << "FAIL: digital gain limiter must prevent clipping\n"; return 1; }
	std::cout << "Audio downmix/limiter self-tests passed.\n";
	return 0;
}
