#include "src/ui/DebugPanelsInternal.h"

#include "imgui.h"

#include "src/rendering/RetroSettings.h"

namespace runtimeui::debugpanels
{
	void DrawGraphics(const DebugPanelsContext& context)
	{
		retro::Settings& settings = context.retroSettings;
		ImGui::SeparatorText("Estilo de imagen");
		const char* presets[] = { "Original", "Retro Cinematic", "PSX Classic (oficial)" };
		int preset = static_cast<int>(settings.preset);
		if (ImGui::Combo("Preset", &preset, presets, IM_ARRAYSIZE(presets)))
			retro::ApplyPreset(settings, static_cast<retro::Preset>(preset));
		if (settings.preset != retro::Preset::Original)
		{
			if (settings.modified)
				ImGui::TextDisabled("%s (ajustes modificados)", presets[static_cast<int>(settings.preset)]);
			if (ImGui::Button("Restaurar valores del preset"))
				retro::ApplyPreset(settings, settings.preset);
		}

		ImGui::Spacing();
		ImGui::SeparatorText("Renderizado retro");
		bool changed = false;
		const int heights[] = { 360, 480, 540, 720 };
		const char* heightNames[] = { "360p", "480p", "540p", "720p" };
		int height = 0;
		for (int i = 0; i < IM_ARRAYSIZE(heights); ++i)
			if (heights[i] == settings.internalHeight) height = i;
		if (ImGui::Combo("Resolucion interna", &height, heightNames, IM_ARRAYSIZE(heightNames)))
		{
			settings.internalHeight = heights[height];
			changed = true;
		}
		changed |= ImGui::SliderInt("Bits por canal", &settings.bitsPerChannel, 3, 8);

		const char* ditherModes[] = { "Desactivado", "Monocromatico", "Cromatico" };
		int dither = static_cast<int>(settings.dither);
		if (ImGui::Combo("Dithering", &dither, ditherModes, IM_ARRAYSIZE(ditherModes)))
		{
			settings.dither = static_cast<retro::DitherMode>(dither);
			changed = true;
		}
		const char* patterns[] = { "Bayer 4x4", "Bayer 8x8", "Ruido espacial" };
		int pattern = static_cast<int>(settings.pattern);
		if (ImGui::Combo("Patron de dithering", &pattern, patterns, IM_ARRAYSIZE(patterns)))
		{
			settings.pattern = static_cast<retro::Pattern>(pattern);
			changed = true;
		}
		changed |= ImGui::SliderFloat("Intensidad de dithering", &settings.ditherStrength, 0.0f, 1.5f, "%.2f");
		changed |= ImGui::SliderFloat("Saturacion", &settings.saturation, 0.5f, 1.5f, "%.2f");
		changed |= ImGui::SliderFloat("Contraste", &settings.contrast, 0.8f, 1.3f, "%.2f");
		changed |= ImGui::SliderFloat("Exposicion (EV)", &settings.exposureEV, -1.0f, 1.0f, "%.2f");
		changed |= ImGui::SliderFloat("Granulado", &settings.grain, 0.0f, 0.03f, "%.3f");
		changed |= ImGui::SliderFloat("Viñeta", &settings.vignette, 0.0f, 0.10f, "%.2f");
		changed |= ImGui::SliderFloat("Tono frio / calido", &settings.grading, 0.0f, 0.15f, "%.2f");
		changed |= ImGui::SliderFloat("Densidad de niebla", &settings.fogDensity, 0.0f, 0.08f, "%.3f");
		changed |= ImGui::Checkbox("Texturas de entorno nearest", &settings.nearestTextures);
		if (changed) settings.modified = true;
		retro::Sanitize(settings);

		ImGui::Spacing();
		ImGui::SeparatorText("Efectos y HUD");
		ImGui::Checkbox("Halo selectivo de luminarias (experimental)", &settings.lampBloom);
		ImGui::Checkbox("Polvo ambiental (escritorio)", &settings.dustParticles);
		if (settings.dustParticles)
			ImGui::SliderInt("Presupuesto de particulas", &settings.dustBudget, 0, 256);
		ImGui::Checkbox("HUD retro (estamina circular y carga)", &settings.retroHudEnabled);
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::TextUnformatted("Desactivado: muestra la barra de estamina y el indicador clasicos.");
			ImGui::EndTooltip();
		}
		retro::Sanitize(settings);

		ImGui::Spacing();
		ImGui::SeparatorText("Subtitulos y presentacion");
		ImGui::Checkbox("Subtitulos", &settings.subtitles);
		ImGui::Checkbox("Subtitulos grandes (32 px a 1080p)", &settings.largeSubtitles);
		ImGui::Checkbox("Describir sonidos", &settings.soundCaptions);
		ImGui::Checkbox("Mostrar textos sin verificar", &settings.unverifiedSubtitles);
		ImGui::Checkbox("Objeto sostenido en primera persona", &settings.heldViewModel);
		ImGui::Checkbox("Aviso al agarrar", &settings.pickupNotice);
		ImGui::TextDisabled("Los efectos retro no afectan a F2, OpenXR ni al editor.");

		ImGui::Spacing();
		ImGui::SeparatorText("Diagnostico de iluminacion");
		const char* lightingModes[] = { "Final", "Ambiental", "Directa", "Indirecta", "Normales", "Albedo" };
		ImGui::Combo("Vista de iluminacion", &context.lightingView,
			lightingModes, IM_ARRAYSIZE(lightingModes));
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::TextUnformatted("Solo afecta al shader Phong. Selecciona Final para volver al aspecto normal.");
			ImGui::EndTooltip();
		}
	}
}
