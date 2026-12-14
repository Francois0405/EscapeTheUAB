#pragma once
// Mission plaques: a short presentation of real objective transitions. It owns no progress.
#include "src/gameplay/interaction/DesktopObjectives.h"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>

namespace game::plaques
{
	enum class Kind { NewMission, Completed, Note, Hint };
	struct Plaque { Kind kind{Kind::NewMission}; std::string text; bool major{}; };
	inline const char* Header(Kind kind)
	{
		return kind == Kind::NewMission ? "NUEVA MISIÓN" : kind == Kind::Completed ? "MISIÓN COMPLETADA" :
			kind == Kind::Hint ? "PISTA" : "NOTA ENCONTRADA";
	}

	// The objective label without its key hint or running counter.
	inline std::string Title(const char* label)
	{
		std::string text = label ? label : "";
		for (const char open : {'[', '('}) {
			const auto at = text.find(std::string(" ") + open);
			if (at != std::string::npos) text.erase(at);
		}
		return text;
	}

	struct View
	{
		const Plaque* plaque{};
		float alpha{};   // 0..1 fade
		float slide{};   // 1 hidden above, 0 in place
		bool started{};  // true on the first frame of this plaque: play its sound once
	};

	class Queue
	{
	public:
		static constexpr double kEnter = 0.35, kHold = 3.2, kExit = 0.45;
		static constexpr std::size_t kCapacity = 6;

		// A first or late snapshot never replays what was already completed. Pauses (disabled) keep everything.
		void Observe(const objectives::Snapshot& snapshot, const objectives::Rows& rows)
		{
			if (!snapshot.enabled) return;
			if (!initialized_ || generation_ != snapshot.generation || (mask_ & ~rows.mask)) {
				Reset();
				initialized_ = true;
				generation_ = snapshot.generation;
				mask_ = rows.mask;
			}
			const unsigned added = rows.mask & ~mask_;
			mask_ = rows.mask;
			for (unsigned i = 0; i < rows.count; ++i) {
				const auto& row = rows.items[i];
				const unsigned bit = 1u << static_cast<unsigned>(row.id);
				if ((added & bit) && Announced(row.id) && !(completed_ & bit)) {
					completed_ |= bit;
					Push({Kind::Completed, Title(row.label), Major(row.id)});
				}
			}
			if (rows.current < rows.count) {
				const auto& row = rows.items[rows.current];
				const unsigned bit = 1u << static_cast<unsigned>(row.id);
				if (Announced(row.id) && !(announced_ & bit)) {
					announced_ |= bit;
					Push({Kind::NewMission, Title(row.label), Major(row.id)});
				}
			}
		}

		void Push(Plaque plaque)
		{
			if (queue_.size() >= kCapacity) queue_.pop_front();
			queue_.push_back(std::move(plaque));
		}

		// One at a time. `canShow` false (cinematic, menu, intro) holds it back and shows it whole afterwards.
		View Update(double now, bool canShow)
		{
			View view;
			if (!canShow || queue_.empty()) { start_ = -1.0; return view; }
			if (start_ >= 0.0 && now - start_ >= kEnter + kHold + kExit) { queue_.pop_front(); start_ = -1.0; }
			if (queue_.empty()) return view;
			if (start_ < 0.0 || now < start_) { start_ = now; view.started = true; }
			const double t = now - start_;
			const double in = std::min(1.0, t / kEnter), out = std::clamp((t - kEnter - kHold) / kExit, 0.0, 1.0);
			view.plaque = &queue_.front();
			view.alpha = static_cast<float>(in * (1.0 - out));
			view.slide = static_cast<float>((1.0 - in) * (1.0 - in) + out * out);
			return view;
		}

		std::size_t Pending() const { return queue_.size(); }
		void Reset()
		{
			queue_.clear();
			initialized_ = false;
			mask_ = announced_ = completed_ = 0;
			start_ = -1.0;
		}

	private:
		// The phone and first steps have their own on-screen guidance; a plaque would cover or repeat it.
		static bool Announced(objectives::Id id) { return id != objectives::Id::Phone && id != objectives::Id::Move; }
		static bool Major(objectives::Id id)
		{
			return id == objectives::Id::Puzzle || id == objectives::Id::Code || id == objectives::Id::Escape;
		}
		std::deque<Plaque> queue_;
		bool initialized_{};
		std::uint64_t generation_{};
		unsigned mask_{}, announced_{}, completed_{};
		double start_{-1.0};
	};
}
