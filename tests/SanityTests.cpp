#include "src/gameplay/sanity/Sanity.h"
#include "src/gameplay/sanity/SanityEffects.h"

#include <cmath>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <limits>
#include <sstream>

namespace
{
	int failures = 0;

	void Check(bool condition, const char* message)
	{
		if (!condition)
		{
			std::cerr << "FAIL: " << message << '\n';
			++failures;
		}
	}

	bool Near(float a, float b, float epsilon = 1.0e-5f)
	{
		return std::abs(a - b) <= epsilon;
	}
}

int main()
{
	sanity::SanitySystem system;
	Check(Near(system.settings.degradationDuration, 900.0f), "default sanity duration is 15 minutes");
	Check(Near(system.Fraction(), 1.0f) && Near(system.Percent(), 100.0f), "starts at full sanity");
	Check(Near(system.TintAlpha(), 0.0f), "no tint at full sanity");
	Check(system.CameraShake().yaw == 0.0f && system.CameraShake().pitch == 0.0f,
		"no camera shake at full sanity");
	const float beforeExposure = system.Fraction();
	for (int i = 0; i < 8; ++i) system.UpdateCoreExposure(0.5f, true);
	Check(system.Exposure() > 0.0f && system.Insanity() > 0.0f,
		"server exposure adds a bounded temporary visual influence at full permanent sanity");
	Check(Near(system.Fraction(), beforeExposure), "temporary exposure does not consume permanent sanity by itself");
	const float exposed = system.Exposure();
	system.UpdateCoreExposure(0.0f, false);
	Check(Near(system.Exposure(), exposed), "paused time does not fade exposure");
	for (int i = 0; i < 8; ++i) system.UpdateCoreExposure(0.5f, false);
	Check(system.Exposure() < 0.05f && Near(system.Fraction(), beforeExposure),
		"exposure fades after leaving while permanent sanity remains unchanged");
	system.Reset();
	Check(Near(system.Exposure(), 0.0f) && Near(system.Insanity(), 0.0f), "reset clears permanent and temporary sanity state");

	system.settings.degradationDuration = 900.0f;
	system.Update(0.5f, 3.0f);
	Check(Near(system.Fraction(), 1.0f - 1.5f / 900.0f), "core multiplier advances base deterioration at three times rate");
	system.Reset();
	for (int i = 0; i < 1200; ++i) system.Update(0.5f, 0.0f);
	Check(Near(system.Fraction(), 1.0f), "zero exposure multiplier freezes permanent sanity");
	system.UpdateCoreExposure(0.5f, true);
	system.Update(0.5f, 8.0f);
	Check(system.Fraction() < 1.0f, "late infection multiplier still consumes sanity inside the core");
	system.Reset();

	for (int i = 0; i < 1200; ++i) system.Update(0.5f);
	Check(Near(system.Fraction(), 1.0f), "ordinary exploration does not consume sanity");
	for (int i = 0; i < 1200; ++i) system.Update(0.5f, 1.0f);
	Check(Near(system.Fraction(), 1.0f / 3.0f), "ten minutes of server exposure retains one third of sanity");
	system.Reset();
	system.settings.degradationDuration = 1.0f;
	system.Update(std::numeric_limits<float>::quiet_NaN());
	system.Update(-1.0f);
	Check(Near(system.Fraction(), 1.0f), "ignores non-positive and NaN deltas");

	system.Update(1.0f, 1.0f);
	Check(Near(system.Fraction(), 0.5f), "caps large frame deltas at half a second");
	Check(Near(system.TintAlpha(), 0.0f), "no fullscreen tint at low sanity");
	const sanity::Shake shake = system.CameraShake();
	Check(std::isfinite(shake.yaw) && std::isfinite(shake.pitch) &&
		std::abs(shake.yaw) <= system.settings.shakeMaxAngle &&
		std::abs(shake.pitch) <= system.settings.shakeMaxAngle,
		"sanity shake remains subtle and bounded");
	Check(system.HeartbeatActive() && system.HeartbeatPulse() > 0.9f, "first beat starts below threshold");
	const float mediumBpm = system.HeartbeatBpm(), mediumVolume = system.HeartbeatVolume();

	system.Update(0.5f, 1.0f);
	Check(Near(system.Fraction(), 0.0f) && Near(system.Percent(), 0.0f), "sanity reaches zero at its duration");
	Check(system.HeartbeatBpm() > mediumBpm && system.HeartbeatBpm() <= 92.0f &&
		system.HeartbeatVolume() > mediumVolume && system.HeartbeatVolume() <= 0.25f,
		"low sanity increases beat rate and volume with caps");
	system.SuspendHeartbeat();
	Check(Near(system.HeartbeatPulse(), 0.0f), "pause stops pulse");
	Check(system.Update(0.01f), "resume starts a fresh double beat");
	Check(!system.Update(0.17f), "second pulse does not trigger a new sound");
	Check(system.HeartbeatPulse() > 0.5f, "second pulse matches the audio");
	Check(!system.Update(0.1f), "no overlapping sound");
	Check(system.Update(0.4f), "next cycle emits one sound at the revised calmer rhythm");
	system.Reset();
	Check(Near(system.Fraction(), 1.0f), "reset restores full sanity");
	Check(!system.HeartbeatActive() && system.HeartbeatVolume() == 0.0f &&
		system.HeartbeatPulse() == 0.0f, "reset silences the beat");
	system.TriggerPuzzleEffect(0.5f, 4.0f);
	Check(Near(system.PuzzleEffect(), 0.0f), "puzzle visual pulse ramps in without a flash");
	system.Update(0.175f, 0.0f);
	Check(system.PuzzleEffect() > 0.0f && system.PuzzleEffect() < 0.5f,
		"puzzle visual pulse rises smoothly during its short attack");
	for (int i = 0; i < 4; ++i) system.Update(0.5f, 0.0f);
	Check(system.PuzzleEffect() > 0.0f && system.PuzzleEffect() < 0.5f,
		"puzzle visual pulse fades smoothly without consuming sanity");
	for (int i = 0; i < 4; ++i) system.Update(0.5f, 0.0f);
	Check(Near(system.PuzzleEffect(), 0.0f), "puzzle visual pulse returns to normal after four seconds");

	system.settings.degradationDuration = 2.0f;
	system.Update(0.5f, 1.0f);
	Check(Near(system.Fraction(), 0.75f), "changing duration immediately recalculates the current sanity");

	system.settings.degradationDuration = 0.0f;
	system.Update(0.5f, 1.0f);
	Check(Near(system.Fraction(), 0.0f), "non-positive durations use the safe minimum");

	sanity::SanityEffects effects;
	effects.Update(0.5f, 0.0f);
	Check(effects.Messages().empty() && effects.Glitches().empty() && effects.RainColumns().empty(),
		"no visual events at full sanity");
	effects.Update(0.5f, 1.0f);
	Check(!effects.Messages().empty() && !effects.Glitches().empty() && !effects.RainColumns().empty(),
		"low sanity generates visual events");
	effects.Reset();
	Check(effects.Messages().empty() && effects.Glitches().empty() && effects.RainColumns().empty(),
		"reset clears visual events");

	std::ifstream shader(std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/shaders/retro_post.frag", std::ios::binary);
	std::ostringstream shaderText; shaderText << shader.rdbuf();
	const std::string source = shaderText.str();
	Check(source.find("uSanityEvent") != std::string::npos && source.find("uSanityExposure") != std::string::npos &&
		source.find("mentalEdge") != std::string::npos && source.find("mentalShade") != std::string::npos,
		"desktop postprocess contains bounded exposure and event-only sanity effects");
	Check(source.find("fisheye") == std::string::npos && source.find("gl_FragDepth") == std::string::npos,
		"sanity postprocess does not warp geometry or projection");

	return failures == 0 ? 0 : 1;
}
