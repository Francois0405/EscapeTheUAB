#pragma once
// The paper reader for the last escapee's notes and the mission plaque. Drawing only.
#include "imgui.h"
#include "src/gameplay/interaction/Plaques.h"
#include "src/gameplay/story/Notes.h"
#include "src/ui/RuntimeUi.h"

#include <algorithm>
#include <functional>

namespace runtimeui
{
	inline void DrawNoteReader(const NoteHooks& hooks, float uiScale)
	{
		const int note = hooks.open ? hooks.open() : -1;
		if (note < 0 || note >= game::story::kNoteCount) return;
		const auto& paper = game::story::kNotes[static_cast<std::size_t>(note)];
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float s = std::min({uiScale, viewport->Size.x / 640.0f, viewport->Size.y / 560.0f});
		if (s <= 0.0f) return;
		const ImVec2 size(600.0f * s, 520.0f * s);
		ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f),
			ImGuiCond_Always, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(size);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(214, 199, 160, 252));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(96, 74, 44, 255));
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(44, 30, 18, 255));
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(178, 158, 116, 255));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(196, 176, 130, 255));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(150, 128, 90, 255));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 3.0f * s);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(34.0f * s, 26.0f * s));
		ImGui::Begin("##nota", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
		ImGui::SetWindowFocus();
		// Sizes in pixels: reset the window scale first, or last frame's value would feed back into this one.
		const auto fontPixels = [](float pixels) {
			ImGui::SetWindowFontScale(1.0f);
			ImGui::SetWindowFontScale(pixels / std::max(ImGui::GetFontSize(), 1.0f));
		};
		fontPixels(24.0f * s);
		ImGui::TextUnformatted(paper.title);
		ImGui::Separator();
		ImGui::Spacing();
		ImGui::BeginChild("##texto", ImVec2(0.0f, -(ImGui::GetFrameHeightWithSpacing() + 6.0f * s)), false);
		fontPixels(20.0f * s);
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextUnformatted(paper.body);
		ImGui::PopTextWrapPos();
		ImGui::EndChild();
		const int previous = hooks.step ? hooks.step(note, -1) : note, next = hooks.step ? hooks.step(note, 1) : note;
		if (next != note) {
			if (ImGui::Button("< Anterior")) hooks.show(previous);
			ImGui::SameLine();
			if (ImGui::Button("Siguiente >")) hooks.show(next);
			ImGui::SameLine();
		}
		if (ImGui::Button("Cerrar [E / Esc]")) hooks.show(-1);
		ImGui::SetItemDefaultFocus();
		ImGui::End();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(6);
	}

	// Top centre, clear of the clock (left), sanity (right), crosshair, subtitles and the flashlight notice.
	inline void DrawPlaque(const game::plaques::View& view, float uiScale)
	{
		if (!view.plaque || view.alpha <= 0.01f) return;
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const float s = std::min(uiScale, viewport->Size.x / 900.0f);
		if (s <= 0.0f) return;
		const float width = 420.0f * s, height = 68.0f * s;
		const float x = viewport->Pos.x + (viewport->Size.x - width) * 0.5f;
		const float y = viewport->Pos.y + 12.0f * s - view.slide * (height + 24.0f * s);
		const auto tint = [&](int r, int g, int b, int a) { return IM_COL32(r, g, b, static_cast<int>(a * view.alpha)); };
		const bool major = view.plaque->major;
		const ImU32 gold = major ? tint(255, 211, 112, 255) : tint(206, 162, 82, 235);
		ImDrawList* dl = ImGui::GetForegroundDrawList();
		dl->AddRectFilled(ImVec2(x, y), ImVec2(x + width, y + height), tint(14, 11, 12, 238), 3.0f * s);
		dl->AddRect(ImVec2(x, y), ImVec2(x + width, y + height), gold, 3.0f * s, 0, (major ? 2.5f : 1.5f) * s);
		dl->AddRect(ImVec2(x + 4 * s, y + 4 * s), ImVec2(x + width - 4 * s, y + height - 4 * s), tint(120, 90, 48, 170), 0.0f, 0, s);
		for (const ImVec2 corner : {ImVec2(x, y), ImVec2(x + width, y), ImVec2(x, y + height), ImVec2(x + width, y + height)})
			dl->AddQuadFilled(ImVec2(corner.x - 5 * s, corner.y), ImVec2(corner.x, corner.y - 5 * s),
				ImVec2(corner.x + 5 * s, corner.y), ImVec2(corner.x, corner.y + 5 * s), gold);
		const ImVec2 icon(x + 36 * s, y + height * 0.5f);
		dl->AddQuad(ImVec2(icon.x, icon.y - 19 * s), ImVec2(icon.x + 19 * s, icon.y),
			ImVec2(icon.x, icon.y + 19 * s), ImVec2(icon.x - 19 * s, icon.y), gold, 1.6f * s);
		if (view.plaque->kind == game::plaques::Kind::Completed) {
			dl->AddLine(ImVec2(icon.x - 7 * s, icon.y), ImVec2(icon.x - 2 * s, icon.y + 6 * s), gold, 2.4f * s);
			dl->AddLine(ImVec2(icon.x - 2 * s, icon.y + 6 * s), ImVec2(icon.x + 8 * s, icon.y - 6 * s), gold, 2.4f * s);
		} else if (view.plaque->kind == game::plaques::Kind::Note) {
			dl->AddRect(ImVec2(icon.x - 6 * s, icon.y - 8 * s), ImVec2(icon.x + 6 * s, icon.y + 8 * s), gold, 0.0f, 0, 1.6f * s);
			for (int line = -1; line <= 1; ++line)
				dl->AddLine(ImVec2(icon.x - 3 * s, icon.y + line * 4 * s), ImVec2(icon.x + 3 * s, icon.y + line * 4 * s), gold, s);
		} else {
			dl->AddRectFilled(ImVec2(icon.x - 2 * s, icon.y - 9 * s), ImVec2(icon.x + 2 * s, icon.y + 3 * s), gold);
			dl->AddRectFilled(ImVec2(icon.x - 2 * s, icon.y + 6 * s), ImVec2(icon.x + 2 * s, icon.y + 10 * s), gold);
		}
		ImFont* font = ImGui::GetFont();
		const float left = x + 68 * s, room = width - 80 * s;
		const auto text = [&](float py, const char* value, ImU32 color, float px) {
			const float measured = font->CalcTextSizeA(px, FLT_MAX, 0.0f, value).x;
			dl->AddText(font, measured > room ? px * room / measured : px, ImVec2(left, py), color, value);
		};
		text(y + 12 * s, game::plaques::Header(view.plaque->kind), gold, 16.0f * s);
		text(y + 35 * s, view.plaque->text.c_str(), tint(236, 232, 219, 255), 21.0f * s);
	}
}
