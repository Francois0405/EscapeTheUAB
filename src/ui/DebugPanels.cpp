#include "src/ui/RuntimeUi.h"

#include <algorithm>

#include "imgui.h"

#include "src/ui/DebugPanelsInternal.h"
#include "src/ui/StudioPanels.h"

namespace runtimeui
{
namespace
{
	bool BeginDebugTab(const char* label, const char* id)
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(245, 247, 249, 255));
		const bool opened = ImGui::BeginTabItem(label);
		ImGui::PopStyleColor();
		if (!opened) return false;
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
		ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(62, 65, 69, 255));
		ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(36, 39, 43, 255));
		ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(45, 48, 52, 255));
		ImGui::PushStyleColor(ImGuiCol_Tab, IM_COL32(43, 46, 50, 255));
		ImGui::PushStyleColor(ImGuiCol_TabHovered, IM_COL32(91, 97, 104, 255));
		ImGui::PushStyleColor(ImGuiCol_TabActive, IM_COL32(77, 83, 90, 255));
		ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(192, 196, 200, 255));
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(28, 29, 30, 255));
		ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(76, 80, 84, 255));
		ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(229, 232, 235, 255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(246, 247, 248, 255));
		ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(210, 216, 221, 255));
		ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(75, 80, 84, 210));
		ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(163, 169, 175, 255));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(143, 151, 159, 255));
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, IM_COL32(123, 132, 141, 255));
		ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(150, 157, 164, 255));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(128, 137, 145, 255));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(108, 117, 125, 255));
		ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(28, 35, 40, 255));
		ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(85, 94, 102, 255));
		ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(48, 57, 65, 255));
	}

	void RemoveDebugStyle()
	{
		ImGui::PopStyleColor(22);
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
	ImGui::SetNextWindowPos(position, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(360, 260), viewport->WorkSize);
	const ImGuiWindowFlags windowFlags = ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoSavedSettings;
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(245, 247, 249, 255));
	const bool visible = ImGui::Begin("ESCAPETHEUAB  /  HERRAMIENTAS DE DESARROLLO", nullptr, windowFlags);
	ImGui::PopStyleColor();
	if (visible)
	{
		ImGui::TextDisabled("DIAGNOSTICO DE SESION");
		ImGui::SameLine(ImGui::GetWindowWidth() - 112.0f);
		ImGui::TextDisabled("F1  CERRAR");
		ImGui::Separator();

		if (ImGui::BeginTabBar("##debug-tabs"))
		{
			if (BeginDebugTab("Audio", "##studio-audio"))
            {
                DrawAudioStudio(context); EndDebugTab();
            }
            if (BeginDebugTab("Animaciones", "##studio-animation"))
            {
                DrawAnimationStudio(context); EndDebugTab();
            }
            if (BeginDebugTab("Developer", "##studio-developer"))
            {
                DrawDeveloperStudio(context); EndDebugTab();
            }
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
