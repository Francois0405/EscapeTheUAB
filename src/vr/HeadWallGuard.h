#pragma once

#include <glm/glm.hpp>

namespace vr
{
	// Room-scale VR: the capsule stops at walls but the physical head does not. Remembers the last head
	// position reachable without crossing solid geometry, so walking around a corner on foot stays legal
	// while pushing the head through a wall is reported for as long as it stays on the other side.
	class HeadWallGuard
	{
	public:
		// A larger jump between frames is a teleport, recentre or tracking recovery: start over from the capsule.
		static constexpr float ReseedDistance = 0.5f;

		// anchor: capsule axis at head height, always on the legal side. blocked(from, to): solid in between.
		template <class Blocked>
		bool Update(const glm::vec3& anchor, const glm::vec3& head, Blocked&& blocked)
		{
			if (!seeded_ || glm::distance(head, lastClear_) > ReseedDistance) { lastClear_ = anchor; seeded_ = true; }
			behind_ = blocked(lastClear_, head);
			if (!behind_) lastClear_ = head;
			return behind_;
		}
		bool Behind() const { return behind_; }
		void Reset() { seeded_ = false; behind_ = false; }

	private:
		glm::vec3 lastClear_{0.0f};
		bool seeded_ = false;
		bool behind_ = false;
	};
}
