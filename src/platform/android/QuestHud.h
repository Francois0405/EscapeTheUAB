#pragma once

// Minimal in-world text panel for Quest hints, using Dear ImGui's font atlas only (no ImGui context,
// no windows): system sans-serif with an embedded fallback, no extra packaged assets.

#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <vector>

namespace entornvgi::platform::android {

struct HudLine {
	std::string text;
	glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
};

enum class CanvasLayer { Main, Watch, Subtitle, Missions, Note, Plaque, Controls, Count };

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
	void SetTextScale(float scale) { textScale_ = scale; }
	// panelToWorld: panel centre/orientation in the same space as viewProjection's world.
	void Draw(const glm::mat4& viewProjection, const glm::mat4& panelToWorld);
	// Immediate-mode canvas for menus: coordinates are pixels of a panel centred on its origin (y down).
	void CanvasBegin(CanvasLayer layer = CanvasLayer::Main);
	void CanvasRect(float x0, float y0, float x1, float y1, const glm::vec4& color);
	// The same atlas batch as CanvasRect; per-corner alpha for a soft scrim.
	void CanvasGradientRect(float x0, float y0, float x1, float y1, const glm::vec4& topLeft,
		const glm::vec4& topRight, const glm::vec4& bottomRight, const glm::vec4& bottomLeft);
	void CanvasLine(float x0, float y0, float x1, float y1, float thickness, const glm::vec4& color);
	void CanvasChamferedRect(float x0, float y0, float x1, float y1, float corner, const glm::vec4& color);
	void CanvasText(float x, float y, const std::string& text, float scale, const glm::vec4& color);
	[[nodiscard]] float CanvasTextWidth(const std::string& text, float scale) const;
	[[nodiscard]] float CanvasLineHeight(float scale) const;
	void CanvasDraw(const glm::mat4& viewProjection, const glm::mat4& panelToWorld, float pixelToMeter, float alpha, CanvasLayer layer = CanvasLayer::Main, bool respectDepth = false);
	// Controller pointer: thin translucent ray from `origin` to `tip` plus a pixel-plus cursor at `tip`
	// when `hasCursor`. All positions are in the render world. Warm yellow when `interactable`.
	// Comfort vignette: black peripheral fade centred on the eye's optical axis (NDC), drawn per eye.
	void DrawVignette(float centerX, float centerY, float intensity);
	// Teleport arc (render-world points) with a ground marker: valid = green-yellow plus, invalid = red cross.
	void DrawArc(const glm::mat4& viewProjection, const glm::vec3& eye, const std::vector<glm::vec3>& points, bool hasMarker, bool valid);
	// Draws a texture over the whole viewport with the sampler as configured (used to enlarge the low-resolution scene
	// with NEAREST filtering; glBlitFramebuffer cannot target array-layer 1 of the OpenXR swapchain on this driver).
	void DrawFullscreenTexture(unsigned int texture);
	// Full-screen black fade (alpha 0..1), drawn last.
	void DrawFade(float alpha);
	void DrawPointer(const glm::mat4& viewProjection, const glm::vec3& eye, const glm::vec3& origin,
		const glm::vec3& tip, bool hasCursor, bool interactable);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
	std::vector<HudLine> lines_;
	float textScale_{1.0f};
};

} // namespace entornvgi::platform::android
