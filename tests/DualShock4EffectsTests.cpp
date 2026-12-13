#include "src/platform/dualshock4/DualShock4Effects.h"

#include <cassert>

int main() {
	ds4::effects::Controller controller;
	ds4::effects::Request request;
	request.connected = true;
	assert(controller.Update(request, 1.0f / 60.0f).kind == ds4::effects::Kind::Explore);
	request.hiritySpeaking = true;
	const auto voice = controller.Update(request, 1.0f / 60.0f);
	assert(voice.kind == ds4::effects::Kind::Hirity && voice.blue > 0);
	request.interference = true;
	assert(controller.Update(request, 1.0f / 60.0f).kind == ds4::effects::Kind::Hirity);
	request.hiritySpeaking = false;
	assert(controller.Update(request, 1.0f / 60.0f).kind == ds4::effects::Kind::Interference);
	request.lowSanity = true;
	assert(controller.Update(request, 1.0f / 60.0f).kind == ds4::effects::Kind::LowSanity);
	request.puzzleCompleted = true;
	const auto solved = controller.Update(request, 1.0f / 60.0f);
	assert(solved.kind == ds4::effects::Kind::PuzzleComplete && solved.green > solved.red && solved.smallMotor > 0);
	request.puzzleCompleted = false;
	request.lowSanity = false;
	request.interference = false;
	for (int i = 0; i < 90; ++i) controller.Update(request, 1.0f / 60.0f);
	{
		// Phone notice: one pulse per appearance, then the previous light comes back by itself.
		const auto before = controller.Update(request, 1.0f / 60.0f);
		request.phoneNotice = true;
		const auto buzz = controller.Update(request, 1.0f / 60.0f);
		assert(buzz.kind == ds4::effects::Kind::PhoneNotice && buzz.smallMotor > 0 && buzz.red > 150 && buzz.green > 150);
		bool silent = false;
		for (int i = 0; i < 60; ++i) {
			const auto step = controller.Update(request, 1.0f / 60.0f);
			if (step.kind == ds4::effects::Kind::PhoneNotice && step.smallMotor == 0) silent = true;
		}
		assert(silent);   // it pauses between the two buzzes
		const auto after = controller.Update(request, 1.0f / 60.0f);
		assert(after.kind == before.kind && after.red == before.red && after.green == before.green && after.blue == before.blue);
		assert(after.smallMotor == 0 && after.largeMotor == 0);   // the notice staying on screen never re-triggers
		request.phoneNotice = false;
		controller.Update(request, 1.0f / 60.0f);
		request.phoneNotice = true;
		assert(controller.Update(request, 1.0f / 60.0f).kind == ds4::effects::Kind::PhoneNotice);
		request.phoneNotice = false;
		for (int i = 0; i < 70; ++i) controller.Update(request, 1.0f / 60.0f);
	}
	request.paused = true;
	const auto paused = controller.Update(request, 1.0f / 60.0f);
	assert(paused.smallMotor == 0 && paused.largeMotor == 0 && paused.red == 0 && paused.green == 0 && paused.blue == 0);
	request.paused = false;
	request.connected = false;
	const auto removed = controller.Update(request, 1.0f / 60.0f);
	assert(removed.smallMotor == 0 && removed.largeMotor == 0);
	request.connected = true;
	request.paused = false;
	request.puzzleCompleted = false;
	request.warning = false;
	request.lowSanity = false;
	request.interference = false;
	request.hiritySpeaking = false;
	for (int i = 0; i < 60; ++i) controller.Update(request, 1.0f / 60.0f);
	request.serverLoad = 1.0f;
	const auto server = controller.Update(request, 1.0f / 60.0f);
	assert(server.kind == ds4::effects::Kind::ServerLoad && server.smallMotor <= 52 && server.largeMotor <= 24);
	request.warning = true;
	const auto warning = controller.Update(request, 1.0f / 60.0f);
	assert(warning.kind == ds4::effects::Kind::Warning && warning.smallMotor == 0);
	// Hirity horror sequence: progressive rumble and a purple bar that take priority, then the previous effect returns.
	request.horrorLightbar = true; request.horrorRumble = 0.2f;
	const auto early = controller.Update(request, 1.0f / 60.0f);
	request.horrorRumble = 1.0f;
	const auto late = controller.Update(request, 1.0f / 60.0f);
	assert(early.kind == ds4::effects::Kind::Horror && late.kind == ds4::effects::Kind::Horror);
	assert(late.largeMotor > early.largeMotor && late.blue > late.green && late.red > 0 && late.green == 0);
	request.paused = true;
	const auto horrorPaused = controller.Update(request, 1.0f / 60.0f);
	assert(horrorPaused.smallMotor == 0 && horrorPaused.largeMotor == 0 && horrorPaused.blue == 0);
	request.paused = false; request.horrorRumble = 0.0f; request.horrorLightbar = false;
	assert(controller.Update(request, 1.0f / 60.0f).kind == ds4::effects::Kind::Warning);
	return 0;
}
