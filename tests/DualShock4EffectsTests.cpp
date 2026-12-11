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
	return 0;
}
