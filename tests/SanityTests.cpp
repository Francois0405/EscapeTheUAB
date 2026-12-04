#include "src/gameplay/sanity/Sanity.h"
#include "src/gameplay/sanity/SanityEffects.h"

#include <cmath>
#include <iostream>
#include <limits>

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
	Check(Near(system.settings.degradationDuration, 900.0f), "default sanity duration is 900 seconds");
	Check(Near(system.Fraction(), 1.0f) && Near(system.Percent(), 100.0f), "starts at full sanity");
	Check(Near(system.TintAlpha(), 0.0f), "no tint at full sanity");
	Check(system.CameraShake().yaw == 0.0f && system.CameraShake().pitch == 0.0f,
		"no camera shake at full sanity");

	system.settings.degradationDuration = 1.0f;
	system.Update(std::numeric_limits<float>::quiet_NaN());
	system.Update(-1.0f);
	Check(Near(system.Fraction(), 1.0f), "ignores non-positive and NaN deltas");

	system.Update(1.0f);
	Check(Near(system.Fraction(), 0.5f), "caps large frame deltas at half a second");
	Check(system.TintAlpha() > 0.0f, "tint increases as sanity falls");
	const sanity::Shake shake = system.CameraShake();
	Check(std::abs(shake.yaw) <= system.settings.shakeMaxAngle &&
		std::abs(shake.pitch) <= system.settings.shakeMaxAngle,
		"camera shake stays within its configured maximum");

	system.Update(0.5f);
	Check(Near(system.Fraction(), 0.0f) && Near(system.Percent(), 0.0f), "sanity reaches zero at its duration");
	system.Reset();
	Check(Near(system.Fraction(), 1.0f), "reset restores full sanity");

	system.settings.degradationDuration = 2.0f;
	system.Update(0.5f);
	Check(Near(system.Fraction(), 0.75f), "changing duration immediately recalculates the current sanity");

	system.settings.degradationDuration = 0.0f;
	system.Update(0.5f);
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

	return failures == 0 ? 0 : 1;
}
