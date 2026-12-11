#pragma once

// Top-down DualShock 4 illustration with callouts for the game's controls. Everything is drawn with ImDrawList
// primitives (original artwork, no external image or licence involved) and scales with the supplied factor, so it
// follows resolution and DPI. PlayStation symbols are used regardless of what DS4Windows emulates.
#include "imgui.h"
#include "src/ui/PlayStationGlyphs.h"

#include <algorithm>
#include <array>
#include <cfloat>

namespace ui {

struct GuideLabel {
	const char* text;      // short, in Spanish
	ps::Glyph glyph;       // symbol shown next to the text
	bool rightSide;
	ImVec2 anchor;         // point on the controller, in controller units (origin = centre of the body)
};

inline void DrawDualShockGuide(ImDrawList* draw, ImVec2 areaMin, ImVec2 areaMax, float uiScale, bool highlightPad)
{
	const float availW = areaMax.x - areaMin.x, availH = areaMax.y - areaMin.y;
	if (availW < 200.0f || availH < 150.0f) return;
	// Controller plus both label columns span about 1040 x 400 units.
	const float k = std::clamp(std::min({availW / 1040.0f, availH / 400.0f, uiScale * 1.15f}), 0.35f, 2.2f);
	const ImVec2 c(areaMin.x + availW * 0.5f, areaMin.y + availH * 0.5f);
	const auto P = [&](float x, float y) { return ImVec2(c.x + x * k, c.y + y * k); };
	const ImU32 body = IM_COL32(17, 25, 27, 235), edge = highlightPad ? IM_COL32(233, 193, 110, 255) : IM_COL32(128, 134, 124, 255);
	const ImU32 part = IM_COL32(40, 52, 52, 255), partEdge = IM_COL32(150, 156, 146, 255);
	const ImU32 paper = IM_COL32(232, 229, 218, 255), muted = IM_COL32(157, 167, 162, 255), amber = IM_COL32(233, 193, 110, 255);
	const float line = std::max(1.0f, 1.6f * k);

	// Silhouette: central body plus two grips (capsules), then outline.
	for (const float side : {-1.0f, 1.0f}) {
		const ImVec2 a = P(side * 118.0f, 8.0f), b = P(side * 152.0f, 108.0f);
		draw->AddLine(a, b, body, 88.0f * k);
		draw->AddCircleFilled(a, 44.0f * k, body, 32);
		draw->AddCircleFilled(b, 44.0f * k, body, 32);
	}
	draw->AddRectFilled(P(-168.0f, -58.0f), P(168.0f, 48.0f), body, 58.0f * k);
	for (const float side : {-1.0f, 1.0f}) {
		draw->AddCircle(P(side * 152.0f, 108.0f), 44.0f * k, edge, 32, line);
	}
	draw->AddRect(P(-168.0f, -58.0f), P(168.0f, 48.0f), edge, 58.0f * k, 0, line);

	// Light bar, touchpad, PS/Share/Options.
	draw->AddLine(P(-70.0f, -66.0f), P(70.0f, -66.0f), amber, std::max(2.0f, 3.0f * k));
	draw->AddRectFilled(P(-52.0f, -50.0f), P(52.0f, -6.0f), part, 7.0f * k);
	draw->AddRect(P(-52.0f, -50.0f), P(52.0f, -6.0f), partEdge, 7.0f * k, 0, line);
	draw->AddCircleFilled(P(0.0f, 30.0f), 8.0f * k, part, 16);
	draw->AddCircle(P(0.0f, 30.0f), 8.0f * k, partEdge, 16, line);
	draw->AddRectFilled(P(-118.0f, -42.0f), P(-106.0f, -26.0f), part, 3.0f * k);
	draw->AddRectFilled(P(106.0f, -42.0f), P(118.0f, -26.0f), part, 3.0f * k);
	draw->AddRect(P(106.0f, -42.0f), P(118.0f, -26.0f), partEdge, 3.0f * k, 0, line);

	// Shoulder buttons and triggers sit behind the top edge.
	for (const float side : {-1.0f, 1.0f}) {
		draw->AddRectFilled(P(side * 148.0f - 36.0f, -74.0f), P(side * 148.0f + 36.0f, -62.0f), part, 5.0f * k);
		draw->AddRect(P(side * 148.0f - 36.0f, -74.0f), P(side * 148.0f + 36.0f, -62.0f), partEdge, 5.0f * k, 0, line);
		draw->AddRectFilled(P(side * 148.0f - 32.0f, -92.0f), P(side * 148.0f + 32.0f, -78.0f), part, 6.0f * k);
		draw->AddRect(P(side * 148.0f - 32.0f, -92.0f), P(side * 148.0f + 32.0f, -78.0f), partEdge, 6.0f * k, 0, line);
	}

	// D-pad and face buttons.
	ps::DrawGlyph(draw, P(-130.0f, -30.0f), 50.0f * k, ps::Glyph::DpadAll, paper);
	const float r = 12.0f * k;
	ps::DrawGlyph(draw, P(105.0f - 12.0f, -32.0f - 12.0f + 0.0f), 2 * r, ps::Glyph::Triangle);
	ps::DrawGlyph(draw, P(130.0f - 12.0f, -8.0f - 12.0f + 0.0f), 2 * r, ps::Glyph::Circle);
	ps::DrawGlyph(draw, P(105.0f - 12.0f, 16.0f - 12.0f), 2 * r, ps::Glyph::Cross);
	ps::DrawGlyph(draw, P(80.0f - 12.0f, -8.0f - 12.0f), 2 * r, ps::Glyph::Square);

	// Sticks.
	for (const float side : {-1.0f, 1.0f}) {
		const ImVec2 sc = P(side * 54.0f, 52.0f);
		draw->AddCircleFilled(sc, 25.0f * k, part, 28);
		draw->AddCircle(sc, 25.0f * k, partEdge, 28, line);
		draw->AddCircle(sc, 14.0f * k, partEdge, 24, line);
	}

	// Callouts.
	const std::array<GuideLabel, 11> labels{{
		{"Panel tactil: misiones y cordura", ps::Glyph::Touchpad, false, {-30.0f, -28.0f}},
		{"Cruceta: navegar menus",            ps::Glyph::DpadAll, false, {-105.0f, -5.0f}},
		{"Stick izq.: mover  |  L3: correr",  ps::Glyph::StickLeft, false, {-54.0f, 52.0f}},
		{"L1/R1/L2: sin uso",                 ps::Glyph::L1, false, {-148.0f, -85.0f}},
		{"R2: lanzar (mantener y soltar)",    ps::Glyph::R2, true, {148.0f, -85.0f}},
		{"Options: abrir / cerrar pausa",     ps::Glyph::Options, true, {112.0f, -34.0f}},
		{"Triangulo: linterna",               ps::Glyph::Triangle, true, {105.0f, -32.0f}},
		{"Cuadrado: interactuar / coger / soltar", ps::Glyph::Square, true, {80.0f, -8.0f}},
		{"Circulo: agacharse  |  volver",     ps::Glyph::Circle, true, {130.0f, -8.0f}},
		{"Cruz: confirmar en menus",          ps::Glyph::Cross, true, {105.0f, 16.0f}},
		{"Stick der.: camara",                ps::Glyph::StickRight, true, {54.0f, 52.0f}},
	}};
	const float fontSize = std::clamp(15.0f * k, 11.0f, 30.0f);
	const float glyphSize = fontSize * 1.35f;
	const float columnGap = 215.0f * k;
	int leftIndex = 0, rightIndex = 0;
	const int leftCount = 4, rightCount = 7;
	for (const GuideLabel& label : labels) {
		const bool right = label.rightSide;
		const int index = right ? rightIndex++ : leftIndex++;
		const int count = right ? rightCount : leftCount;
		const float rowStep = std::min(40.0f * k, availH / static_cast<float>(count + 1));
		const float y = c.y + (static_cast<float>(index) - (count - 1) * 0.5f) * rowStep;
		const ImVec2 anchor = P(label.anchor.x, label.anchor.y);
		const float x = right ? c.x + columnGap : c.x - columnGap;
		const ImVec2 textSize = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label.text);
		const bool unused = label.glyph == ps::Glyph::L1;
		const ImU32 textColor = unused ? muted : paper;
		draw->AddLine(ImVec2(x + (right ? -4.0f : 4.0f) * k, y), anchor, IM_COL32(233, 193, 110, unused ? 70 : 150), std::max(1.0f, 1.2f * k));
		draw->AddCircleFilled(anchor, std::max(2.0f, 2.6f * k), amber, 10);
		float gx = right ? x : x - textSize.x - glyphSize * 1.8f - 8.0f * k;
		const float gw = ps::DrawGlyph(draw, ImVec2(gx, y - glyphSize * 0.5f), glyphSize, label.glyph);
		draw->AddText(ImGui::GetFont(), fontSize, ImVec2(gx + gw + 8.0f * k, y - textSize.y * 0.5f), textColor, label.text);
	}
}

} // namespace ui
