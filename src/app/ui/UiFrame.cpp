#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/input/GamepadInput.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/ui/UiFrame.h"
#include "src/app/DemoDoor.h"
#include "src/app/VrToggle.h"
#include "src/app/adapters/SessionAdapters.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/legacy_vgi/VgiMainWindow.h"
#include <glm/gtc/matrix_transform.hpp>

// State used only by this file.
namespace
{
	float masterVolumePercent = 50.0f;
    // Proyecta un punto del mundo con la misma camara y proyeccion que el pase de escena (movil y dispositivo).
    // `degenerate` se devuelve cuando la camara mira exactamente a lo largo del vector "arriba".
    game::objectives::ObjectiveMarker projectWorldPointToHud(const glm::vec3& world)
    {
        if (!window) return {};
        int fbW = 0, fbH = 0;
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (fbW <= 0 || fbH <= 0) return {};
        const auto size = retro::InternalSize(retroSettings,
            retro::IsActive(retroSettings, false, false, false), fbW, fbH);
        if (size.width <= 0 || size.height <= 0) return {};
        const glm::dvec3 offset = cameraVisualOffset();
        const glm::dvec3 shake = cameraSanityLookOffset();
        const glm::vec3 eye(glm::dvec3(opvN.x, opvN.y, opvN.z) + offset);
        const glm::vec3 aim(glm::dvec3(n[0], n[1], n[2]) + offset + shake);
        const glm::vec3 up = Vis_Polar == POLARY ? glm::vec3(0,1,0) :
            Vis_Polar == POLARX ? glm::vec3(1,0,0) : glm::vec3(0,0,1);
        if (glm::length(glm::cross(aim - eye, up)) < 0.0001f) return {true};
        glm::mat4 translation(1.0f);
        if (pan) translation = glm::translate(translation, glm::vec3(tr_cpv.x,tr_cpv.y,tr_cpv.z));
        translation = glm::translate(translation, glm::vec3(tr_cpvF.x,tr_cpvF.y,tr_cpvF.z));
        const glm::mat4 view = translation * glm::lookAt(eye, aim, up);
        const glm::mat4 projection = glm::perspective(glm::radians(60.0f),
            static_cast<float>(size.width) / static_cast<float>(size.height),
            static_cast<float>(p_near), static_cast<float>(p_far));
        const glm::vec4 clip = projection * view * glm::vec4(world, 1.0f);
        return game::objectives::ProjectPhone(clip.x, clip.y, clip.z, clip.w);
    }

    game::objectives::PhoneMarker desktopPhoneMarker()
    {
        if (currentGameState != GAME_STATE_PLAYING || !desktopIntroPhoneOnDesk() ||
            desktopIntroCameraControlled() || camera != CAM_NAVEGA || !window)
            return {};
        return projectWorldPointToHud(glm::vec3(desktopIntroPhoneWorldMatrix()[3]));
    }

    // Dispositivo del puzle 3. Si hay una pared de por medio no se dibuja el localizador sobre la pared:
    // se queda solo la indicacion lateral.
    game::objectives::ObjectiveMarker desktopDeviceMarker()
    {
        glm::vec3 target(0.0f);
        if (currentGameState != GAME_STATE_PLAYING || desktopIntroCameraControlled() || camera != CAM_NAVEGA ||
            !window || !puzzle3DeviceMarkerTarget(target))
            return {};
        auto marker = projectWorldPointToHud(target);
        if (marker.visible && broomPuzzle) {
            glm::vec3 origin(0.0f), direction(0.0f);
            gazeOriginAndDirection(origin, direction);
            const glm::vec3 toTarget = target - origin;
            const float distance = glm::length(toTarget);
            if (distance > 0.05f) {
                float hitDistance = 0.0f;
                const auto body = physicsWorld.BodyAtRayEnd(origin, toTarget / distance, distance + 0.5f, &hitDistance);
                const int hit = body == physics::CuerpoInvalido || !physicsScene ? -1 : physicsScene->IndexObjectOfBody(body);
                if (!broomPuzzle->esDispositivo(hit)) marker.visible = false;
            }
        }
        return marker;
    }

}

