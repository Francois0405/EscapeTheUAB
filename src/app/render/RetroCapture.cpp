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
#include <cstdio>
#include <cmath>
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
		GameState state; int width; int height; float charge;
		bool retroHud = false; float stamina = -1.0f; bool sprinting = false; };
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
		{ "resize_1920x1080", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f },
		{ "resize_800x900", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 800, 900, -1.0f },
		{ "pause", kOfficial, false, false, -1.0f, GAME_STATE_PAUSED, 1280, 720, -1.0f },
		{ "main_menu", kOfficial, false, false, -1.0f, GAME_STATE_MAIN_MENU, 0, 0, -1.0f },
		{ "classic_same_state", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.50f * kFull, false, 0.75f, false },
		{ "retro_charge_050", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.50f * kFull, true, 0.75f, false },
		{ "retro_stamina_full_idle", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 1.0f, false },
		{ "retro_sprint_full", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 1.0f, true },
		{ "retro_sprint_075", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 0.75f, true },
		{ "retro_sprint_050", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 0.50f, true },
		{ "retro_sprint_025", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 0.25f, true },
		{ "retro_exhausted", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 0.0f, false },
		{ "retro_recovery_partial", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 0.50f, false },
		{ "retro_recovery_full", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 1.0f, false },
		{ "retro_charge_000", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.00f * kFull, true, 0.75f, false },
		{ "retro_charge_025", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.25f * kFull, true, 0.75f, false },
		{ "retro_charge_075", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.75f * kFull, true, 0.75f, false },
		{ "retro_charge_100", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 1.00f * kFull, true, 0.75f, false },
		{ "retro_sprint_charge_simultaneous", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.50f * kFull, true, 0.75f, true },
		{ "retro_no_object_cancel_or_release", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, -1.0f, true, 0.75f, false },
		{ "retro_held_subtitle", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1920, 1080, 0.50f * kFull, true, 0.50f, false },
		{ "retro_held_subtitle_720p", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 1280, 720, 0.50f * kFull, true, 0.75f, true },
		{ "retro_held_subtitle_4k", kOfficial, true, false, -1.0f, GAME_STATE_PLAYING, 3840, 2160, 0.50f * kFull, true, 0.75f, true },
		{ "resize_3840x2160", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 3840, 2160, -1.0f },
		{ "resize_ultrawide_3440x1440", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 3440, 1440, -1.0f, true, 0.75f, false },
		{ "resize_narrow_600x900", kOfficial, false, false, -1.0f, GAME_STATE_PLAYING, 600, 900, -1.0f, true, 0.75f, false },
		{ "main_menu_720p", kOfficial, false, false, -1.0f, GAME_STATE_MAIN_MENU, 1280, 720, -1.0f },
		{ "main_menu_1080p", kOfficial, false, false, -1.0f, GAME_STATE_MAIN_MENU, 1920, 1080, -1.0f },
		{ "main_menu_1440p", kOfficial, false, false, -1.0f, GAME_STATE_MAIN_MENU, 2560, 1440, -1.0f },
		{ "main_menu_4k", kOfficial, false, false, -1.0f, GAME_STATE_MAIN_MENU, 3840, 2160, -1.0f },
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

	// Lighting benchmark: ENTORNVGI_BENCH_POSE="ex,ey,ez,dx,dy,dz" (eye and look direction, world metres).
	// Re-applied every frame: the player otherwise settles differently from run to run, which breaks A/B image diffs.
	void applyBenchPose()
	{
		const char* pose = std::getenv("ENTORNVGI_BENCH_POSE");
		if (!pose) return;
		float v[6]{};
		if (std::sscanf(pose, "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return;
		if (!std::isfinite(v[0] + v[1] + v[2] + v[3] + v[4] + v[5]) || (v[3] == 0.0f && v[4] == 0.0f && v[5] == 0.0f)) return;
		opvN.x = v[0]; opvN.y = v[1]; opvN.z = v[2];
		n[0] = v[0] + v[3]; n[1] = v[1] + v[4]; n[2] = v[2] + v[5];
		physicsWorld.TeleportPlayer(glm::vec3(v[0], v[1], v[2] - physicsWorld.PlayerEyeHeight()));
		physicsWorld.SetPlayerVelocity(glm::vec3(0.0f));
	}

	// Lighting benchmark: edit a lamp just before the capture, while the asynchronous re-bake cannot have landed yet.
	// ENTORNVGI_BENCH_LAMP_MOVE="object_id,dx,dy,dz" moves the lamp object; ENTORNVGI_BENCH_LAMP_OFF="object_id" switches it off;
	// ENTORNVGI_BENCH_LAMPS_DIM="factor" scales every lamp intensity (blackout / flicker). Applied once.
	void applyBenchLampEdit()
	{
		static bool done = false;
		if (done) return;
		done = true;
		const char* move = std::getenv("ENTORNVGI_BENCH_LAMP_MOVE");
		const char* off = std::getenv("ENTORNVGI_BENCH_LAMP_OFF");
		const char* dim = std::getenv("ENTORNVGI_BENCH_LAMPS_DIM");
		for (SceneObject& object : sceneObjects)
		{
			if (!object.luz.presente) continue;
			if (dim) object.luz.intensidad = std::max(0.05f, object.luz.intensidad * static_cast<float>(std::atof(dim)));
			if (off && object.id == off) object.luz.encendida = false;
			if (move)
			{
				char id[256]{}; float d[3]{};
				if (std::sscanf(move, "%255[^,],%f,%f,%f", id, &d[0], &d[1], &d[2]) == 4 && object.id == id)
					object.position += glm::vec3(d[0], d[1], d[2]);
			}
		}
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
		if (phase == 0 || !csv.is_open())   // single-phase runs (ENTORNVGI_RETRO_CAPTURE_PHASE) start at phase > 0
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
		applyBenchPose();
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
		retroSettings.retroHudEnabled = actual.retroHud;
		if (actual.fog >= 0.0f) retroSettings.fogDensity = actual.fog;
		retroSettings.heldViewModel = actual.viewModel;
		if (const char* bloom = std::getenv("ENTORNVGI_RETRO_BLOOM"))
			retroSettings.lampBloom = std::string(bloom) == "1";
		if (const char* dust = std::getenv("ENTORNVGI_RETRO_DUST"))
			retroSettings.dustParticles = std::string(dust) == "1";
		stereoTestMode = actual.stereo;
		// Captura opt-in de presentacion: mueve solo la camara, no el cuerpo de Hiriti.
		if (const char* variante = std::getenv("ENTORNVGI_HIRITY_CAPTURE_VARIANT"))
		{
			const int indice = std::clamp(std::atoi(variante), 0, 12);
			hiritiAnimator.AutomaticExpressions() = false;   // comparativa fija: el dialogo no cambia la variante
			hiritiAnimator.SetFaceVariant(indice);
			hiritiAnimator.DiscoverByInteraction();   // la mirada solo actua sobre un Hirity descubierto
			for (std::size_t i = 0; i < sceneObjects.size(); ++i)
			{
				if (sceneObjects[i].id != "hiriti") continue;
				glm::vec3 centro = sceneObjects[i].position;
				physicsScene->DynamicObjectPosition(static_cast<int>(i), centro);
				// Camara a 0,9 m por el primer lado libre (la escena del laberinto tiene paredes cerca de Hirity).
				glm::vec3 lado(0.0f, 1.0f, 0.0f);
				for (const glm::vec3& candidato : { glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0) })
					if (physicsScene->DynamicObjectObstacleDistanceOnRay(static_cast<int>(i), centro, candidato, 1.3f) >= 1.3f) { lado = candidato; break; }
				opvN.x = centro.x + lado.x * 0.9f; opvN.y = centro.y + lado.y * 0.9f; opvN.z = centro.z;
				n[0] = centro.x; n[1] = centro.y; n[2] = centro.z;
				physicsWorld.TeleportPlayer(glm::vec3(opvN.x, opvN.y, opvN.z - physicsWorld.PlayerEyeHeight()));
				// El mundo esta congelado en la captura: se simula la convergencia de la mirada hacia la camara.
				const glm::vec3 haciaOjos = glm::vec3(static_cast<float>(opvN.x), static_cast<float>(opvN.y), static_cast<float>(opvN.z)) - centro;
				for (int paso = 0; paso < 120; ++paso) hiritiAnimator.UpdateVisualGaze(haciaOjos, true, false, 0.05f);
				break;
			}
		}
		if (actual.charge >= 0.0f) grabSomething();
		else if (physicsScene->HasGrab()) physicsScene->ReleaseGrab();
	}
	if (frame > 0) applyBenchPose();
	if (frame == kWarmup + kMeasured - 2) applyBenchLampEdit();
	if (std::getenv("ENTORNVGI_HIRITY_CAPTURE_VARIANT"))
	{
		// Evita que la ayuda contextual tape la boca en las comparativas faciales.
		currentInteractionTarget = {};
	}
	// Presentational fixture only: it sets the already-smoothed HUD state after gameplay update.
	// It does not alter sprint/throw mechanics or provide gameplay QA.
	staminaBar.exhaustion = {};
	if (actual.stamina >= 0.0f)
	{
		fps::MovementInput input;
		input.activo = true;
		input.wantsToMove = true;
		input.sprintRequested = true;
		const int drainSteps = static_cast<int>(std::lround((1.0f - actual.stamina) * 100.0f));
		playerMovement.Reset();
		for (int i = 0; i < drainSteps; ++i) playerMovement.Update(0.05f, input);
		if (!actual.sprinting)
		{
			input.sprintRequested = false;
			playerMovement.Update(0.05f, input);
		}
		else if (drainSteps == 0) playerMovement.Update(0.0f, input);
		staminaBar.mostrada = actual.stamina;
		staminaBar.visible = (actual.stamina < 0.999f || actual.sprinting) ? 1.0f : 0.0f;
		if (playerMovement.IsExhausted())
			for (int i=0;i<24;++i) staminaBar.exhaustion.Update(0.05f,true,true);
	}
	if (actual.charge >= 0.0f)
	{
		// La carga se fija por fase; en la del viewmodel suena ademas un dialogo real (en silencio).
		throwChargeActive = physicsScene->HasGrab();
		throwChargeTime = actual.charge;
		if (actual.viewModel && frame == kWarmup + kMeasured - 3)
			playHiritiSoundCue("assets/audio/hirity/dialogue/story/grab_me_keyboard_52.ogg", 1.0f);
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
