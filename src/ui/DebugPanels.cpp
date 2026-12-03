#include "src/ui/RuntimeUi.h"

#include <algorithm>

#include "imgui.h"

#include "src/ui/DebugPanelsInternal.h"

namespace runtimeui
{
namespace
{
	bool BeginDebugTab(const char* label, const char* id)
	{
		if (!ImGui::BeginTabItem(label)) return false;
		ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_AlwaysVerticalScrollbar);
		return true;
	}

	void EndDebugTab()
	{
		ImGui::EndChild();
		ImGui::EndTabItem();
	}

	void ApplyDebugStyle()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 3.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 2.0f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(24, 25, 27, 245));
		ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(14, 15, 17, 255));
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(20, 21, 23, 255));
		ImGui::PushStyleColor(ImGuiCol_Tab, IM_COL32(43, 44, 46, 255));
		ImGui::PushStyleColor(ImGuiCol_TabHovered, IM_COL32(74, 75, 77, 255));
		ImGui::PushStyleColor(ImGuiCol_TabActive, IM_COL32(92, 93, 95, 255));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(232, 232, 228, 255));
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(28, 29, 30, 255));
		ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(102, 103, 104, 255));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(211, 211, 207, 255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(194, 195, 191, 255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(178, 179, 175, 255));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(91, 92, 91, 120));
		ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(201, 202, 198, 255));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(185, 186, 182, 255));
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(171, 172, 168, 255));
	}

	void RemoveDebugStyle()
	{
		ImGui::PopStyleColor(16);
		ImGui::PopStyleVar(4);
	}
}

void DrawDebugPanels(const DebugPanelsContext& context)
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	const float width = std::clamp(viewport->WorkSize.x * 0.62f, 480.0f, 880.0f);
	const float height = std::clamp(viewport->WorkSize.y * 0.82f, 360.0f, 760.0f);
	const float boundedWidth = std::min(width, viewport->WorkSize.x);
	const float boundedHeight = std::min(height, viewport->WorkSize.y);
	const ImVec2 position(viewport->WorkPos.x + 14.0f, viewport->WorkPos.y + 14.0f);
	const ImVec2 size(std::max(320.0f, boundedWidth - 28.0f),
		std::max(260.0f, boundedHeight - 28.0f));

	ApplyDebugStyle();
	ImGui::SetNextWindowPos(position, ImGuiCond_Always);
	ImGui::SetNextWindowSize(size, ImGuiCond_Always);
	const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoSavedSettings;
	if (ImGui::Begin("ESCAPETHEUAB  /  HERRAMIENTAS DE DESARROLLO", nullptr, windowFlags))
	{
		ImGui::TextDisabled("DIAGNOSTICO DE SESION");
		ImGui::SameLine(ImGui::GetWindowWidth() - 112.0f);
		ImGui::TextDisabled("F1  CERRAR");
		ImGui::Separator();

		if (ImGui::BeginTabBar("##debug-tabs"))
		{
			if (BeginDebugTab("General", "##debug-general"))
			{
				debugpanels::DrawGeneral(context);
				EndDebugTab();
			}
			if (BeginDebugTab("Fisica", "##debug-physics"))
			{
				debugpanels::DrawPhysics(context);
				EndDebugTab();
			}
			if (BeginDebugTab("Escena y objetos", "##debug-scene"))
			{
				debugpanels::DrawScene(context);
				EndDebugTab();
			}
			if (BeginDebugTab("Graficos", "##debug-graphics"))
			{
				debugpanels::DrawGraphics(context);
				EndDebugTab();
			}
			if (BeginDebugTab("Personajes y gameplay", "##debug-gameplay"))
			{
				debugpanels::DrawGameplay(context);
				EndDebugTab();
			}
			if (BeginDebugTab("Diagnostico", "##debug-diagnostics"))
			{
				debugpanels::DrawDiagnostics(context);
				EndDebugTab();
			}
			if (BeginDebugTab("Herramientas", "##debug-tools"))
			{
				debugpanels::DrawTools(context);
				EndDebugTab();
			}
			ImGui::EndTabBar();
		}
	}
	ImGui::End();
	RemoveDebugStyle();
}
}
