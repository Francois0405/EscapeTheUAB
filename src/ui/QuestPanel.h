#pragma once

// Missions and sanity overlay (DualShock 4 touchpad / Tab). Drawing only: the model is built from the existing
// objective rows and sanity system by game::objectives::BuildQuestPanelModel.
#include "imgui.h"
#include "src/gameplay/interaction/QuestPanelModel.h"
#include "src/gameplay/sanity/Sanity.h"
#include "src/ui/PlayStationGlyphs.h"

#include <algorithm>
#include <cfloat>
#include <functional>
#include <string>

namespace runtimeui {

inline void DrawQuestPanel(const game::objectives::QuestPanelModel& model, bool gamepadHints, float uiScale,
	const std::function<std::string(const char*)>& formatPrompt)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 origin = viewport->Pos, size = viewport->Size;
	if (size.x <= 8.0f || size.y <= 8.0f) return;
	// Same palette as the HUD: paper white, amber accent, dim for secondary text.
	const ImU32 paper = IM_COL32(232, 230, 217, 255), amber = IM_COL32(240, 202, 101, 255);
	const ImU32 green = IM_COL32(141, 200, 145, 255), dim = IM_COL32(155, 151, 142, 230), red = IM_COL32(226, 98, 98, 255);
	const float s = std::clamp(std::min({uiScale, size.x / 640.0f, size.y / 600.0f}), 0.5f, 2.5f);
	const float width = std::min(560.0f * s, size.x - 24.0f);
	const ImVec2 topLeft(origin.x + (size.x - width) * 0.5f, origin.y + std::max(12.0f, size.y * 0.5f - 270.0f * s));
	ImDrawList* d = ImGui::GetForegroundDrawList();
	ImFont* font = ImGui::GetFont();
	const float base = ImGui::GetFontSize();
	const auto fit = [&](const char* text, float px, float available) {
		const float measured = font->CalcTextSizeA(px, FLT_MAX, 0.0f, text).x;
		return measured > available && measured > 0.0f ? px * available / measured : px;
	};
	const auto text = [&](float x, float y, const char* value, ImU32 color, float px, float available) {
		const float fitted = fit(value, px, available);
		d->AddText(font, fitted, ImVec2(x + 1.5f * s, y + 1.5f * s), IM_COL32(0, 0, 0, 240), value);
		d->AddText(font, fitted, ImVec2(x, y), color, value);
	};
	const auto formatted = [&](const char* label) { return formatPrompt ? formatPrompt(label) : std::string(label); };

