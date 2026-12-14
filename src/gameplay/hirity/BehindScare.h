#pragma once
// «No mires detrás de ti»: if this player turns round after hearing it, a visual-only apparition. Shared by desktop
// and Quest; each device keeps its own state. No physics, clock, progress or network effects.
#include <algorithm>
#include <cmath>

namespace game::hiriti
{
	inline constexpr char kBehindLineId[] = "hiro.ambient.18";

	class BehindScare
	{
	public:
		enum class State { Idle, Warning, Armed, Triggered, Recovery, Consumed };
		static constexpr float kTurnDegrees = 140.0f, kWindowSeconds = 8.0f;
		static constexpr float kScareSeconds = 1.0f, kRecoverySeconds = 1.2f;

		struct Input
		{
			bool eligible{};        // in a live run, no menu, cinematic, tutorial or Hirity in hand, focus and tracking
			bool linePlaying{};     // the accepted warning is still sounding
			float yawDegrees{};     // where the player looks (never a cinematic camera)
			float delta{};
		};

		// The narrator accepted and started the line. Ignored while one is pending or after the scare.
		void Warn(float yawDegrees)
		{
			if (state_ != State::Idle || !std::isfinite(yawDegrees)) return;
			state_ = State::Warning;
			reference_ = yawDegrees;
			time_ = 0.0f;
		}

		// True on the single frame the apparition starts.
		bool Update(const Input& input)
		{
			const float step = std::isfinite(input.delta) ? std::clamp(input.delta, 0.0f, 0.1f) : 0.0f;
			switch (state_) {
			case State::Idle:
			case State::Consumed:
				return false;
			case State::Warning:
			case State::Armed: {
				// Cancelled for good: nothing may jump out later, on return from a menu.
				if (!input.eligible) { state_ = State::Idle; return false; }
				if (state_ == State::Warning) {
					if (input.linePlaying) return false;
					state_ = State::Armed;
					time_ = 0.0f;
				}
				else time_ += step;
				const float turned = std::abs(std::remainder(input.yawDegrees - reference_, 360.0f));
				if (turned >= kTurnDegrees) { state_ = State::Triggered; time_ = 0.0f; return true; }
				if (time_ >= kWindowSeconds) state_ = State::Idle;
				return false;
			}
			case State::Triggered:
			case State::Recovery:
				// Interrupted: it already happened.
				if (!input.eligible) { state_ = State::Consumed; return false; }
				time_ += step;
				if (state_ == State::Triggered && time_ >= kScareSeconds) { state_ = State::Recovery; time_ = 0.0f; }
				else if (state_ == State::Recovery && time_ >= kRecoverySeconds) state_ = State::Consumed;
				return false;
			}
			return false;
		}

		State state() const { return state_; }
		bool Visible() const { return state_ == State::Triggered; }
		// Seconds since the apparition started, while visible.
		float Time() const { return Visible() ? time_ : 0.0f; }
		// Vignette, shake and rumble: full while visible, fading during recovery.
		float Intensity() const
		{
			if (state_ == State::Triggered) return std::min(1.0f, 0.4f + time_ * 6.0f);
			return state_ == State::Recovery ? std::max(0.0f, 1.0f - time_ / kRecoverySeconds) : 0.0f;
		}
		void Reset() { state_ = State::Idle; time_ = 0.0f; }

	private:
		State state_{State::Idle};
		float reference_{}, time_{};
	};
}
