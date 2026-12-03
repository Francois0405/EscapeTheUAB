#include "src/ui/DebugPanelsInternal.h"

#include "imgui.h"

#include "src/animation/DoorAnimation.h"
#include "src/animation/GlbAnimatedObjects.h"
#include "src/networking/replication/NetGame.h"

namespace runtimeui::debugpanels
{
	void DrawScene(const DebugPanelsContext& context)
	{
		ImGui::SeparatorText("Puerta de demostracion");
		if (ImGui::Button("Iniciar demostracion de puerta")) context.startDoorDemo();
		ImGui::Text("Tiempo: %.2f / %.2f s", context.doorDemoPlayer.tiempo,
			context.doorDemoPlayer.duracion);
		ImGui::Text("Angulo: %.1f grados", context.doorDemoAngle);
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::TextUnformatted("La demostracion aplica la animacion de puerta de prueba.");
			ImGui::EndTooltip();
		}

		ImGui::Spacing();
		ImGui::SeparatorText("Objetos animados GLB");
		if (context.animatedObjects.objetos.empty())
			ImGui::TextUnformatted("No hay objetos animados cargados.");
		for (glb::AnimatedObject& object : context.animatedObjects.objetos)
		{
			ImGui::PushID(object.id.c_str());
			ImGui::Text("%s", object.id.c_str());
			ImGui::SameLine();
			if (ImGui::Button("Reiniciar"))
				glb::BeginAnimation(object);
			ImGui::SameLine();
			if (ImGui::Button(object.estado == glb::DoorState::Closed ||
				object.estado == glb::DoorState::Closing ? "Abrir / invertir" : "Cerrar / invertir"))
			{
				if (!context.session.IsClient()) glb::ToggleDoor(object);
			}
			ImGui::Text("Estado: %s | %.2f / %.2f s", glb::NombreDelEstado(object.estado),
				object.reproductor.tiempo, object.reproductor.duracion);
			ImGui::PopID();
			ImGui::Separator();
		}
	}
}
