#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/VrState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/render/RetroCapture.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <vector>

namespace
{
	constexpr int kWarmup = 120;    // fotogramas sin medir tras cambiar de fase
	constexpr int kMeasured = 300;
	constexpr int kGpuDrain = 4;

	// width/height 0: la ventana no se toca. fog < 0: la del preset. charge < 0: sin agarrar.
	struct Phase { const char* name; retro::Preset preset; bool viewModel; bool stereo; float fog;
		GameState state; int width; int height; float charge; };
	constexpr retro::Preset kOriginal = retro::Preset::Original;
	constexpr retro::Preset kCinematic = retro::Preset::Cinematic;
	constexpr retro::Preset kOfficial = retro::Preset::PsxClassic;
	constexpr float kFull = game::interaction::kMaxThrowChargeSeconds;
	constexpr Phase kPhases[] = {
		{ "official", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, -1.0f },
		{ "original", kOriginal, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, -1.0f },
		{ "cinematic", kCinematic, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, -1.0f },
		{ "official_no_fog", kOfficial, false, false, 0.0f, GAME_STATE_PLAYING, 0, 0, -1.0f },
		{ "charge_025", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, 0.25f * kFull },
		{ "charge_050", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, 0.50f * kFull },
		{ "charge_075", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, 0.75f * kFull },
		{ "charge_100", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 0, 0, kFull },
		{ "held_viewmodel_subtitle", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 0, 0, 0.70f * kFull },
		{ "f2_stereo", kOfficial, false, true, -1.0f, GAME_STATE_PLAYING, 0, 0, -1.0f },
		{ "resize_1280x720", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1280, 720, 0.50f * kFull },
		{ "resize_2560x1080", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 2560, 1080, -1.0f },
		{ "resize_800x900", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 800, 900, -1.0f },
		{ "pause", kOfficial, false, false, -1.0f, GAME_STATE_PAUSED, 1280, 720, -1.0f },
		{ "main_menu", kOfficial, false, false, -1.0f, GAME_STATE_MAIN_MENU, 0, 0, -1.0f },
	};
	constexpr int kPhaseCount = static_cast<int>(sizeof(kPhases) / sizeof(kPhases[0]));

	int phase = 0;
	int frame = 0;
	int grabbed = -1;
	double lastTime = 0.0;
	bool singlePhase = false;
	bool phaseSelectionResolved = false;
	bool captureCeilingAim = false;
	std::vector<double> cpuSamples, sceneCpuSamples, postCpuSamples, drawCallSamples, gpuSceneSamples, gpuPostSamples, gpuDustSamples;
	std::ofstream csv;

	const std::filesystem::path& captureDirectory()
	{
		static const std::filesystem::path carpeta = []
		{
			const char* valor = std::getenv("ENTORNVGI_RETRO_CAPTURE");
			return std::filesystem::path(valor ? valor : "");
		}();
		return carpeta;
	}

	double percentile(std::vector<double> values, double p)
	{
		if (values.empty()) return 0.0;
		std::sort(values.begin(), values.end());
		const auto index = static_cast<std::size_t>(std::ceil(p * values.size())) - 1;
		return values[(std::min)(index, values.size() - 1)];
	}

	void selectRequestedPhase()
	{
		if (phaseSelectionResolved) return;
		phaseSelectionResolved = true;
		const char* requested = std::getenv("ENTORNVGI_RETRO_CAPTURE_PHASE");
		if (!requested || !*requested) return;
		if (std::string(requested) == "ceiling_flashlight")
		{
			phase = 0;
			singlePhase = true;
			captureCeilingAim = true;
			return;
		}
		for (int i = 0; i < kPhaseCount; ++i)
			if (std::string(requested) == kPhases[i].name) { phase = i; singlePhase = true; return; }
		std::cerr << "Fase de captura desconocida: " << requested << '\n';
		phase = kPhaseCount;
	}

	const char* presetName(retro::Preset preset)
	{
		switch (preset)
		{
		case retro::Preset::Original: return "Original";
		case retro::Preset::Cinematic: return "Retro Cinematic";
		case retro::Preset::PsxClassic: return "PSX Classic";
		}
		return "unknown";
	}

