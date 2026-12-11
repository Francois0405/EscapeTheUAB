#pragma once

// Teclado numerico del dispositivo del puzle 3. Widgets ImGui normales: ratón, teclado (digitos, Retroceso,
// Intro, Esc) y mando (cruceta + Cruz, con la navegacion de ImGui que activa RuntimeUi mientras esta abierto).
#include "imgui.h"
#include "src/ui/RuntimeUi.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace runtimeui {

inline void DrawCodeEntryPanel(const CodeEntryHooks& hooks, float uiScale, bool gamepadHints)
{
	if (!hooks.open || !hooks.open()) return;
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 size = viewport->Size;
	if (size.x <= 8.0f || size.y <= 8.0f) return;
	const float s = std::clamp(std::min({uiScale, size.x / 520.0f, size.y / 560.0f}), 0.5f, 2.5f);
	const ImU32 cyan = IM_COL32(104, 214, 232, 255), paper = IM_COL32(232, 230, 217, 255), dim = IM_COL32(150, 160, 160, 230);

	ImDrawList* back = ImGui::GetBackgroundDrawList();
	back->AddRectFilled(viewport->Pos, ImVec2(viewport->Pos.x + size.x, viewport->Pos.y + size.y), IM_COL32(2, 6, 8, 170));

	const float width = 330.0f * s;
	ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + size.x * 0.5f, viewport->Pos.y + size.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(11, 17, 20, 248));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(60, 120, 132, 200));
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(24, 38, 44, 255));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(36, 74, 86, 255));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(60, 130, 148, 255));
	ImGui::PushStyleColor(ImGuiCol_NavHighlight, cyan);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * s, 18.0f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * s, 8.0f * s));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, std::max(1.0f, s));
	const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar;
	if (ImGui::Begin("##codeentry", nullptr, flags))
	{
		ImDrawList* d = ImGui::GetWindowDrawList();
		const ImVec2 origin = ImGui::GetWindowPos();
		d->AddRectFilled(origin, ImVec2(origin.x + ImGui::GetWindowWidth(), origin.y + 3.0f * s), cyan);
		ImGui::PushStyleColor(ImGuiCol_Text, dim);
		ImGui::TextUnformatted("HIRITY / TERMINAL DE ACCESO");
		ImGui::PopStyleColor();
		ImGui::TextUnformatted("Introduce el codigo");
		ImGui::Spacing();

		const std::string entry = hooks.entry ? hooks.entry() : std::string();
		const float slot = 54.0f * s, gap = 8.0f * s;
		const float rowW = slot * 4.0f + gap * 3.0f;
		ImVec2 p = ImGui::GetCursorScreenPos();
		p.x += (ImGui::GetContentRegionAvail().x - rowW) * 0.5f;
		for (int i = 0; i < 4; ++i) {
			const ImVec2 a(p.x + i * (slot + gap), p.y), b(a.x + slot, a.y + slot * 1.2f);
			const bool filled = i < static_cast<int>(entry.size());
			d->AddRectFilled(a, b, IM_COL32(6, 10, 12, 255));
			d->AddRect(a, b, filled ? cyan : IM_COL32(70, 90, 96, 255), 0.0f, 0, std::max(1.0f, s));
			if (filled) {
				const char ch[2] = { entry[static_cast<std::size_t>(i)], 0 };
				ImFont* font = ImGui::GetFont();
				const float px = ImGui::GetFontSize() * 2.2f;
				const ImVec2 ts = font->CalcTextSizeA(px, FLT_MAX, 0.0f, ch);
				d->AddText(font, px, ImVec2(a.x + (slot - ts.x) * 0.5f, a.y + (slot * 1.2f - ts.y) * 0.5f), paper, ch);
			}
		}
		ImGui::Dummy(ImVec2(rowW, slot * 1.2f));
		const std::string message = hooks.message ? hooks.message() : std::string();
		ImGui::PushStyleColor(ImGuiCol_Text, message.empty() ? dim : IM_COL32(226, 110, 110, 255));
		ImGui::TextUnformatted(message.empty() ? " " : message.c_str());
		ImGui::PopStyleColor();
		ImGui::Spacing();

		const float cell = (ImGui::GetContentRegionAvail().x - 2.0f * 8.0f * s) / 3.0f;
		const ImVec2 btn(cell, 48.0f * s);
		const char* labels[12] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "<", "0", "OK" };
		for (int i = 0; i < 12; ++i) {
			if (i % 3 != 0) ImGui::SameLine();
			ImGui::PushID(i);
			const bool pressed = ImGui::Button(labels[i], btn);
			if (i == 4 && ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(-1);
			ImGui::PopID();
			if (!pressed) continue;
			if (i == 9) { if (hooks.backspace) hooks.backspace(); }
			else if (i == 11) { if (hooks.submit) hooks.submit(); }
			else if (hooks.press) hooks.press(labels[i][0]);
		}
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Text, dim);
		ImGui::TextUnformatted(gamepadHints ? "Cruceta: moverse   Cruz: pulsar   Circulo: cerrar"
			: "0-9 teclado   Retroceso: borrar   Intro: aceptar   Esc: cerrar");
		ImGui::PopStyleColor();
	}
	ImGui::End();
	ImGui::PopStyleVar(3);
	ImGui::PopStyleColor(6);
}

} // namespace runtimeui
