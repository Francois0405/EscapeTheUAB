#include "src/gameplay/intro/IntroSequence.h"
#include <iostream>
#include <limits>

using game::intro::Phase;
using game::intro::Sequence;
using game::intro::CameraTrack;

int main()
{
	int failures = 0;
	auto check = [&](bool ok, const char* message) {
		if (!ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
	};
	check(game::intro::ShouldPresentForSession(false, false, 0.0), "host and offline players can present the intro");
	check(game::intro::ShouldPresentForSession(true, false, 0.0), "client without an authority snapshot can present the intro");
	check(game::intro::ShouldPresentForSession(true, true, 0.0), "client can join during the opening at elapsed zero");
	check(!game::intro::ShouldPresentForSession(true, true, 0.01), "late client skips the opening after the host has started");
	check(!game::intro::ShouldPresentForSession(true, true, 600.0), "late client skips the opening at any progressed time");
	auto near = [](float a, float b) { return std::abs(a - b) < 0.0001f; };
	const CameraTrack track{ { 0.2f, -0.5f }, { 0.0f, 0.0f }, { 0.7f, 0.0f }, { -1.5f, -0.1f } };
	check(near(track.Sample(0).pitch, -0.5f), "starts looking down");
	check(near(track.Sample(1.55f).pitch, 0), "raises head");
	check(near(track.Sample(2.85f).yaw, 0.7f), "looks left before right");
	check(near(track.Sample(4.65f).yaw, -1.5f), "ends looking at Hirity");
	check(near(track.Sample(CameraTrack::Duration).yaw, -1.5f), "holds last pose");
	check(near(track.Sample(0.35f).pitch, track.Sample(0.350001f).pitch), "no discontinuity at key");
	check(near(std::abs(game::intro::BlendGaze({ 3.1f, 0 }, { -3.1f, 0 }, .5f).yaw), 3.14159265f),
		"yaw crosses wrap by shortest rotation");

	Sequence intro;
	check(!intro.Active() && !intro.PhoneOnDesk(), "not started does not constrain gameplay");
	check(intro.Begin(true) && intro.Active() && intro.ForceSeated() && intro.CameraControlled(), "begin seated with one phone");
	check(!intro.Begin(true) && !intro.CollectPhone(true), "cannot restart or collect during animation");
	intro.Advance(10.0f, false, false);
	intro.Advance(std::numeric_limits<float>::quiet_NaN(), true, false);
	intro.Advance(-1.0f, true, false);
	check(intro.CinematicTime() == 0.0f, "pause and invalid delta do not advance");
	int edges = 0;
	for (int i = 0; i < 24; ++i) edges += intro.Advance(0.25f, true, false);
	check(edges == 1 && intro.Current() == Phase::AwaitPhone, "dialogue edge emitted once");
	check(intro.Active() && !intro.CameraControlled() && intro.ForceSeated(), "manual view but movement locked");
	for (int i = 0; i < 400; ++i) intro.Advance(0.25f, true, true);
	check(intro.Current() == Phase::AwaitPhone && !intro.PhoneCollected(), "waiting never unlocks movement");
	check(!intro.SkipCinematic() && !intro.CollectPhone(false) && intro.PhoneOnDesk(), "skip or miss cannot collect");
	check(intro.CollectPhone(true) && intro.PhoneCollected() && intro.CompletionNotice() &&
		!intro.PhoneOnDesk() && !intro.ForceSeated(), "confirmed pickup begins standing and records objective");
	check(!intro.CollectPhone(true), "no duplicate pickup");
	intro.Advance(0.25f, false, true);
	check(intro.Active(), "pause preserves standing phase");
	intro.Advance(0.1f, true, true);
	check(!intro.Active() && intro.Current() == Phase::Complete, "standing releases movement");
	check(!intro.Begin(true), "return from menu cannot restart intro accidentally");
	for (int i = 0; i < 16; ++i) intro.Advance(0.25f, true, true);
	check(!intro.CompletionNotice() && intro.PhoneCollected(), "notice expires, objective remains completed");
	intro.Reset();
	check(intro.Begin(true) && intro.SkipCinematic(), "skip cinematic works");
	check(intro.Active() && intro.PhoneOnDesk() && !intro.CameraControlled() && !intro.PhoneCollected(),
		"cinematic skip does not skip pickup");
	check(intro.CollectPhone(true), "pickup still required after skip");
	for (int i = 0; i < 5; ++i) intro.Advance(0.25f, true, false);
	check(!intro.Active() && intro.PhoneCollected(), "blocked stand up cannot softlock after pickup");
	intro.Reset();
	check(!intro.Begin(false) && intro.Current() == Phase::Complete, "unsupported mode bypasses opening");
	intro.Reset();
	intro.Begin(true);
	intro.BypassUnsupportedMode();
	check(!intro.Active() && !intro.PhoneOnDesk() && !intro.PhoneCollected(), "unsupported mode releases constraints without claiming pickup");
	// Flashlight notification of the phone.
	game::intro::FlashlightHint hint;
	hint.Update(0.25f, false);
	check(!hint.Pending() && hint.Alpha() == 0.0f, "no notification before the pickup");
	hint.PhonePickedUp(false);
	for (int i = 0; i < 400; ++i) hint.Update(0.25f, false);
	check(hint.Pending() && hint.Alpha() == 1.0f, "notification stays until the flashlight is on");
	check(hint.Lift() == 1.0f, "the phone is raised while the notification waits");
	hint.Update(0.1f, true);
	check(!hint.Pending() && hint.Alpha() > 0.0f && hint.Alpha() < 1.0f, "fades out once the flashlight is on");
	for (int i = 0; i < 8; ++i) hint.Update(0.1f, false);
	check(hint.Lift() == 0.0f, "the phone goes back down");
	hint.PhonePickedUp(false);
	hint.Update(0.25f, false);
	check(!hint.Pending() && hint.Alpha() == 0.0f, "switching the flashlight off does not bring it back");
	hint.Reset();
	hint.PhonePickedUp(true);
	hint.Update(0.25f, false);
	check(!hint.Pending() && hint.Alpha() == 0.0f, "not shown when the flashlight was already on");
	hint.Reset();
	hint.PhonePickedUp(false);
	hint.Update(0.25f, false);
	check(hint.Pending() && hint.Alpha() == 1.0f, "a new game shows it again");
	return failures ? 1 : 0;
}
