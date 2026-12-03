#include "src/ui/DebugPanelsInternal.h"

#include "imgui.h"

namespace runtimeui::debugpanels
{
	void DrawTools(const DebugPanelsContext& context)
	{
		ImGui::SeparatorText("EntornVGI");
		ImGui::TextWrapped("Controles de la herramienta academica integrada; la interfaz se dibuja dentro de esta pestaña.");
		context.drawVgiTools();

		ImGui::Spacing();
		ImGui::SeparatorText("Estado de la interfaz");
		ImGui::Text("Dear ImGui: %s (%d)", IMGUI_VERSION, IMGUI_VERSION_NUM);
		ImGui::Text("Frame: %.3f ms | %.1f FPS", 1000.0f / ImGui::GetIO().Framerate,
			ImGui::GetIO().Framerate);
		ImGui::TextDisabled("Las ventanas Demo, Another Window y Status Menu eran ejemplos heredados, no herramientas del juego.");
	}
}
