#pragma once

// Drawing of the door/key messages: a label anchored in the world next to the door and a message in the
// lower-left corner. Both use the pixel font and a dark outline so they stay legible on any background.
#include "imgui.h"
#include "src/gameplay/interaction/FeedbackMessages.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace runtimeui
{
	inline ImU32 FeedbackColor(game::feedback::Tone tone, float opacity)
	{
		const int a = static_cast<int>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f + 0.5f);
		switch (tone)
		{
		case game::feedback::Tone::Denied: return IM_COL32(255, 70, 62, a);
		case game::feedback::Tone::Unlocked: return IM_COL32(96, 235, 110, a);
		default: return IM_COL32(245, 238, 214, a);
		}
	}

	// Outlined text: eight dark copies around the colour pass keep thin pixel strokes readable.
	inline void DrawOutlinedText(ImDrawList* dl, ImFont* font, float px, ImVec2 pos, ImU32 color, const std::string& text,
		float outline)
	{
		const int alpha = static_cast<int>((color >> IM_COL32_A_SHIFT) & 0xFF);
		const ImU32 dark = IM_COL32(0, 0, 0, std::min(alpha, 235));
		static const float dx[] = {-1, 0, 1, -1, 1, -1, 0, 1}, dy[] = {-1, -1, -1, 0, 0, 1, 1, 1};
		for (int i = 0; i < 8; ++i)
			dl->AddText(font, px, ImVec2(pos.x + dx[i] * outline, pos.y + dy[i] * outline), dark, text.c_str());
		dl->AddText(font, px, pos, color, text.c_str());
	}

	// worldPoint: projected anchor in 0..1 screen coordinates, or nullptr/invisible when the door is out of view.
	struct FeedbackProjection { bool visible = false; float x = 0.0f, y = 0.0f; };

	inline void DrawFeedbackMessages(const game::feedback::MessageBoard& board, ImFont* font, float uiScale,
		const FeedbackProjection& worldPoint)
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const ImVec2 origin = viewport->Pos, size = viewport->Size;
		if (size.x <= 8.0f || size.y <= 8.0f || !font) return;
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		const float s = std::max(0.5f, uiScale);

		if (const auto world = board.World(); world && worldPoint.visible)
		{
			// 34 design px at 720p; fitted so a long label never runs off a narrow window.
			float px = 34.0f * s;
			const std::string full(world->full);
			const float maxWidth = size.x * 0.8f;
			float width = font->CalcTextSizeA(px, FLT_MAX, 0.0f, full.c_str()).x;
			if (width > maxWidth && width > 0.0f) { px *= maxWidth / width; width = maxWidth; }
			// Centred on the whole label, so the text grows in place instead of sliding while it is typed.
			const float lift = (1.0f - world->opacity) * 14.0f * s;   // drifts up while it fades out
			const ImVec2 pos(std::clamp(origin.x + worldPoint.x * size.x - width * 0.5f, origin.x + 8.0f,
				std::max(origin.x + 8.0f, origin.x + size.x - width - 8.0f)),
				std::clamp(origin.y + worldPoint.y * size.y - px * 0.5f - lift, origin.y + 8.0f,
				std::max(origin.y + 8.0f, origin.y + size.y - px - 8.0f)));
			DrawOutlinedText(dl, font, px, pos, FeedbackColor(world->tone, world->opacity), std::string(world->text),
				std::max(1.0f, px / 16.0f));
		}

		if (const auto corner = board.Corner())
		{
			// Lower-left, in the strip below the subtitles (they end at 92 % of the height) and away from the
			// stamina bar (centre) and the "Objeto recogido" notice (right).
			float px = 26.0f * s;
			const std::string full(corner->full);
			const float maxWidth = size.x * 0.32f;
			const float measured = font->CalcTextSizeA(px, FLT_MAX, 0.0f, full.c_str()).x;
			if (measured > maxWidth && measured > 0.0f) px *= maxWidth / measured;
			const float margin = 20.0f * s;
			const ImVec2 pos(origin.x + margin, origin.y + size.y - px - 14.0f * s);
			DrawOutlinedText(dl, font, px, pos, FeedbackColor(corner->tone, corner->opacity), std::string(corner->text),
				std::max(1.0f, px / 16.0f));
		}
	}
}
