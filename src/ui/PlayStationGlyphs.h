#pragma once

// Original vector glyphs for DualShock 4 buttons, drawn with ImDrawList primitives. They are PlayStation-style
// symbols (cross, circle, square, triangle) created for this project; no Sony or third-party artwork is used and
// no attribution is required. Never swap them for Xbox glyphs: DS4Windows may emulate an Xbox pad, but the
// player is holding a DualShock 4.
#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace ui::ps {

enum class Glyph { Cross, Circle, Square, Triangle, Options, Share, Touchpad, L1, R1, L2, R2, L3, R3, DpadUp, DpadDown, DpadLeft, DpadRight, DpadAll, StickLeft, StickRight };

inline ImU32 FaceColor(Glyph glyph) {
	switch (glyph) {
	case Glyph::Triangle: return IM_COL32(88, 200, 160, 255);
	case Glyph::Circle: return IM_COL32(226, 98, 98, 255);
	case Glyph::Cross: return IM_COL32(104, 154, 224, 255);
	case Glyph::Square: return IM_COL32(214, 142, 196, 255);
	default: return IM_COL32(222, 220, 208, 255);
	}
}

inline bool IsFaceGlyph(Glyph glyph) {
	return glyph == Glyph::Cross || glyph == Glyph::Circle || glyph == Glyph::Square || glyph == Glyph::Triangle;
}

// Draws the symbol of a face button centred at `c`, filling a circle of radius `r`.
inline void DrawFaceSymbol(ImDrawList* draw, ImVec2 c, float r, Glyph glyph, ImU32 color, float thickness) {
	const float k = r * 0.46f;
	switch (glyph) {
	case Glyph::Cross:
		draw->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), color, thickness);
		draw->AddLine(ImVec2(c.x - k, c.y + k), ImVec2(c.x + k, c.y - k), color, thickness);
		break;
	case Glyph::Circle: draw->AddCircle(c, k * 1.1f, color, 24, thickness); break;
	case Glyph::Square: draw->AddRect(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), color, 0.0f, 0, thickness); break;
	case Glyph::Triangle: {
		const ImVec2 a(c.x, c.y - k * 1.15f), b(c.x - k * 1.1f, c.y + k * 0.8f), d(c.x + k * 1.1f, c.y + k * 0.8f);
		draw->AddTriangle(a, b, d, color, thickness);
		break;
	}
	default: break;
	}
}

// A button badge of roughly `size` pixels. Face buttons are round and coloured; the rest are neutral pills with a
// short caption so they stay readable at small sizes and under any DPI scale.
inline float DrawGlyph(ImDrawList* draw, ImVec2 topLeft, float size, Glyph glyph, ImU32 outline = IM_COL32(222, 220, 208, 255)) {
	const float thickness = std::max(1.0f, size * 0.09f);
	if (IsFaceGlyph(glyph)) {
		const ImVec2 c(topLeft.x + size * 0.5f, topLeft.y + size * 0.5f);
		draw->AddCircleFilled(c, size * 0.5f, IM_COL32(10, 16, 18, 235), 28);
		const ImU32 color = FaceColor(glyph);
		draw->AddCircle(c, size * 0.5f, color, 28, thickness);
		DrawFaceSymbol(draw, c, size * 0.5f, glyph, color, thickness);
		return size;
	}
	const char* caption = "";
	switch (glyph) {
	case Glyph::Options: caption = "OPT"; break;
	case Glyph::Share: caption = "SHR"; break;
	case Glyph::Touchpad: caption = "PAD"; break;
	case Glyph::L1: caption = "L1"; break; case Glyph::R1: caption = "R1"; break;
	case Glyph::L2: caption = "L2"; break; case Glyph::R2: caption = "R2"; break;
	case Glyph::L3: caption = "L3"; break; case Glyph::R3: caption = "R3"; break;
	case Glyph::StickLeft: caption = "LS"; break; case Glyph::StickRight: caption = "RS"; break;
	default: break;
	}
	const bool isDpad = glyph == Glyph::DpadUp || glyph == Glyph::DpadDown || glyph == Glyph::DpadLeft ||
		glyph == Glyph::DpadRight || glyph == Glyph::DpadAll;
	const float width = isDpad ? size : size * (std::char_traits<char>::length(caption) > 2 ? 1.75f : 1.4f);
	const ImVec2 bottomRight(topLeft.x + width, topLeft.y + size);
	if (isDpad) {
		const ImVec2 c(topLeft.x + size * 0.5f, topLeft.y + size * 0.5f);
		const float arm = size * 0.17f, len = size * 0.5f;
		draw->AddRectFilled(ImVec2(c.x - arm, c.y - len), ImVec2(c.x + arm, c.y + len), IM_COL32(10, 16, 18, 235), 2.0f);
		draw->AddRectFilled(ImVec2(c.x - len, c.y - arm), ImVec2(c.x + len, c.y + arm), IM_COL32(10, 16, 18, 235), 2.0f);
		const ImU32 hot = IM_COL32(233, 193, 110, 255);
		const auto arrow = [&](float dx, float dy, bool lit) {
			const ImVec2 tip(c.x + dx * len * 0.9f, c.y + dy * len * 0.9f);
			const ImVec2 base(c.x + dx * len * 0.35f, c.y + dy * len * 0.35f);
			const ImVec2 side(-dy * arm, dx * arm);
			draw->AddTriangleFilled(tip, ImVec2(base.x + side.x, base.y + side.y), ImVec2(base.x - side.x, base.y - side.y),
				lit ? hot : outline);
		};
		const bool all = glyph == Glyph::DpadAll;
		arrow(0, -1, all || glyph == Glyph::DpadUp); arrow(0, 1, all || glyph == Glyph::DpadDown);
		arrow(-1, 0, all || glyph == Glyph::DpadLeft); arrow(1, 0, all || glyph == Glyph::DpadRight);
		return size;
	}
	draw->AddRectFilled(topLeft, bottomRight, IM_COL32(10, 16, 18, 235), size * 0.28f);
	draw->AddRect(topLeft, bottomRight, outline, size * 0.28f, 0, thickness);
	const float fontSize = size * 0.46f;
	const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, caption);
	draw->AddText(ImGui::GetFont(), fontSize, ImVec2(topLeft.x + (width - text.x) * 0.5f, topLeft.y + (size - text.y) * 0.5f),
		outline, caption);
	return width;
}

// Glyph followed by a caption; returns the advance in pixels.
inline float DrawHint(ImDrawList* draw, ImVec2 topLeft, float size, Glyph glyph, const char* label, ImU32 labelColor) {
	const float width = DrawGlyph(draw, topLeft, size, glyph);
	const float fontSize = size * 0.78f;
	const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
	draw->AddText(ImGui::GetFont(), fontSize, ImVec2(topLeft.x + width + size * 0.3f, topLeft.y + (size - text.y) * 0.5f), labelColor, label);
	return width + size * 0.3f + text.x;
}

} // namespace ui::ps
