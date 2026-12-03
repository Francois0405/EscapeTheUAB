#include "src/ui/DebugPanelsInternal.h"

#include "imgui.h"

#include "src/gameplay/player/FpsMovement.h"
#include "src/physics/PhysicsWorld.h"

namespace runtimeui::debugpanels
{
	void DrawGeneral(const DebugPanelsContext& context)
	{
		ImGui::SeparatorText("Movil de primera persona");
		ImGui::Checkbox("Mostrar movil", &context.showPhone);
		ImGui::DragFloat3("Posicion (m)", &context.phonePosition.x, 0.01f, 0.0f, 0.0f, "%.3f");
		ImGui::DragFloat3("Rotacion (grados)", &context.phoneRotation.x, 0.1f, 0.0f, 0.0f, "%.1f");
		ImGui::SliderFloat("Escala", &context.phoneScale, 0.02f, 0.40f, "%.3f");
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::TextUnformatted("Escala visual del movil en primera persona.");
			ImGui::EndTooltip();
		}
		ImGui::SliderFloat("Balanceo en reposo", &context.idleIntensity, 0.0f, 0.02f, "%.4f");
		ImGui::SliderFloat("Balanceo al caminar", &context.walkingIntensity, 0.0f, 0.08f, "%.3f");
		ImGui::SliderFloat("Balanceo del raton", &context.mouseIntensity, 0.0f, 0.003f, "%.4f");

		ImGui::Spacing();
		ImGui::SeparatorText("Movimiento FPS");
		fps::MovementParameters& movement = context.movement.parametros;
		fps::BobParameters& sway = context.cameraSway.parametros;
		ImGui::Text("Estamina: %.1f / %.1f%s", context.movement.StaminaValue(), movement.maxStamina,
			context.movement.IsExhausted() ? "  (AGOTADA)" :
			(context.movement.IsSprinting() ? "  (CORRIENDO)" : ""));
		ImGui::Text("Velocidad: %.2f m/s | agachado: %.0f %% | suelo: %s",
			context.movement.VelocityValue(), context.physicsWorld.CrouchFraction() * 100.0f,
			context.physicsWorld.IsPlayerGrounded() ? "si" : "no");
		ImGui::Checkbox("Mostrar porcentaje de estamina", &context.showStaminaPercent);
		if (ImGui::Button("Restablecer estamina")) context.movement.Reset();
		const char* fpsModes[] = { "Oculto", "FPS normal", "FPS avanzado" };
		int fpsMode = static_cast<int>(context.fpsOverlayMode);
		if (ImGui::Combo("Contador de rendimiento", &fpsMode, fpsModes, IM_ARRAYSIZE(fpsModes)))
			context.fpsOverlayMode = static_cast<runtimeui::FpsOverlayMode>(fpsMode);
		ImGui::TextDisabled("F9 recorre oculto, FPS normal y FPS avanzado durante el juego.");
		ImGui::Checkbox("Usar frustum culling", &context.optimizedRendering);
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::TextUnformatted("Descarta objetos fuera de la vista para reducir trabajo de renderizado.");
			ImGui::EndTooltip();
		}

		ImGui::Spacing();
		ImGui::SeparatorText("Velocidad y estamina");
		ImGui::SliderFloat("Caminar (m/s)", &movement.walkSpeed, 0.5f, 6.0f, "%.2f");
		ImGui::SliderFloat("Agachado (m/s)", &movement.crouchSpeed, 0.3f, 4.0f, "%.2f");
		ImGui::SliderFloat("Sprint (m/s)", &movement.sprintSpeed, 1.0f, 9.0f, "%.2f");
		ImGui::SliderFloat("Suavizado de velocidad", &movement.velocitySmoothing, 1.0f, 30.0f, "%.1f");
		ImGui::SliderFloat("Estamina maxima", &movement.maxStamina, 10.0f, 300.0f, "%.0f");
		ImGui::SliderFloat("Consumo de estamina (/s)", &movement.drainPerSecond, 1.0f, 100.0f, "%.1f");
		ImGui::SliderFloat("Recuperacion de estamina (/s)", &movement.recoveryPerSecond, 1.0f, 100.0f, "%.1f");
		ImGui::SliderFloat("Retardo de recuperacion (s)", &movement.retardoRecuperacion, 0.0f, 5.0f, "%.2f");
		ImGui::SliderFloat("Minimo tras agotarse", &movement.minimoTrasAgotarse, 0.0f, 100.0f, "%.0f");

		ImGui::Spacing();
		ImGui::SeparatorText("Balanceo de camara");
		ImGui::SliderFloat("Intensidad global", &sway.multiplicador, 0.0f, 3.0f, "%.2f");
		ImGui::SliderFloat("Amplitud al caminar (m)", &sway.amplitudCaminar, 0.0f, 0.05f, "%.4f");
		ImGui::SliderFloat("Amplitud al correr (m)", &sway.amplitudCorrer, 0.0f, 0.08f, "%.3f");
		ImGui::SliderFloat("Amplitud agachado (m)", &sway.amplitudAgachado, 0.0f, 0.03f, "%.4f");
		ImGui::SliderFloat("Desplazamiento lateral relativo", &sway.lateralRelativo, 0.0f, 1.5f, "%.2f");
		ImGui::SliderFloat("Zancada al caminar (m)", &sway.walkStride, 0.5f, 3.0f, "%.2f");
		ImGui::SliderFloat("Zancada al correr (m)", &sway.runStride, 0.5f, 4.0f, "%.2f");
		ImGui::SliderFloat("Amortiguacion al parar", &sway.salida, 1.0f, 20.0f, "%.1f");
		ImGui::Text("Fase: %.2f rad | peso: %.2f | delta: %.4f s",
			context.cameraSway.CurrentPhase(), context.cameraSway.WeightValue(), context.frameDeltaSeconds);
	}
}
