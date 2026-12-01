#pragma once

// Minimal in-world text panel for Quest hints, using Dear ImGui's font atlas only (no ImGui context,
// no windows): the built-in pixel font keeps the retro look and needs no extra assets.

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <vector>

namespace entornvgi::platform::android {

struct HudLine {
	std::string text;
	glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
};

class QuestHud {
public:
	QuestHud();
	~QuestHud();
	QuestHud(const QuestHud&) = delete;
	QuestHud& operator=(const QuestHud&) = delete;

	[[nodiscard]] bool Initialize();   // needs the EGL context current
	void Shutdown();
	[[nodiscard]] bool IsAvailable() const;
	void SetLines(std::vector<HudLine> lines) { lines_ = std::move(lines); }
	[[nodiscard]] bool HasContent() const { return !lines_.empty(); }
	// panelToWorld: panel centre/orientation in the same space as viewProjection's world.
	void Draw(const glm::mat4& viewProjection, const glm::mat4& panelToWorld);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
	std::vector<HudLine> lines_;
};

} // namespace entornvgi::platform::android