	// Coloca un objeto dinamico (no Hiriti) en la mano y lo agarra.
	void grabSomething()
	{
		glm::vec3 origen(0.0f), direccion(0.0f);
		gazeOriginAndDirection(origen, direccion);
		const glm::vec3 destino = physics::PhysicsScene::GrabDestination(origen, direccion);
		for (std::size_t i = 0; i < sceneObjects.size(); ++i)
		{
			const SceneObject& objeto = sceneObjects[i];
			if (objeto.id == "hiriti" || !objeto.fisica.presente ||
				objeto.fisica.tipo != physics::BodyType::Dynamic) continue;
			if (!physicsScene->TeleportDynamicObject(static_cast<int>(i), destino)) continue;
			grabbed = physicsScene->TryGrab(origen, glm::normalize(destino - origen));
			if (grabbed >= 0) return;
		}
	}
}

bool retroCaptureEnabled() { return !captureDirectory().empty(); }
bool retroCaptureFreezesWorld() { return retroCaptureEnabled(); }

void retroCaptureBeforeUi(GLFWwindow* window)
{
	if (!retroCaptureEnabled()) return;
	selectRequestedPhase();
	if (phase >= kPhaseCount) { glfwSetWindowShouldClose(window, GLFW_TRUE); return; }
	const Phase& actual = kPhases[phase];
	if (frame == 0)
	{
		if (phase == 0)
		{
			std::error_code error;
			std::filesystem::create_directories(captureDirectory(), error);
			csv.open(captureDirectory() / "metricas.csv", std::ios::trunc);
			csv << "fase,ancho_ventana,alto_ventana,ancho_interno,alto_interno,cpu_muestras,cpu_mediana_ms,cpu_p95_ms,fps_mediana,cpu_escena_mediana_ms,cpu_post_mediana_ms,draw_calls_mediana,gpu_escena_muestras,gpu_escena_mediana_ms,gpu_escena_p95_ms,gpu_post_muestras,gpu_post_mediana_ms,gpu_post_p95_ms,gpu_polvo_muestras,gpu_polvo_mediana_ms,gpu_polvo_p95_ms,preset,bloom_luminarias,polvo,particulas_max,vsync,simulacion_pausada,escena,cam_x,cam_y,cam_z,dir_x,dir_y,dir_z,fov,luces_escena,gl_error,renderer\n";
			audioManager.setMasterVolume(0.0f);
			glfwSwapInterval(0);   // con vsync todos los presets medirian lo mismo
			renderMetrics::enabled = true;
		}
		currentGameState = actual.state;
		if (activeSceneSpawn.presente)
		{
			placeCameraAtSpawn(activeSceneSpawn);
			physicsWorld.TeleportPlayer(activeSceneSpawn.pies);
			physicsWorld.SetPlayerVelocity(glm::vec3(0.0f));
		}
		if (captureCeilingAim)
		{
			// Inclina la mirada hacia una zona alta del techo manteniendo un vector vertical estable.
			n[0] = opvN.x;
			n[1] = opvN.y + 1.0;
			n[2] = opvN.z + 0.60;
			phoneFlashlightEnabled = true;
			showPhone = true;
		}
		cameraBob.Reset();
		mouseDeltaX = mouseDeltaY = 0.0;
		physicsWorld.SetPaused(true);
		showNetworkPanel = false;   // los paneles F4 taparian la comparacion
		if (actual.width > 0)
		{
			glfwRestoreWindow(window);
			glfwSetWindowSize(window, actual.width, actual.height);
		}
		else
		{
			glfwRestoreWindow(window);
			glfwSetWindowSize(window, 1280, 720);
		}
		retro::ApplyPreset(retroSettings, actual.preset);
		if (actual.fog >= 0.0f) retroSettings.fogDensity = actual.fog;
		retroSettings.heldViewModel = actual.viewModel;
		if (const char* bloom = std::getenv("ENTORNVGI_RETRO_BLOOM"))
			retroSettings.lampBloom = std::string(bloom) == "1";
		if (const char* dust = std::getenv("ENTORNVGI_RETRO_DUST"))
			retroSettings.dustParticles = std::string(dust) == "1";
		stereoTestMode = actual.stereo;
		if (actual.charge >= 0.0f) grabSomething();
		else if (physicsScene->HasGrab()) physicsScene->ReleaseGrab();
	}
	if (actual.charge >= 0.0f)
	{
		// La carga se fija por fase; en la del viewmodel suena ademas un dialogo real (en silencio).
		throwChargeActive = physicsScene->HasGrab();
		throwChargeTime = actual.charge;
		if (actual.viewModel && frame == kWarmup + kMeasured - 3)
			playHiritiSoundCue("assets/audio/hirity/story/agarrame.ogg", 1.0f);
	}
	else throwChargeActive = false;
}

