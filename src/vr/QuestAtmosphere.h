#pragma once

// Pure Quest profile helpers. The PC retro renderer and scene settings are unchanged.
#include "src/rendering/AmbientDust.h"

namespace vr::atmosphere {
inline constexpr int kMaxDust = 96;
inline constexpr int kDefaultDustLevel = 1;
inline constexpr int kDefaultExposureLevel = 0;
inline constexpr int DustBudget(int level) { return level <= 0 ? 0 : level == 1 ? 64 : kMaxDust; }
inline constexpr float Exposure(int level) { return level <= 0 ? 0.65f : level == 1 ? 1.0f : 1.45f; }

template<std::size_t N>
rendering::DustBatch BuildDust(const std::array<rendering::DustEmitter, N>& emitters,
	std::size_t count, const glm::vec3& head, int budget, float seconds)
{
	if (!std::isfinite(head.x) || !std::isfinite(head.y) || !std::isfinite(head.z)) return {};
	auto batch = rendering::BuildAmbientDust(emitters, count, head, std::clamp(budget, 0, kMaxDust), seconds);
	for (int i = 0; i < batch.count; ++i) {
		auto& p = batch.particles[static_cast<std::size_t>(i)].v;
		// Avoid floating motes right in front of the lenses and fade out gently near the player.
		p[6] *= rendering::DustSmooth((glm::length(glm::vec3(p[0], p[1], p[2]) - head) - 0.35f) / 0.50f);
	}
	return batch;
}
}
