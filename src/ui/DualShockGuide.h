#pragma once

// DualShock 4 guide for the pause and controls pages: a real front-view photograph of the pad
// (assets/ui/ds4_front.png, see assets/licenses/README.md for source and licence) with callouts whose anchor
// points are normalised to the picture, so the lines follow it at any resolution or DPI. Labels, glyphs and
// anchors come from app::input::Bindings(), the same table that builds the in-game prompts. PlayStation symbols
// are used regardless of what DS4Windows emulates.
#include "imgui.h"
#include "src/app/input/PadBindings.h"
#include "src/ui/DualShockImage.h"
#include "src/ui/PlayStationGlyphs.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <vector>

namespace ui {

inline ps::Glyph GlyphFor(app::input::PadControl control)
{
	using app::input::PadControl;
	switch (control) {
	case PadControl::Touchpad: return ps::Glyph::Touchpad;
	case PadControl::Dpad: return ps::Glyph::DpadAll;
	case PadControl::LeftStick: return ps::Glyph::StickLeft;
	case PadControl::RightStick: return ps::Glyph::StickRight;
	case PadControl::ShouldersUnused: return ps::Glyph::L1;
	case PadControl::R2: return ps::Glyph::R2;
	case PadControl::Options: return ps::Glyph::Options;
	case PadControl::Triangle: return ps::Glyph::Triangle;
	case PadControl::Square: return ps::Glyph::Square;
	case PadControl::Circle: return ps::Glyph::Circle;
	case PadControl::Cross: return ps::Glyph::Cross;
	}
	return ps::Glyph::Cross;
}

// Pure layout: spreads the labels of one column so they keep a minimum gap while staying close to their anchors.
inline void SpreadLabels(std::vector<float>& wanted, float minGap, float top, float bottom)
{
	// `wanted` must be sorted ascending.
	for (std::size_t i = 0; i < wanted.size(); ++i) {
		wanted[i] = std::max(wanted[i], top);
		if (i > 0) wanted[i] = std::max(wanted[i], wanted[i - 1] + minGap);
	}
	for (std::size_t i = wanted.size(); i-- > 0;) {
		const float limit = bottom - minGap * static_cast<float>(wanted.size() - 1 - i);
		wanted[i] = std::min(wanted[i], limit);
		if (i + 1 < wanted.size()) wanted[i] = std::min(wanted[i], wanted[i + 1] - minGap);
	}
}

inline void DrawDualShockGuide(ImDrawList* draw, ImVec2 areaMin, ImVec2 areaMax, float uiScale, bool highlightPad)
{
	using app::input::LabelSlot;
	const float availW = areaMax.x - areaMin.x, availH = areaMax.y - areaMin.y;
	if (availW < 240.0f || availH < 160.0f) return;
	const DualShockImage& image = GetDualShockImage();
	const float aspect = image.width > 0 ? static_cast<float>(image.width) / static_cast<float>(image.height) : 1.5f;
	// Layout unit k: picture 540 units wide. Shrink k until the picture and both label columns fit the area.
	const auto columnExtent = [&](LabelSlot side, float kk) {
		const float font = std::clamp(15.0f * kk, 11.0f, 30.0f);
		float widest = 0.0f;
		for (const auto& b : app::input::Bindings())
			if (b.slot == side)
				widest = std::max(widest, ImGui::GetFont()->CalcTextSizeA(font, FLT_MAX, 0.0f, b.guide).x + font * 1.35f + 8.0f * kk);
		return widest + 34.0f * kk;
	};
	float k = std::clamp(std::min({availW / 1200.0f, availH / 500.0f, uiScale * 1.2f}), 0.35f, 2.4f);
	float leftExtent = 0.0f, rightExtent = 0.0f;
	for (int i = 0; i < 24; ++i) {
		leftExtent = columnExtent(LabelSlot::Left, k); rightExtent = columnExtent(LabelSlot::Right, k);
		if (leftExtent + rightExtent + 540.0f * k + 40.0f * k <= availW || k <= 0.35f) break;
		k = std::max(0.35f, k * 0.94f);
	}
	const float imgW = 540.0f * k, imgH = imgW / aspect;
	// Centre the whole group (left labels + picture + right labels) in the area, not just the picture.
	const float groupW = leftExtent + imgW + rightExtent;
	const float groupX = areaMin.x + (availW - groupW) * 0.5f;
	const ImVec2 c(groupX + leftExtent + imgW * 0.5f, areaMin.y + availH * 0.5f);
	const ImVec2 imgMin(c.x - imgW * 0.5f, c.y - imgH * 0.5f), imgMax(c.x + imgW * 0.5f, c.y + imgH * 0.5f);
	const ImU32 paper = IM_COL32(232, 229, 218, 255), muted = IM_COL32(157, 167, 162, 255), amber = IM_COL32(233, 193, 110, 255);

	// Soft plate so the black pad reads on the dark backdrop.
	const float pad = 18.0f * k;
	draw->AddRectFilled(ImVec2(imgMin.x - pad, imgMin.y - pad), ImVec2(imgMax.x + pad, imgMax.y + pad),
		IM_COL32(222, 220, 208, 30), 18.0f * k);
	draw->AddRect(ImVec2(imgMin.x - pad, imgMin.y - pad), ImVec2(imgMax.x + pad, imgMax.y + pad),
		highlightPad ? IM_COL32(233, 193, 110, 150) : IM_COL32(222, 220, 208, 60), 18.0f * k, 0, std::max(1.0f, 1.4f * k));
	if (image.texture) draw->AddImage(image.texture, imgMin, imgMax);
	else draw->AddRect(imgMin, imgMax, IM_COL32(222, 220, 208, 120), 40.0f * k, 0, std::max(1.0f, 1.6f * k));

	const float fontSize = std::clamp(15.0f * k, 11.0f, 30.0f);
	const float glyphSize = fontSize * 1.35f;
	const float lineW = std::max(1.0f, 1.3f * k);
	const float gap = 34.0f * k;
	const float minGap = std::max(glyphSize + 4.0f * k, 30.0f * k);
	const auto anchorOf = [&](const app::input::PadBinding& b) {
		return ImVec2(imgMin.x + b.anchorX * imgW, imgMin.y + b.anchorY * imgH);
	};

	// Side columns: labels keep the anchor's height where possible and are spread to avoid overlaps.
	for (const LabelSlot side : {LabelSlot::Left, LabelSlot::Right}) {
		std::vector<const app::input::PadBinding*> items;
		for (const auto& b : app::input::Bindings()) if (b.slot == side) items.push_back(&b);
		std::sort(items.begin(), items.end(), [](auto* a, auto* b) { return a->anchorY < b->anchorY; });
		std::vector<float> ys;
		for (auto* b : items) ys.push_back(anchorOf(*b).y);
		SpreadLabels(ys, minGap, imgMin.y, imgMax.y);
		for (std::size_t i = 0; i < items.size(); ++i) {
			const auto& b = *items[i];
			const bool right = side == LabelSlot::Right;
			const ImVec2 a = anchorOf(b);
			const float edgeX = right ? imgMax.x + pad : imgMin.x - pad;
			const float labelX = right ? imgMax.x + gap : imgMin.x - gap;
			const ImU32 lineColor = IM_COL32(233, 193, 110, b.used ? 175 : 80);
			draw->AddLine(a, ImVec2(edgeX, ys[i]), lineColor, lineW);
			draw->AddLine(ImVec2(edgeX, ys[i]), ImVec2(labelX - (right ? 4.0f : -4.0f) * k, ys[i]), lineColor, lineW);
			draw->AddCircleFilled(a, std::max(2.5f, 3.0f * k), amber, 10);
			const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, b.guide);
			const ImU32 textColor = b.used ? paper : muted;
			const float total = glyphSize + 8.0f * k + text.x;
			const float x0 = right ? labelX : labelX - total;
			const float gw = ps::DrawGlyph(draw, ImVec2(x0, ys[i] - glyphSize * 0.5f), glyphSize, GlyphFor(b.control));
			draw->AddText(ImGui::GetFont(), fontSize, ImVec2(x0 + gw + 8.0f * k, ys[i] - text.y * 0.5f), textColor, b.guide);
		}
	}