void retroCaptureAfterUi(GLFWwindow* window)
{
	if (!retroCaptureEnabled() || phase >= kPhaseCount) return;
	const double ahora = glfwGetTime();
	if (frame > kWarmup && frame <= kWarmup + kMeasured)
	{
		cpuSamples.push_back((ahora - lastTime) * 1000.0);
		sceneCpuSamples.push_back(renderMetrics::escenaMs);
		postCpuSamples.push_back(renderMetrics::retroPostMs);
		drawCallSamples.push_back(static_cast<double>(renderMetrics::drawCalls));
		if (gpuSceneSampleFresh && lastGpuMs > 0.0) gpuSceneSamples.push_back(lastGpuMs);
		if (gpuPostSampleFresh && lastGpuPostMs > 0.0) gpuPostSamples.push_back(lastGpuPostMs);
		if (gpuDustSampleFresh && lastGpuDustMs > 0.0) gpuDustSamples.push_back(lastGpuDustMs);
	}
	lastTime = ahora;
	if (++frame <= kWarmup + kMeasured + kGpuDrain) return;

	int ancho = 0, alto = 0;
	glfwGetFramebufferSize(window, &ancho, &alto);
	const Phase& actual = kPhases[phase];
	const retro::Size interna = retro::InternalSize(retroSettings,
		retro::IsActive(retroSettings, false, stereoTestMode, false), ancho, alto);
	const std::string captureName = captureCeilingAim ? "ceiling_flashlight" : actual.name;
	const std::string png = (captureDirectory() / (captureName + ".png")).string();
	SOIL_save_screenshot(png.c_str(), SOIL_SAVE_TYPE_PNG, 0, 0, ancho, alto);
	const double medianCpu = percentile(cpuSamples, 0.50);
	csv << captureName << ',' << ancho << ',' << alto << ',' << interna.width << ',' << interna.height << ','
		<< cpuSamples.size() << ',' << medianCpu << ',' << percentile(cpuSamples, 0.95) << ',' << (medianCpu > 0.0 ? 1000.0 / medianCpu : 0.0) << ','
		<< percentile(sceneCpuSamples, 0.50) << ',' << percentile(postCpuSamples, 0.50) << ',' << percentile(drawCallSamples, 0.50) << ','
		<< gpuSceneSamples.size() << ',' << percentile(gpuSceneSamples, 0.50) << ',' << percentile(gpuSceneSamples, 0.95) << ','
		<< gpuPostSamples.size() << ',' << percentile(gpuPostSamples, 0.50) << ',' << percentile(gpuPostSamples, 0.95) << ','
		<< gpuDustSamples.size() << ',' << percentile(gpuDustSamples, 0.50) << ',' << percentile(gpuDustSamples, 0.95) << ','
		<< presetName(actual.preset) << ',' << retroSettings.lampBloom << ',' << retroSettings.dustParticles << ',' << retroSettings.dustBudget << ",0,1," << activeSceneName << ',' << opvN.x << ',' << opvN.y << ',' << opvN.z << ','
		<< n[0] - opvN.x << ',' << n[1] - opvN.y << ',' << n[2] - opvN.z << ',' << OPV.R << ','
		<< std::count_if(sceneObjects.begin(), sceneObjects.end(), [](const SceneObject& object) { return object.luz.presente && object.luz.encendida; }) << ','
		<< glGetError() << ',' << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << '\n' << std::flush;

	frame = 0;
	cpuSamples.clear(); sceneCpuSamples.clear(); postCpuSamples.clear(); drawCallSamples.clear(); gpuSceneSamples.clear(); gpuPostSamples.clear(); gpuDustSamples.clear();
	if (singlePhase || ++phase >= kPhaseCount) glfwSetWindowShouldClose(window, GLFW_TRUE);
}
