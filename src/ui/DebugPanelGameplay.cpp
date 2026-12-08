#include "src/gameplay/run/RunClock.h"
#include "src/ui/DebugPanelsInternal.h"

#include <algorithm>
#include <filesystem>

#include "imgui.h"

#include "src/audio/SubtitleManager.h"
#include "src/gameplay/hirity/HiritiAnimation.h"

namespace runtimeui::debugpanels
{
	void DrawGameplay(const DebugPanelsContext& context)
	{
		ImGui::SeparatorText("Hirity: mirada y seguimiento");
		ImGui::Checkbox("Mirar al jugador", &context.hirityAnimator.GazeEnabled());
		ImGui::SliderFloat("Velocidad de mirada", &context.hirityAnimator.GazeSpeed(), 0.1f, 10.0f, "%.1f");
		if (context.hirityAnimator.GazeTargetPeer() == 0xffff)
			ImGui::Text("Objetivo visual: jugador local (%s)",
				context.hirityAnimator.GazeTargetAvailable() ? "disponible" : "no disponible");
		else
			ImGui::Text("Objetivo visual: peer %u (%s)",
				static_cast<unsigned>(context.hirityAnimator.GazeTargetPeer()),
				context.hirityAnimator.GazeTargetAvailable() ? "disponible" : "no disponible");
		ImGui::Text("Seguimiento: %s", context.hiritiFollowEnabled ? "activo" : "inactivo");
		ImGui::SliderFloat("Distancia de parada (m)", &context.hiritiStopDistance, 1.0f, 3.0f, "%.2f");
		ImGui::SliderFloat("Velocidad maxima (m/s)", &context.hiritiMaxSpeed, 0.5f, 4.0f, "%.2f");
		ImGui::Checkbox("Expresiones automaticas", &context.hirityAnimator.AutomaticExpressions());

		constexpr const char* faceNames[] = {
			"Enfadado", "Asustado / dolor", "Concentrado", "Variante facial 03",
			"Inquietante", "Variante facial 05", "Variante facial 06", "Variante facial 07",
			"Variante facial 08", "Aburrido", "Neutral", "Triste", "Alegre / hablando"
		};
		constexpr int faceIndices[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
		int selectedFace = context.hirityAnimator.FaceVariant();
		const char* currentFace = selectedFace >= 0 && selectedFace < IM_ARRAYSIZE(faceNames)
			? faceNames[selectedFace] : "Desconocida";
		if (ImGui::BeginCombo("Expresion local", currentFace))
		{
			for (int i = 0; i < IM_ARRAYSIZE(faceNames); ++i)
			{
				const bool selected = selectedFace == faceIndices[i];
				if (ImGui::Selectable(faceNames[i], selected))
				{
					context.hirityAnimator.AutomaticExpressions() = false;
					context.hirityAnimator.SetFaceVariant(faceIndices[i]);
				}
				if (selected) ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
		ImGui::TextDisabled("Si falta un modelo facial, se conserva Hiriti.obj como alternativa.");

		ImGui::Spacing();
		ImGui::SeparatorText("Sonido y dialogos");
		ImGui::Checkbox("Sonidos ambientales", &context.hirityAmbientEnabled);
		ImGui::SliderFloat("Volumen de voz", &context.hirityVoiceVolume, 0.0f, 1.0f, "%.2f");
		ImGui::SliderFloat("Intervalo ambiental (s)", &context.hirityAmbientInterval, 90.0f, 180.0f, "%.0f");
		const auto dialogues = context.hirityDialogues.DialogueLines();
		static int selectedDialogue = 0;
		if (!dialogues.empty())
		{
			selectedDialogue = std::clamp(selectedDialogue, 0, static_cast<int>(dialogues.size()) - 1);
			if (ImGui::BeginCombo("Frase", dialogues[selectedDialogue].id.c_str()))
			{
				for (int i = 0; i < static_cast<int>(dialogues.size()); ++i)
				{
					const bool selected = selectedDialogue == i;
					if (ImGui::Selectable(dialogues[i].id.c_str(), selected)) selectedDialogue = i;
					if (selected) ImGui::SetItemDefaultFocus();
				}
				ImGui::EndCombo();
			}
			ImGui::TextWrapped("%s", dialogues[selectedDialogue].text.c_str());
			std::error_code error;
			ImGui::Text("Grabacion: %s",
				std::filesystem::is_regular_file(dialogues[selectedDialogue].audio, error) ? "disponible" : "pendiente");
			if (ImGui::Button("Previsualizar frase"))
			{
				context.hirityAnimator.AutomaticExpressions() = true;
				context.triggerHirityDialogue(dialogues[selectedDialogue].id, true);
			}
		}
		if (ImGui::Button("Reiniciar historial de dialogos"))
			context.resetHirityDialogue();

		ImGui::Spacing();
		ImGui::SeparatorText("Tutorial y cordura");
		if (ImGui::Button("Reiniciar tutorial")) context.resetTutorial();
		if (context.runClock) {
			ImGui::Text("Tiempo de partida: %s / objetivo 10:00", context.runClock->Text().c_str());
			if (context.runClock->KeySplit() >= 0.0)
				ImGui::Text("Primera llave: %s", game::run::Clock::Format(context.runClock->KeySplit()).c_str());
		}
		if (context.finishRehearsal && ImGui::Button("Finalizar cronometro de ensayo"))
			context.finishRehearsal();
		if (context.canPreviewResult && context.previewResult) {
			ImGui::SeparatorText("Resultado de partida (Developer)");
			ImGui::BeginDisabled(!context.canPreviewResult());
			if (ImGui::Button("Probar victoria")) context.previewResult(true);
			ImGui::SameLine();
			if (ImGui::Button("Probar derrota")) context.previewResult(false);
			ImGui::EndDisabled();
			ImGui::TextWrapped("Vista de ensayo: no desbloquea puertas ni resuelve puzles.");
		}
		ImGui::SliderFloat("Duracion de cordura (s)", &context.sanityDegradationDurationSeconds,
			10.0f, 3600.0f, "%.0f");
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::TextUnformatted("Tiempo total configurado para que la cordura llegue a cero.");
			ImGui::EndTooltip();
		}
	}
}
