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

namespace
{
	constexpr int kWarmup = 120;    // fotogramas sin medir tras cambiar de fase
	constexpr int kMeasured = 300;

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
	double frameSum = 0.0;
	double gpuSum = 0.0;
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

void retroCaptureBeforeUi(GLFWwindow* window)
{
	if (!retroCaptureEnabled() || phase >= kPhaseCount) return;
	const Phase& actual = kPhases[phase];
	if (frame == 0)
	{
		if (phase == 0)
		{
			std::error_code error;
			std::filesystem::create_directories(captureDirectory(), error);
			csv.open(captureDirectory() / "metricas.csv", std::ios::trunc);
			csv << "fase,ancho_ventana,alto_ventana,ancho_interno,alto_interno,frametime_ms,fps,gpu_escena_ms,gl_error,agarrado,hud_retro,estamina_fixture,renderer\n";
			audioManager.setMasterVolume(0.0f);
			glfwSwapInterval(0);   // con vsync todos los presets medirian lo mismo
			renderMetrics::enabled = true;
		}
		currentGameState = actual.state;
		showNetworkPanel = false;   // los paneles F4 taparian la comparacion
		if (actual.width > 0)
		{
			glfwRestoreWindow(window);
			glfwSetWindowSize(window, actual.width, actual.height);
		}
		retro::ApplyPreset(retroSettings, actual.preset);
		retroSettings.retroHudEnabled = actual.retroHud;
		if (actual.fog >= 0.0f) retroSettings.fogDensity = actual.fog;
		retroSettings.heldViewModel = actual.viewModel;
		stereoTestMode = actual.stereo;
		if (actual.charge >= 0.0f) grabSomething();
		else if (physicsScene->HasGrab()) physicsScene->ReleaseGrab();
	}
	// Presentational fixture only: it sets the already-smoothed HUD state after gameplay update.
	// It does not alter sprint/throw mechanics or provide gameplay QA.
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
	if (frame > kWarmup)
	{
		frameSum += (ahora - lastTime) * 1000.0;
		gpuSum += lastGpuMs;
	}
	lastTime = ahora;
	if (++frame <= kWarmup + kMeasured) return;

	int ancho = 0, alto = 0;
	glfwGetFramebufferSize(window, &ancho, &alto);
	const Phase& actual = kPhases[phase];
	const retro::Size interna = retro::InternalSize(retroSettings,
		retro::IsActive(retroSettings, false, stereoTestMode, false), ancho, alto);
	const double media = frameSum / kMeasured;
	const std::string png = (captureDirectory() / (std::string(actual.name) + ".png")).string();
	SOIL_save_screenshot(png.c_str(), SOIL_SAVE_TYPE_PNG, 0, 0, ancho, alto);
	csv << actual.name << ',' << ancho << ',' << alto << ',' << interna.width << ',' << interna.height << ','
		<< media << ',' << (media > 0.0 ? 1000.0 / media : 0.0) << ',' << gpuSum / kMeasured << ','
		<< glGetError() << ',' << (physicsScene->HasGrab() ? sceneObjects[physicsScene->GrabbedObject()].id : "")
		<< ',' << (actual.retroHud ? 1 : 0) << ',' << actual.stamina
		<< ',' << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << '\n' << std::flush;

	frame = 0;
	frameSum = gpuSum = 0.0;
	if (++phase >= kPhaseCount) glfwSetWindowShouldClose(window, GLFW_TRUE);
}