	// Dim the world behind the panel; the sheet itself stays dark and flat like the result screen.
	d->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(2, 6, 8, 170));
	const float rowH = std::max(20.0f * s, base * 1.35f * s);
	const float inner = width - 44.0f * s;
	// Pre-compute the height so the sheet hugs its content.
	float height = 74.0f * s;                       // title
	height += 28.0f * s + rowH * 1.4f;              // current objective
	if (!model.pending.empty()) height += 28.0f * s + rowH * static_cast<float>(model.pending.size());
	if (!model.completed.empty()) height += 28.0f * s + rowH * static_cast<float>(model.completed.size());
	height += 28.0f * s + 54.0f * s;                // sanity
	if (!model.warnings.empty()) height += 28.0f * s + rowH * static_cast<float>(model.warnings.size());
	height += 58.0f * s;                            // footer
	const float maxHeight = size.y - 24.0f;
	const float sheetH = std::min(height, maxHeight);
	const ImVec2 bottomRight(topLeft.x + width, topLeft.y + sheetH);
	d->AddRectFilled(topLeft, bottomRight, IM_COL32(11, 17, 18, 246));
	d->AddRect(topLeft, bottomRight, IM_COL32(90, 99, 91, 170), 0.0f, 0, std::max(1.0f, s));
	d->AddRectFilled(topLeft, ImVec2(bottomRight.x, topLeft.y + 3.0f * s), amber);
	d->PushClipRect(topLeft, bottomRight, true);

	const float x = topLeft.x + 22.0f * s;
	float y = topLeft.y + 18.0f * s;
	text(x, y, "ESCAPE THE UAB / DIARIO", dim, base * 0.85f * s, inner);
	y += 22.0f * s;
	text(x, y, "MISIONES Y CORDURA", paper, base * 1.9f * s, inner);
	y += 48.0f * s;

	const auto heading = [&](const char* label) {
		d->AddRectFilled(ImVec2(x - 8.0f * s, y + 2.0f * s), ImVec2(x - 5.0f * s, y + 15.0f * s), amber);
		text(x, y, label, amber, base * 0.95f * s, inner);
		y += 26.0f * s;
	};
	const auto box = [&](float by, ImU32 color, bool done, bool filled) {
		const float b = 11.0f * s, bx = x;
		d->AddRect(ImVec2(bx - s, by - s), ImVec2(bx + b + s, by + b + s), IM_COL32(0, 0, 0, 230), 0.0f, 0, 2.0f * s);
		d->AddRect(ImVec2(bx, by), ImVec2(bx + b, by + b), color, 0.0f, 0, std::max(1.0f, s));
		if (done) {
			d->AddLine(ImVec2(bx + 2 * s, by + 5 * s), ImVec2(bx + 5 * s, by + 8 * s), color, 2.0f * s);
			d->AddLine(ImVec2(bx + 5 * s, by + 8 * s), ImVec2(bx + 10 * s, by + 2 * s), color, 2.0f * s);
		} else if (filled) d->AddRectFilled(ImVec2(bx + 3 * s, by + 3 * s), ImVec2(bx + b - 3 * s, by + b - 3 * s), color);
	};

	heading("OBJETIVO ACTUAL");
	if (model.current) {
		box(y + 4.0f * s, amber, false, true);
		text(x + 22.0f * s, y, formatted(model.current).c_str(), paper, base * 1.15f * s, inner - 22.0f * s);
	} else text(x, y, "Sin objetivo activo.", dim, base * s, inner);
	y += rowH * 1.4f;
	if (!model.pending.empty()) {
		heading("PENDIENTES");
		for (const char* label : model.pending) {
			box(y + 4.0f * s, dim, false, false);
			text(x + 22.0f * s, y, formatted(label).c_str(), dim, base * s, inner - 22.0f * s);
			y += rowH;
		}
	}
	if (!model.completed.empty()) {
		heading("COMPLETADAS");
		for (const char* label : model.completed) {
			box(y + 4.0f * s, green, true, false);
			text(x + 22.0f * s, y, formatted(label).c_str(), green, base * s, inner - 22.0f * s);
			y += rowH;
		}
	}

	heading("CORDURA");
	const sanity::Color bar = sanity::BarColor(model.sanityFraction);
	const ImU32 barColor = IM_COL32(static_cast<int>(bar.r * 255.0f), static_cast<int>(bar.g * 255.0f), static_cast<int>(bar.b * 255.0f), 255);
	const float barW = inner - 150.0f * s, barH = 14.0f * s;
	d->AddRectFilled(ImVec2(x, y + 4.0f * s), ImVec2(x + barW, y + 4.0f * s + barH), IM_COL32(30, 36, 36, 255));
	d->AddRectFilled(ImVec2(x, y + 4.0f * s), ImVec2(x + barW * model.sanityFraction, y + 4.0f * s + barH), barColor);
	d->AddRect(ImVec2(x, y + 4.0f * s), ImVec2(x + barW, y + 4.0f * s + barH), IM_COL32(120, 126, 118, 200), 0.0f, 0, std::max(1.0f, s));
	// Redundant, non-colour cue: threshold ticks and a word, so the state does not depend on hue alone.
	for (const float mark : {0.28f, 0.60f})
		d->AddLine(ImVec2(x + barW * mark, y + 2.0f * s), ImVec2(x + barW * mark, y + 6.0f * s + barH), IM_COL32(232, 230, 217, 170), std::max(1.0f, s));
	const char* word = model.band == game::objectives::SanityBand::Critical ? "CRITICA"
		: model.band == game::objectives::SanityBand::Unstable ? "INESTABLE" : "ESTABLE";
	const std::string percent = std::to_string(model.sanityPercent) + "%  " + word;
	text(x + barW + 12.0f * s, y + 2.0f * s, percent.c_str(),
		model.band == game::objectives::SanityBand::Critical ? red : paper, base * s, 138.0f * s);
	y += 54.0f * s;

	if (!model.warnings.empty()) {
		heading("AVISOS");
		for (const std::string& warning : model.warnings) {
			d->AddTriangleFilled(ImVec2(x + 5.5f * s, y + 3.0f * s), ImVec2(x, y + 14.0f * s), ImVec2(x + 11.0f * s, y + 14.0f * s), red);
			text(x + 22.0f * s, y, warning.c_str(), paper, base * s, inner - 22.0f * s);
			y += rowH;
		}
	}
	d->PopClipRect();

	// Footer hint, outside the clip so it never overlaps content.
	const float glyph = std::clamp(20.0f * s, 14.0f, 40.0f);
	ImVec2 hint(x, bottomRight.y - glyph - 14.0f * s);
	if (gamepadHints) {
		hint.x += ui::ps::DrawHint(d, hint, glyph, ui::ps::Glyph::Touchpad, "Cerrar", dim) + glyph;
		ui::ps::DrawHint(d, hint, glyph, ui::ps::Glyph::Circle, "Cerrar", dim);
	} else {
		d->AddText(font, glyph * 0.78f, hint, dim, "Tab o Esc: cerrar");
	}
}

} // namespace runtimeui
