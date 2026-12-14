//******** PRACTICA VISUALITZACIÓ GRÀFICA INTERACTIVA (Escola Enginyeria - UAB)
//******** Entorn bàsic VS2026 MONOFINESTRA amb OpenGL 4.6, interfície GLFW 3.4, ImGui i llibreries GLM
//******** Ferran Poveda, Marc Vivet, Carme Julià, Débora Gil, Enric Martí (Setembre 2026)
// main.cpp : Este archivo contiene la función "main". La ejecución del programa comienza y termina ahí.
//    Versió 0.5:	- Interficie ImGui
//					- Per a dialeg de cerca de fitxers, s'utilitza la llibreria NativeFileDialog
//

// Entorn VGI.ImGui: Includes llibreria ImGui

#include "src/app/AppIncludes.h"
#include "src/app/state/GameplayState.h"
#include "src/app/Application.h"
#include "src/app/MainLoop.h"
#include "src/app/Shutdown.h"
#include "src/app/WorkingDirectory.h"
#include "src/rendering/Ps1Framebuffer.h"
#include "src/rendering/RetroPostFX.h"
#include "src/app/state/RenderState.h"
#include "src/app/input/GamepadInput.h"
#include "src/app/render/RetroCapture.h"

#include <fstream>
#include <iterator>

int main(int argc, char** argv)
{
	SetWorkingDirectoryToAssetRoot(argc > 0 ? argv[0] : nullptr);
	std::string audioRoot = "assets/audio";
#ifdef ENTORNVGI_DEBUG_UI
    const auto sourceAudio = std::filesystem::path(ENTORNVGI_SOURCE_ASSETS_DIR) / "audio";
    std::error_code ec;
    if (std::filesystem::is_regular_file(sourceAudio / "editor_mix.json", ec))
        audioRoot = sourceAudio.string();
#endif
	if (audioManager.init(false, audioRoot)) {
		audioManager.loadSound("sanity_heartbeat", "assets/audio/sanity/heartbeat.wav", false, false);
		audioManager.loadSound("phone_vibration", "assets/audio/sfx/phone_vibration.wav", false, false);
	}
	{
		std::string error;
		if (!subtitleManager.LoadFile("assets/subtitles/hirity.json", error))
			std::cerr << "[subtitulos] " << error << '\n';
		audioManager.setPlaybackListener([](const std::string& ruta, unsigned int id, float)
			{ subtitleManager.OnPlay(ruta, id); });
		if (std::ifstream ajustes{ "retro_settings.ini" })
			retroSettings = retro::Parse(std::string(std::istreambuf_iterator<char>(ajustes), {}));
		retroSettings.unverifiedSubtitles = true; // no longer a player option: never hide recorded lines
		if (std::ifstream ajustesMando{ "dualshock4_settings.ini" })
			app::input::MutableSettings() = app::input::ParseSettings(std::string(std::istreambuf_iterator<char>(ajustesMando), {}));
	}
	ParseNetworkArguments(argc, argv);

	if (!CreateMainWindow()) return -1;
	InitializeGraphicsResources();
	RegisterWindowCallbacks();

	// Entorn VGI; Timer: Lectura temps
	const float previous = glfwGetTime();

	InitializeImGui();
	if (!StartGame()) return EXIT_FAILURE;

	Ps1Framebuffer ps1;
	ps1.Create();
	RetroPostFX postFx;
	postFx.Create("assets/shaders/retro_post.vert", "assets/shaders/retro_post.frag");

	RunMainLoop(ps1, previous, postFx);
	// El diagnostico de capturas cambia los ajustes: no se guardan.
	if (!retroCaptureEnabled())
		if (std::ofstream ajustes{ "retro_settings.ini", std::ios::trunc })
			ajustes << retro::Serialize(retroSettings);
	if (std::ofstream ajustesMando{ "dualshock4_settings.ini", std::ios::trunc })
		ajustesMando << app::input::SerializeSettings(app::input::Settings());
	postFx.Destroy();
	ShutdownApplication(ps1);
	return 0;
}
