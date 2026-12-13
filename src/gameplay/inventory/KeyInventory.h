#pragma once

#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <cstddef>
#include <deque>
#include <glm/vec3.hpp>
#include <optional>
#include <span>

namespace game::inventory
{
	inline constexpr char kLockedDoorId[] = "Puerta_Lab_3";

	enum class DoorAccess { Normal, Locked, Unlockable };
	enum class EventType { KeyCollected, DoorDenied, DoorUnlocked };

	struct Event
	{
		EventType type;
		glm::vec3 position;
	};

	class KeyInventory
	{
	public:
		// FIFO. Keep the latest events if the HUD is absent or not draining the queue.
		static constexpr std::size_t kEventCapacity = 16;

		std::span<const std::string_view> Items() const
		{
			if (key_ == KeyState::Held) return items_;
			return {};
		}

		std::optional<Event> PopEvent()
		{
			if (events_.empty()) return std::nullopt;
			const Event event = events_.front();
			events_.pop_front();
			return event;
		}

		void Reset()
		{
			key_ = KeyState::Uncollected;
			doorLocked_ = true;
			events_.clear();
		}

		void CollectKey(const glm::vec3& position)
		{
			if (key_ != KeyState::Uncollected) return;
			PushEvent({EventType::KeyCollected, position});
			key_ = KeyState::Held;
		}

		// LAN and single player share one source of truth: the sliding-puzzle state (key collected, lab door
		// unlocked). The host writes it, every peer mirrors it here each frame, so a client that joins late or a
		// restart that rebuilds the puzzle ends with the right inventory. `announce` is false for the first
		// snapshot of a session: a late joiner must not see old pickups as news.
		void SyncShared(bool keyCollected, bool doorUnlocked, bool announce)
		{
			if (!keyCollected && !doorUnlocked) {
				if (key_ != KeyState::Uncollected || !doorLocked_) Reset();
				return;
			}
			if (key_ == KeyState::Uncollected) {
				key_ = KeyState::Held;
				if (announce) PushEvent({EventType::KeyCollected, glm::vec3(0.0f)});
			}
			if (doorUnlocked && doorLocked_) {
				doorLocked_ = false;
				key_ = KeyState::Used;
				if (announce) PushEvent({EventType::DoorUnlocked, glm::vec3(0.0f)});
			}
		}

		bool DoorUnlocked() const { return !doorLocked_; }

		DoorAccess Access(std::string_view doorId) const
		{
			if (doorId != kLockedDoorId || !doorLocked_) return DoorAccess::Normal;
			return key_ == KeyState::Held ? DoorAccess::Unlockable : DoorAccess::Locked;
		}

		DoorAccess TryOpen(std::string_view doorId, const glm::vec3& position)
		{
			const DoorAccess access = Access(doorId);
			if (access == DoorAccess::Locked)
				PushEvent({EventType::DoorDenied, position});
			else if (access == DoorAccess::Unlockable) {
				PushEvent({EventType::DoorUnlocked, position});
				key_ = KeyState::Used;
				doorLocked_ = false;
			}
			return access;
		}

	private:
		void PushEvent(const Event& event)
		{
			if (events_.size() == kEventCapacity) events_.pop_front();
			events_.push_back(event);
		}

		enum class KeyState { Uncollected, Held, Used };
		inline static constexpr std::string_view items_[] = {game::puzzle::kKeyId};
		KeyState key_ = KeyState::Uncollected;
		bool doorLocked_ = true;
		std::deque<Event> events_;
	};
}