	// Top and bottom labels hang straight off their anchor.
	for (const auto& b : app::input::Bindings()) {
		if (b.slot != LabelSlot::Top && b.slot != LabelSlot::Bottom) continue;
		const bool top = b.slot == LabelSlot::Top;
		const ImVec2 a = anchorOf(b);
		const float y = top ? imgMin.y - pad - 22.0f * k : imgMax.y + pad + 22.0f * k;
		const ImVec2 text = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, b.guide);
		const float total = glyphSize + 8.0f * k + text.x;
		float x0 = std::clamp(a.x - total * 0.5f, areaMin.x, std::max(areaMin.x, areaMax.x - total));
		const ImU32 lineColor = IM_COL32(233, 193, 110, 175);
		draw->AddLine(a, ImVec2(a.x, y + (top ? glyphSize * 0.5f : -glyphSize * 0.5f)), lineColor, lineW);
		draw->AddCircleFilled(a, std::max(2.5f, 3.0f * k), amber, 10);
		const float gw = ps::DrawGlyph(draw, ImVec2(x0, y - glyphSize * 0.5f), glyphSize, GlyphFor(b.control));
		draw->AddText(ImGui::GetFont(), fontSize, ImVec2(x0 + gw + 8.0f * k, y - text.y * 0.5f), b.used ? paper : muted, b.guide);
	}
}

} // namespace ui