// Ventanas ImGui heredadas del entorno VGI (demo, EntornVGI y "Status Menu").
void drawLegacyImGuiWindows()
{
	#ifdef ENTORNVGI_DEBUG_UI
	if (fpsModeActive() && showDebugPanels) return;
	#endif
	if (!fpsModeActive() || showDebugPanels)
	{

// 1. Show the big demo window (Most of the sample code is in ImGui::ShowDemoWindow()! You can browse its code to learn more about Dear ImGui!).
	if (show_demo_window)
		ImGui::ShowDemoWindow(&show_demo_window);

// 2.a. Show another simple window.
	if (show_another_window)
	{
		ImGui::Begin("Another Window", &show_another_window);   // Pass a pointer to our bool variable (the window will have a closing button that will clear the bool when clicked)
		ImGui::Text("Hello from another window!");
		if (ImGui::Button("Close Me"))
			show_another_window = false;
		ImGui::End();
	}

// 2.b. Show the EntornVGI window. Finestra amb totes les opcions de l'aplicació.
	if (show_EntornVGI_window)
		ShowEntornVGIWindow(&show_EntornVGI_window); //ShowEntornVGIWindow(&show_EntornVGI_window);

// 3. Show a simple window that we create ourselves. We use a Begin/End pair to create a named window.
	{
		static float PV[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

		ImGui::Begin("Status Menu");                          // Create a window called "Status Menu" and append into it.

		ImGui::Text("Finestres EntornVGI:");               // Display some text (you can use a format strings too)
		ImGui::SameLine();
		ImGui::Checkbox("EntornVGI Window", &show_EntornVGI_window);
		ImGui::Separator();
		ImGui::Spacing();

		// Transformació PV de Coord. esfèriques (R,anglev,angleh) --> Coord. cartesianes (PVx,PVy,PVz)
		if (camera == CAM_NAVEGA) { PV[0] = opvN.x; PV[1] = opvN.y; PV[2] = opvN.z; }
		else {
			cam_Esferica[0] = OPV.R;	cam_Esferica[1] = OPV.alfa; cam_Esferica[2] = OPV.beta;
			if (Vis_Polar == POLARZ)
				{	PV[0] = OPV.R * cos(OPV.beta * PI / 180) * cos(OPV.alfa * PI / 180);
					PV[1] = OPV.R * sin(OPV.beta * PI / 180) * cos(OPV.alfa * PI / 180);
					PV[2] = OPV.R * sin(OPV.alfa * PI / 180);
				}
			else if (Vis_Polar == POLARY)
				{	PV[0] = OPV.R * sin(OPV.beta * PI / 180) * cos(OPV.alfa * PI / 180);
					PV[1] = OPV.R * sin(OPV.alfa * PI / 180);
					PV[2] = OPV.R * cos(OPV.beta * PI / 180) * cos(OPV.alfa * PI / 180);
			}
			else {	PV[0] = OPV.R * sin(OPV.alfa * PI / 180);
					PV[1] = OPV.R * cos(OPV.beta * PI / 180) * cos(OPV.alfa * PI / 180);
					PV[2] = OPV.R * sin(OPV.beta * PI / 180) * cos(OPV.alfa * PI / 180);
				}
		}

		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 0, 0, 255));
		ImGui::SeparatorText("CAMERA:");
		ImGui::PopStyleColor();

		ImGui::InputFloat3("Esferiques (R,alfa,beta)", cam_Esferica);
		ImGui::InputFloat3("Cartesianes (PVx,PVy,PVz)", PV);
		//ImGui::SliderFloat("float", &f, 0.0f, 1.0f);            // Edit 1 float using a slider from 0.0f to 1.0f

		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 0, 0, 255));
		ImGui::SeparatorText("COLORS:");
		ImGui::PopStyleColor();
		ImGui::ColorEdit3("Color de Fons", (float*)&clear_colorB); // Edit 3 floats representing a background color
		ImGui::ColorEdit3("Color d'Objecte", (float*)&clear_colorO); // Edit 3 floats representing a object color
		c_fons.r = clear_colorB.x;	c_fons.g = clear_colorB.y;	c_fons.b = clear_colorB.z;	c_fons.a = clear_colorB.w;
		col_obj.r = clear_colorO.x;	col_obj.g = clear_colorO.y;	col_obj.b = clear_colorO.z;		col_obj.a = clear_colorO.w;
		ImGui::Separator();

		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 0, 0, 255));
		ImGui::SeparatorText("TRANSFORMA:");
		ImGui::PopStyleColor();
		float tras_ImGui[3] = { (float)TG.VTras.x,(float)TG.VTras.y,(float)TG.VTras.z };
		ImGui::InputFloat3("Traslacio (Tx,Ty,Tz)", tras_ImGui);
		float rota_ImGui[3] = { (float)TG.VRota.x,(float)TG.VRota.y,(float)TG.VRota.z };
		ImGui::InputFloat3("Rotacio (Rx,Ry,Rz)", rota_ImGui);
		float scal_ImGui[3] = { (float)TG.VScal.x,(float)TG.VScal.y,(float)TG.VScal.z };
		ImGui::InputFloat3("Escala (Sx, Sy, Sz)", scal_ImGui);

		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 0, 0, 255));
		ImGui::SeparatorText("ImGui:");               // Display some text (you can use a format strings too)
		ImGui::PopStyleColor();
		ImGui::Checkbox("Demo ImGui Window", &show_demo_window);      // Edit bools storing our window open/close state
		ImGui::SameLine();
		ImGui::Checkbox("Another ImGui Window", &show_another_window);
		ImGui::Spacing();

		ImGui::Text("imgui versions: (%s) (%d)", IMGUI_VERSION, IMGUI_VERSION_NUM);
		ImGui::Spacing();

		ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
		ImGui::End();
	}
	}
}

