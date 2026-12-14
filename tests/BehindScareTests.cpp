#include "src/gameplay/hirity/BehindScare.h"

#include <cstdio>

namespace
{
	using game::hiriti::BehindScare;
	int failures = 0;
	void Check(bool ok, const char* name)
	{
		if (!ok) { std::printf("FAIL: %s\n", name); ++failures; }
	}
	bool Run(BehindScare& scare, float seconds, float yaw, bool playing = false, bool eligible = true)
	{
		bool fired = false;
		for (float t = 0.0f; t < seconds; t += 0.05f) fired |= scare.Update({eligible, playing, yaw, 0.05f});
		return fired;
	}
}

int main()
{
	using State = BehindScare::State;
	{
		BehindScare scare;
		Check(!Run(scare, 2.0f, 180.0f), "no warning, no scare");
		scare.Warn(0.0f);
		Check(!Run(scare, 1.0f, 100.0f) && scare.state() == State::Armed, "insufficient turn");
		for (int i = 0; i < 20; ++i) Run(scare, 0.1f, i % 2 ? 60.0f : -60.0f);
		Check(scare.state() == State::Armed, "looking left and right never accumulates");
		Check(Run(scare, 0.1f, -150.0f), "valid turn");
		Check(scare.Visible() && scare.Intensity() > 0.0f, "visible");
		Run(scare, 1.1f, -150.0f);
		Check(scare.state() == State::Recovery, "recovers");
		Run(scare, 1.4f, -150.0f);
		Check(scare.state() == State::Consumed && scare.Intensity() == 0.0f, "effects restored");
		scare.Warn(0.0f);
		Check(!Run(scare, 1.0f, 180.0f), "once per run");
		scare.Reset();
		scare.Warn(0.0f);
		Check(Run(scare, 0.2f, 180.0f), "a new run can have it again");
	}
	{
		BehindScare scare;
		scare.Warn(170.0f);
		Check(!Run(scare, 1.0f, -160.0f), "crossing 180 is a small turn");
		Check(Run(scare, 0.1f, 20.0f), "a snap turn past the threshold");
	}
	{
		BehindScare scare;
		scare.Warn(0.0f);
		Check(!Run(scare, 3.0f, 180.0f, true) && scare.state() == State::Warning, "the line is never cut");
		Check(Run(scare, 0.1f, 180.0f), "turning during the line counts when it ends");
	}
	{
		BehindScare scare;
		scare.Warn(0.0f);
		Check(!Run(scare, 8.5f, 0.0f) && scare.state() == State::Idle, "expires quietly");
		Check(!Run(scare, 1.0f, 180.0f), "nothing late after expiry");
	}
	{
		BehindScare scare;
		scare.Warn(0.0f);
		Run(scare, 1.0f, 0.0f);
		Run(scare, 0.1f, 0.0f, false, false);
		Check(!Run(scare, 1.0f, 180.0f), "menu or cinematic cancels with no late scare");
		scare.Warn(0.0f);
		Check(Run(scare, 0.1f, 180.0f), "a cancelled warning does not use up the scare");
		Run(scare, 0.1f, 180.0f, false, false);
		Check(scare.state() == State::Consumed && scare.Intensity() == 0.0f, "interrupting the apparition restores at once");
		BehindScare other;
		Check(!Run(other, 1.0f, 180.0f), "players are independent and late joiners get nothing");
	}
	if (failures) return 1;
	std::puts("BehindScare: OK");
	return 0;
}
