#include "src/app/input/GamepadInput.h"

#include <cassert>
#include <cmath>

int main() {
	const auto settings = app::input::ParseSettings(
		"moveDeadzone=0.31\nlookDeadzone=nan\ncameraSensitivity=8\n"
		"speakerVolumePercent=125\nvoiceGain=inf\nvoiceMode=2\n");
	assert(std::abs(settings.moveDeadzone - 0.31f) < 0.001f);
	assert(std::abs(settings.lookDeadzone - 0.18f) < 0.001f);
	assert(settings.cameraSensitivity == 4.0f);
	assert(settings.speakerVolumePercent == 100);
	assert(settings.voiceGain == 1.0f);
	assert(settings.voiceMode == 2);
	const auto roundTrip = app::input::ParseSettings(app::input::SerializeSettings(settings));
	assert(roundTrip.moveDeadzone == settings.moveDeadzone && roundTrip.lookDeadzone == settings.lookDeadzone);
	assert(roundTrip.cameraSensitivity == settings.cameraSensitivity && roundTrip.voiceGain == settings.voiceGain);
	return 0;
}