void draw_Menu_ImGui()
{
	const auto fpsMode = [] { return fpsModeActive(); };
	const runtimeui::FrameContext contexto{
		// HUD
		{ fpsMode, [] { return fpsInputActive(); }, [] { return sceneEditor.IsEnabled(); }, [] { return playerHoldsObject(); },
			[] { return currentGameState == GAME_STATE_PLAYING && fpsModeActive() && !sceneEditor.IsEnabled() &&
				!showDebugPanels && !stereoTestMode && !openXrManager.IsSessionRunning(); },
			staminaBar, playerMovement, showStaminaPercent,
			throwChargeActive, throwChargeTime, kMaxThrowChargeDuration, physicsScene,
			[]() -> const char* { return currentInteractionTarget.accion == InteractionAction::None
				? nullptr : currentInteractionTarget.texto.c_str(); },
			interactionHandTexture, retroSettings.pickupNotice, retroSettings.retroHudEnabled,
			[] { return gameplayTutorialPrompt(); }, sanitySystem, sanityEffects, &runClock,
			gameplayObjectives, desktopPhoneMarker, [](const char* text) { return app::input::FormatPrompt(text); },
			[] { return questPanelOpen; },
			desktopDeviceMarker,
			{ [] { return codeEntryOpen; }, [] { return broomPuzzle ? broomPuzzle->cerradura().Entry() : std::string(); },
				[] { return codeEntryMessage; }, [](char digit) { codeEntryPress(digit); }, [] { codeEntryBackspace(); },
				[] { codeEntrySubmit(); }, [] { closeCodeEntry(); } },
			[] { return desktopIntroNotice(); } },
		// Menus
		{ window, currentGameState, masterVolumePercent, audioManager, retroSettings,
			[] { fpsHasPreviousPosition = false; mouseDeltaX = mouseDeltaY = 0.0; }, gameplayRestartError().c_str(),
			&app::input::MutableSettings(), app::input::CurrentGamepadFrame().connected, app::input::LastInputDeviceName(),
			app::input::ControllerStatus().c_str() },
		// Multijugador
		{ networkGame, pendingNetworkConfig, showNetworkPanel,
			[](const netgame::NetworkConfig& cfg) { startNetwork(cfg); },
			[] {
				if (networkGame.IsHosting() && networkGame.PublishSessionPhase(netgame::SessionPhase::Intro))
					currentGameState = GAME_STATE_PLAYING;
			}, [] { stopNetwork(); } },
		// Objetos dinamicos (F4)
		{ networkGame, physicsScene, sceneObjects, hiritiFollowPlayerEnabled, hiritiAnimator },
		#ifdef ENTORNVGI_DEBUG_UI
		// Paneles de depuracion (F1)
		{ showPhone, phonePosition, phoneRotation, phoneScale, idleSwayIntensity, walkSwayIntensity, mouseSwayIntensity, deltaFPS,
			playerMovement, cameraBob, showStaminaPercent, fpsOverlayMode, optimizedRendering, lastGpuMs, lightingDiagnosticMode,
			demoDoorPlayback, demoDoorAngle, showColliders, hiritiFollowPlayerEnabled, hiritiFollowStopDistance, hiritiFollowMaxSpeed,
			stereoTestMode, openXrManager,
			physicsWorld, physicsScene, fallingCubeDemo, networkGame, sceneObjects, animatedObjects,
			[] { startDemoDoor(); }, [] { toggleOpenXr(); }, retroSettings, subtitleManager,
			[](const std::string& id, bool force) { return triggerHirityDialogue(id, force); },
			[] { subtitleManager.ResetDialogue([](unsigned int id) { audioManager.stopOneShot(id); }); hiritiAnimator.SetFaceVariant(10); }, hiritiAnimator,
			hirityAmbientEnabled(), hirityVoiceVolume(), hirityAmbientInterval(), [] { resetGameplayTutorial(); },
			sanitySystem.settings.degradationDuration, [] { ShowEntornVGIWindow(nullptr, true); },
			[] { runClock.Finish(); }, &runClock,
			[] { return canUseGameplayResult() && runClock.Result() == game::run::Outcome::None; },
			[](bool escaped) { previewGameplayResult(escaped); }, audioManager, activeSceneName,
            [] { return !networkGame.IsOnline() && !networkGame.IsActive() && !openXrManager.IsSessionRunning(); },
            [] { return sceneEditor.IsEnabled(); },
            [] { return currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() &&
                !networkGame.IsOnline() && !networkGame.IsActive() && !openXrManager.IsSessionRunning() &&
                !desktopIntroPhoneOnDesk() && slidingPuzzle && slidingPuzzle->keyObjectIndex() >= 0; },
            [](bool collect) {
                if (currentGameState != GAME_STATE_PLAYING || sceneEditor.IsEnabled() || networkGame.IsOnline() ||
                    networkGame.IsActive() || openXrManager.IsSessionRunning() || desktopIntroPhoneOnDesk() || !slidingPuzzle) return false;
                const bool solvedBefore = slidingPuzzle->estaResuelto();
                if (!slidingPuzzle->resolverDeveloper()) return false;
                const auto bindings = interactionBindings();
                if (!solvedBefore && bindings.onConfirmedTutorialEvent)
                    bindings.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleMove);
                if (collect && !slidingPuzzle->llaveRecogida()) {
                    if (!slidingPuzzle->recogerLlave(slidingPuzzle->keyObjectIndex())) return false;
                    if (bindings.onConfirmedTutorialEvent) bindings.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleKey);
                }
                return true;
            } },
		#endif
		// Subtitulos
		{ subtitleManager, retroSettings, [](unsigned int id) { return audioManager.isPlaying(id); },
			[](unsigned int id) { return audioManager.playbackCursorSeconds(id); }, showDebugPanels },
		(c_fons.r < 0.5) || (c_fons.g < 0.5) || (c_fons.b < 0.5),
		#ifdef ENTORNVGI_DEBUG_UI
		showDebugPanels,
		#endif
		fpsOverlayMode,
		drawLegacyImGuiWindows,
		[](int ancho, int alto) { sceneEditor.DrawEditorInterface(editor::EditorSceneContext{ sceneObjects, sceneAnimatedData, animatedObjects }, ancho, alto); }
	};
	runtimeui::DrawRuntimeUiFrame(contexto);
}
