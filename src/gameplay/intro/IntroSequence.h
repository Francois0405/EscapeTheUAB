#pragma once

// Portable camera track and state machine. Camera animation is presentation;
// only a confirmed phone pickup can unlock the classroom gameplay.
#include <algorithm>
#include <array>
#include <cmath>

namespace game::intro
{
	enum class Phase { NotStarted, Cinematic, AwaitPhone, StandUp, Complete };

	// A joining player gets the opening only while the host has not advanced the
	// authoritative run clock. Initial players can complete the existing intro locally.
	inline bool ShouldPresentForSession(bool isClient, bool hasAuthoritySnapshot, double authoritativeElapsed)
	{
		return !isClient || !hasAuthoritySnapshot || !std::isfinite(authoritativeElapsed) || authoritativeElapsed <= 0.0;
	}

	struct GazePose { float yaw = 0.0f; float pitch = 0.0f; };

	inline float SmoothStep(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	inline GazePose BlendGaze(GazePose a, GazePose b, float t)
	{
		constexpr float TwoPi = 6.28318530718f;
		const float blend = SmoothStep(t);
		return { a.yaw + std::remainder(b.yaw - a.yaw, TwoPi) * blend,
			a.pitch + (b.pitch - a.pitch) * blend };
	}

	struct CameraTrack
	{
		static constexpr float Duration = 5.0f;
		GazePose phone, forward, left, hirity;

		GazePose Sample(float seconds) const
		{
			struct Key { float time; GazePose pose; };
			const std::array<Key, 7> keys{{
				{ 0.0f, phone }, { 0.35f, phone }, { 1.55f, forward },
				{ 1.95f, forward }, { 2.85f, left }, { 3.20f, left }, { 4.65f, hirity }
			}};
			if (!std::isfinite(seconds) || seconds <= 0.0f) return phone;
			for (std::size_t i = 1; i < keys.size(); ++i)
				if (seconds < keys[i].time)
					return BlendGaze(keys[i - 1].pose, keys[i].pose,
						(seconds - keys[i - 1].time) / (keys[i].time - keys[i - 1].time));
			return hirity;
		}
	};

	// "Turn on the flashlight" notification of the player's own phone. Shown from the first pickup until the
	// flashlight is switched on; once satisfied it never returns in that game. Local to each player.
	class FlashlightHint
	{
	public:
		static constexpr float FadeIn = 0.25f, FadeOut = 0.6f, RaiseTime = 0.5f, LowerTime = 0.25f;

		void Reset() { state = State::Idle; alpha = 0.0f; lift = 0.0f; }
		void PhonePickedUp(bool flashlightOn)
		{
			if (state == State::Idle) state = flashlightOn ? State::Done : State::Waiting;
		}
		void Update(float seconds, bool flashlightOn)
		{
			if (state == State::Waiting && flashlightOn) state = State::Done;
			if (!std::isfinite(seconds) || seconds <= 0.0f) return;
			const float dt = (std::min)(seconds, 0.25f);
			if (state == State::Waiting) alpha = (std::min)(1.0f, alpha + dt / FadeIn);
			else alpha = (std::max)(0.0f, alpha - dt / FadeOut);
			// The phone comes up while there is something to read and is back down quickly once the beam is on.
			if (state == State::Waiting) lift = (std::min)(1.0f, lift + dt / RaiseTime);
			else lift = (std::max)(0.0f, lift - dt / LowerTime);
		}
		bool Pending() const { return state == State::Waiting; }
		float Alpha() const { return alpha; }
		float Lift() const { return lift * lift * (3.0f - 2.0f * lift); }   // 0 = usual place in the hand

	private:
		enum class State { Idle, Waiting, Done };
		State state = State::Idle;
		float alpha = 0.0f;
		float lift = 0.0f;
	};

	class Sequence
	{
	public:
		void Reset() { phase = Phase::NotStarted; elapsed = 0.0f; collected = false; notice = 0.0f; }

		bool Begin(bool enabled)
		{
			if (phase != Phase::NotStarted) return false;
			phase = enabled ? Phase::Cinematic : Phase::Complete;
			return enabled;
		}

		Phase Current() const { return phase; }
		bool Active() const
		{
			return phase == Phase::Cinematic || phase == Phase::AwaitPhone || phase == Phase::StandUp;
		}
		bool PhoneOnDesk() const { return phase == Phase::Cinematic || phase == Phase::AwaitPhone; }
		bool ForceSeated() const { return PhoneOnDesk(); }
		bool CameraControlled() const { return phase == Phase::Cinematic; }
		bool PhoneCollected() const { return collected; }
		bool CompletionNotice() const { return notice > 0.0f; }
		float CinematicTime() const { return phase == Phase::Cinematic ? elapsed : CameraTrack::Duration; }

		// True exactly once at the cinematic-to-interactive transition.
		// Neither elapsed time nor skipping the cinematic collects the phone.
		bool Advance(float seconds, bool running, bool standing)
		{
			if (!running || !std::isfinite(seconds) || seconds <= 0.0f) return false;
			const float dt = (std::min)(seconds, 0.25f);
			notice = (std::max)(0.0f, notice - dt);
			if (phase == Phase::Cinematic)
			{
				elapsed += dt;
				if (elapsed >= CameraTrack::Duration) return SkipCinematic();
			}
			else if (phase == Phase::StandUp)
			{
				elapsed += dt;
				// Once the phone has been collected, do not imprison the player
				// if Bullet refuses to stand under furniture.
				if (standing || elapsed >= StandTimeout) Finish();
			}
			return false;
		}

		bool CollectPhone(bool confirmedHit)
		{
			if (phase != Phase::AwaitPhone || !confirmedHit) return false;
			collected = true;
			phase = Phase::StandUp;
			elapsed = 0.0f;
			notice = 4.0f;
			return true;
		}

		bool SkipCinematic()
		{
			if (!CameraControlled()) return false;
			phase = Phase::AwaitPhone;
			elapsed = 0.0f;
			return true;
		}

		// Unsupported/debug modes only. The normal gameplay sequence must
		// never reach Complete through this method before CollectPhone.
		void BypassUnsupportedMode() { phase = Phase::Complete; elapsed = 0.0f; }

	private:
		void Finish() { phase = Phase::Complete; elapsed = 0.0f; }
		static constexpr float StandTimeout = 1.25f;
		Phase phase = Phase::NotStarted;
		float elapsed = 0.0f;
		bool collected = false;
		float notice = 0.0f;
	};
}
