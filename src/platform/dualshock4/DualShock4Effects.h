#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ds4::effects {

enum class Kind { Off, Explore, Hirity, Warning, Interference, LowSanity, PuzzleComplete, ServerLoad, PhoneNotice, Horror };

struct Request {
	bool connected = false;
	bool paused = false;
	bool hiritySpeaking = false;
	bool warning = false;
	bool interference = false;
	bool lowSanity = false;
	bool puzzleCompleted = false; // edge/event pulse
	bool phoneNotice = false;     // level: the "phone picked up, press Triangle for the flashlight" notice is on screen
	float heartbeat = 0.0f;
	float voiceIntensity = 0.65f;
	float serverLoad = 0.0f;
	float horrorRumble = 0.0f;    // 0..1 level while the Hirity horror sequence is active (progressive rumble)
	bool horrorLightbar = false;  // temporary purple light bar during the sequence
};

struct Output {
	Kind kind = Kind::Off;
	std::uint8_t red = 0, green = 0, blue = 0;
	std::uint8_t smallMotor = 0, largeMotor = 0;
};

class Controller {
public:
	Output Update(const Request& request, float deltaSeconds) {
		const float dt = std::clamp(std::isfinite(deltaSeconds) ? deltaSeconds : 0.0f, 0.0f, 0.1f);
		time_ += dt;
		if (request.puzzleCompleted && !puzzleWasCompleted_) puzzlePulse_ = 0.9f;
		puzzleWasCompleted_ = request.puzzleCompleted;
		puzzlePulse_ = std::max(0.0f, puzzlePulse_ - dt);
		if (request.phoneNotice && !phoneWasShown_) phonePulse_ = kPhonePulseSeconds;
		phoneWasShown_ = request.phoneNotice;
		phonePulse_ = std::max(0.0f, phonePulse_ - dt);
		Output out;
		if (!request.connected || request.paused) return out;
		if (request.horrorRumble > 0.0f || request.horrorLightbar) {
			// Level driven by the sequence: nothing is stored here, so the previous effects return as soon as it ends.
			out.kind = Kind::Horror;
			const float level = std::clamp(request.horrorRumble, 0.0f, 1.0f);
			const float wave = 0.5f + 0.5f * std::sin(time_ * 11.0f);
			out.smallMotor = static_cast<std::uint8_t>(std::clamp(210.0f * level * (0.55f + 0.45f * wave), 0.0f, 210.0f));
			out.largeMotor = static_cast<std::uint8_t>(std::clamp(150.0f * level, 0.0f, 150.0f));
			if (request.horrorLightbar) { out.red = static_cast<std::uint8_t>(95.0f + 35.0f * wave); out.green = 0; out.blue = 190; }
			return out;
		}
		if (puzzlePulse_ > 0.0f) {
			out.kind = Kind::PuzzleComplete;
			out.red = 3; out.green = 150; out.blue = 18;
			if (puzzlePulse_ > 0.72f) out.smallMotor = 90;
			return out;
		}
		if (phonePulse_ > 0.0f) {
			// A short warm-white double pulse (like a phone buzzing). When it ends the next frame falls back to the
			// state below, so the previous colour and effects come back without storing anything.
			out.kind = Kind::PhoneNotice;
			const float elapsed = kPhonePulseSeconds - phonePulse_;
			const bool buzz = elapsed < 0.22f || (elapsed >= 0.38f && elapsed < 0.60f);
			const float glow = buzz ? 1.0f : 0.35f;
			out.red = static_cast<std::uint8_t>(235.0f * glow);
			out.green = static_cast<std::uint8_t>(225.0f * glow);
			out.blue = static_cast<std::uint8_t>(190.0f * glow);
			if (buzz) out.smallMotor = 140;
			return out;
		}
		if (request.lowSanity) {
			out.kind = Kind::LowSanity;
			const float pulse = 0.25f + 0.75f * std::clamp(request.heartbeat, 0.0f, 1.0f);
			out.red = static_cast<std::uint8_t>(70.0f + 175.0f * pulse);
			out.smallMotor = static_cast<std::uint8_t>(190.0f * std::clamp(request.heartbeat, 0.0f, 1.0f));
			out.largeMotor = static_cast<std::uint8_t>(125.0f * std::clamp(request.heartbeat, 0.0f, 1.0f));
			return out;
		}
		if (request.hiritySpeaking) {
			out.kind = Kind::Hirity;
			const float wave = 0.5f + 0.5f * std::sin(time_ * 8.0f);
			const float level = std::clamp(request.voiceIntensity, 0.0f, 1.0f) * (0.45f + 0.55f * wave);
			out.blue = static_cast<std::uint8_t>(80.0f + 175.0f * level);
			out.red = static_cast<std::uint8_t>(3.0f * level);
			return out;
		}
		if (request.interference) {
			out.kind = Kind::Interference; out.red = 115; out.blue = 210; return out;
		}
		if (request.warning) {
			out.kind = Kind::Warning; out.red = 225; out.green = 72; return out;
		}
		if (request.serverLoad > 0.0f) {
			out.kind = Kind::ServerLoad;
			const float level = std::clamp(request.serverLoad, 0.0f, 1.0f);
			const float pulse = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(time_ * 5.2f));
			out.smallMotor = static_cast<std::uint8_t>(std::clamp(72.0f * level * pulse, 0.0f, 52.0f));
			out.largeMotor = static_cast<std::uint8_t>(std::clamp(34.0f * level * pulse, 0.0f, 24.0f));
			out.red = 72; out.green = 46; out.blue = 8;
			return out;
		}
		out.kind = Kind::Explore; out.red = 22; out.green = 24; out.blue = 27;
		return out;
	}

private:
	static constexpr float kPhonePulseSeconds = 0.9f;
	float time_ = 0.0f;
	float phonePulse_ = 0.0f;
	bool phoneWasShown_ = false;
	float puzzlePulse_ = 0.0f;
	bool puzzleWasCompleted_ = false;
};

} // namespace ds4::effects
