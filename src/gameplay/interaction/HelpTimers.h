#pragma once
// Local, presentation-only help for a player who is stuck. No clock, physics or network effects.
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace game::help
{
	// Exit door of the starting classroom (its only door).
	inline constexpr char kClassroomExitDoorId[] = "Puerta_Lab_2";
	inline bool InStartingClassroom(const glm::vec3& feet) { return feet.x < 7.7f && feet.x > -12.0f && feet.y < -7.1f; }

	class ExitHint
	{
	public:
		static constexpr float kDelaySeconds = 45.0f, kRampSeconds = 4.0f;
		// `inside`: in the classroom, phone collected. Opening the exit ends the hint until Reset().
		// Pauses keep the count (active=false).
		float Update(bool inside, bool exitClosed, bool active, float delta)
		{
			found_ = found_ || !exitClosed;
			const float step = std::clamp(delta, 0.0f, 0.25f);
			if (!inside || found_) searched_ = 0.0;
			else if (active) searched_ += step;
			const float target = searched_ >= kDelaySeconds ? 1.0f : 0.0f;
			boost_ += std::clamp(target - boost_, -step / kRampSeconds, step / kRampSeconds);
			return boost_;
		}
		void Reset() { searched_ = 0.0; boost_ = 0.0f; found_ = false; }
	private:
		double searched_{};
		float boost_{};
		bool found_{};
	};

	// Reach of the warm light around a pending piece (game metres) and its slow breathing, shared by both
	// renderers. The shader literals in phong_shdrML.frag and QuestShaderSources.h must match the radius.
	inline constexpr float kPieceLampRadius = 1.1f;
	inline float PiecePulse(float strength, double seconds)
	{
		return strength * (0.82f + 0.18f * static_cast<float>(std::sin(seconds * 3.0)));
	}

	// Hidden puzzle pieces: after a minute of active search without a confirmed find, mark the pending ones.
	class PieceHelp
	{
	public:
		static constexpr double kDelaySeconds = 60.0;
		static constexpr float kFadeSeconds = 2.0f;
		// `eligible`: the search objective is open. `found`: confirmed count shared by all players.
		// `active`: this player can actually search (not paused, unfocused, in a menu or without tracking).
		float Update(bool eligible, int found, bool active, float delta)
		{
			if (!eligible) { Reset(); return 0.0f; }
			if (found != found_) { Reset(); found_ = found; }
			if (!active) return strength_;
			const float step = std::clamp(delta, 0.0f, 0.25f);
			searched_ += step;
			if (searched_ >= kDelaySeconds - 1e-4) strength_ = std::min(1.0f, strength_ + step / kFadeSeconds);
			return strength_;
		}
		void Reset() { searched_ = 0.0; strength_ = 0.0f; found_ = -1; }
	private:
		double searched_{};
		float strength_{};
		int found_{-1};
	};

	// The flower mixture: one hint at a time for a player who lingers at the bench without solving it. None
	// of them gives an amount. The last value announces a solution this player saw happen.
	class ChemistryHelp
	{
	public:
		static constexpr double kStepSeconds = 75.0;
		static constexpr int kSolved = 4;
		static const char* Text(int event)
		{
			return event == 1 ? "Observa la flor del laboratorio" : event == 2 ? "Cuenta cada color de la flor" :
				event == 3 ? "Comprueba la mezcla en el televisor" : event == kSolved ? "Mezcla química correcta" : "";
		}
		// 0 = nothing to announce. `active`: this player can act. A late snapshot already solved says nothing.
		int Update(bool solved, bool nearBench, bool active, float delta)
		{
			if (solved) {
				const bool announce = pending_;
				pending_ = false;
				return announce ? kSolved : 0;
			}
			pending_ = true;
			if (!nearBench || !active || given_ >= 3) return 0;
			waited_ += std::clamp(delta, 0.0f, 0.25f);
			if (waited_ < kStepSeconds) return 0;
			waited_ = 0.0;
			return ++given_;
		}
		void Reset() { waited_ = 0.0; given_ = 0; pending_ = false; }
	private:
		double waited_{};
		int given_{};
		bool pending_{};
	};

	// Flat copy of the piece mesh on its far face, a fixed rim wider than the piece: an outline of its real
	// shape that needs no stencil and is hidden by walls and furniture like anything else.
	inline glm::mat4 OutlineMatrix(const glm::mat4& model, const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& eye)
	{
		constexpr float kRim = 0.035f;
		const glm::vec3 centre = (lo + hi) * 0.5f, size = hi - lo;
		glm::vec3 length(glm::length(glm::vec3(model[0])), glm::length(glm::vec3(model[1])), glm::length(glm::vec3(model[2])));
		length = glm::max(length, glm::vec3(1e-5f));
		const glm::vec3 world = size * length;
		const int thin = world.x <= world.y && world.x <= world.z ? 0 : world.y <= world.z ? 1 : 2;
		glm::vec3 scale(1.0f), pivot = centre;
		for (int axis = 0; axis < 3; ++axis)
			if (axis != thin) scale[axis] = 1.0f + 2.0f * kRim / std::max(world[axis], 0.01f);
		const glm::vec3 localEye = glm::vec3(glm::inverse(model) * glm::vec4(eye, 1.0f));
		scale[thin] = 0.05f;
		pivot[thin] = localEye[thin] >= centre[thin] ? lo[thin] : hi[thin];
		glm::mat4 local(1.0f);
		for (int axis = 0; axis < 3; ++axis) {
			local[axis][axis] = scale[axis];
			local[3][axis] = pivot[axis] * (1.0f - scale[axis]);
		}
		return model * local;
	}
}
