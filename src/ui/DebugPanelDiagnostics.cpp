#include "src/ui/DebugPanelsInternal.h"

#include "imgui.h"

#include "src/rendering/RenderMetrics.h"
#include "src/scene/LoadDiagnostics.h"
#include "src/scene/ObjTextureCache.h"

namespace runtimeui::debugpanels
{
	void DrawDiagnostics(const DebugPanelsContext& context)
	{
		ImGui::SeparatorText("Rendimiento por frame");
		ImGui::Checkbox("Instrumentacion de render", &renderMetrics::enabled);
		if (renderMetrics::enabled)
		{
			const double frameMs = renderMetrics::lastFrameMs;
			ImGui::Text("Frame actual: %.2f ms (%.1f FPS)", frameMs,
				frameMs > 0.0 ? 1000.0 / frameMs : 0.0);
			ImGui::Text("Frame P50 / P95 / P99: %.2f / %.2f / %.2f ms",
				renderMetrics::Percentile(0.50), renderMetrics::Percentile(0.95),
				renderMetrics::Percentile(0.99));
			ImGui::Text("Draw calls OBJ/GLB: %llu | visibles / descartados: %llu / %llu",
				renderMetrics::drawCalls, renderMetrics::visibles, renderMetrics::descartados);
			ImGui::Text("CPU escena: %.3f ms | oclusores: %.3f ms",
				renderMetrics::escenaMs, renderMetrics::oclusoresMs);
			ImGui::Text("CPU fisica: %.3f ms | animacion: %.3f ms | luces: %.3f ms",
				renderMetrics::fisicaMs, renderMetrics::animacionMs, renderMetrics::lucesMs);
			ImGui::Text("GPU escena (consulta retardada): %.3f ms", context.lastGpuMs);
		}
		else
		{
			ImGui::TextDisabled("Activa la instrumentacion para recopilar percentiles y contadores.");
		}

		ImGui::Spacing();
		ImGui::SeparatorText("Carga de escenas, modelos y texturas");
		const scene::load_diagnostics::Stats loadStats = scene::load_diagnostics::GetStats();
		const scene::objtextures::CacheStats textureStats = scene::objtextures::GetCacheStats();
		if (loadStats.sceneLoadAttempts == 0)
		{
			ImGui::TextUnformatted("Todavia no se ha cargado ninguna escena durante esta ejecucion.");
		}
		else
		{
			const scene::load_diagnostics::SceneLoadReport& last = loadStats.lastScene;
			ImGui::TextWrapped("Ultima escena: %s (%s)", last.path.c_str(),
				last.succeeded ? "correcta" : "fallida");
			ImGui::Text("Tiempo: %.3f ms | media: %.3f ms | intentos: %llu (correctos: %llu, fallidos: %llu)",
				last.elapsedMs,
				loadStats.totalSceneLoadMs / static_cast<double>(loadStats.sceneLoadAttempts),
				static_cast<unsigned long long>(loadStats.sceneLoadAttempts),
				static_cast<unsigned long long>(loadStats.sceneLoadSuccesses),
				static_cast<unsigned long long>(loadStats.sceneLoadFailures));
			ImGui::Text("Modelos OBJ en la ultima escena: solicitados %llu | cargados %llu | reutilizados %llu",
				static_cast<unsigned long long>(last.objRequests),
				static_cast<unsigned long long>(last.objLoads),
				static_cast<unsigned long long>(last.objReuses));
			ImGui::Text("Texturas: solicitadas %llu | cargas reales %llu | aciertos de cache %llu",
				static_cast<unsigned long long>(last.textureRequests),
				static_cast<unsigned long long>(last.textureLoads),
				static_cast<unsigned long long>(last.textureHits));
			ImGui::Text("Variantes Hirity cargadas en la ultima escena: %llu",
				static_cast<unsigned long long>(last.hirityVariantLoads));
		}

		std::size_t loadedVariants = 0;
		for (const scene::load_diagnostics::HirityVariantStats& variant : loadStats.hirityVariants)
			if (variant.successfulLoads > 0) ++loadedVariants;
		ImGui::Text("Variantes Hirity distintas cargadas: %zu / %zu | cargas acumuladas: %llu",
			loadedVariants, loadStats.hirityVariants.size(),
			static_cast<unsigned long long>(loadStats.hirityVariantLoads));
		ImGui::Text("Texturas OBJ/MTL activas: %zu | memoria estimada con mipmaps: %.2f MiB",
			textureStats.uniqueLoaded,
			static_cast<double>(textureStats.estimatedBytes) / (1024.0 * 1024.0));
		ImGui::TextWrapped("La memoria se estima a partir de dimensiones, formato y mipmaps; no es una medicion de memoria GPU.");
		if (ImGui::TreeNode("Tiempos de carga por variante Hirity"))
		{
			for (std::size_t i = 0; i < loadStats.hirityVariants.size(); ++i)
			{
				const scene::load_diagnostics::HirityVariantStats& variant = loadStats.hirityVariants[i];
				if (variant.attempts == 0) continue;
				ImGui::Text("Variante %02zu: ultima %.3f ms | total %.3f ms | cargas correctas %llu / %llu",
					i, variant.lastLoadMs, variant.totalLoadMs,
					static_cast<unsigned long long>(variant.successfulLoads),
					static_cast<unsigned long long>(variant.attempts));
			}
			ImGui::TreePop();
		}
	}
}
