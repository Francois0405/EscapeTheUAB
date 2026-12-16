#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/MainLoop.h"
#include "src/app/GameplayRun.h"
#include "src/app/PlayerInputGate.h"
#include "src/gameplay/run/NewGamePolicy.h"
#include "src/audio/EnvironmentAudio.h"
#include "src/audio/ServerRoomHaptics.h"
#include "src/app/DemoDoor.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/rendering/NightApparition.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/RenderAdapters.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/app/adapters/NavigationAdapters.h"
#include "src/app/adapters/SessionAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/app/input/GamepadInput.h"
#include "src/platform/dualshock4/DualShock4HidDevice.h"
#include "src/platform/dualshock4/DualShock4Input.h"
#include "src/platform/dualshock4/DualShock4Effects.h"
#include "src/legacy_vgi/VgiTimer.h"
#include "src/app/render/SceneLighting.h"
#include "src/rendering/ServerActivity.h"
#include "src/rendering/FinalSequenceVisuals.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/app/ui/UiFrame.h"
#include "src/rendering/Ps1Framebuffer.h"
#include "src/rendering/RetroPostFX.h"
#include "src/app/render/RetroCapture.h"
#include "src/app/input/UiPadScript.h"
#include "src/app/render/GpuFrameTimer.h"
#include "src/gameplay/intro/IntroSequence.h"

#include <limits>

namespace
{
	ds4::platform::HidDevice ds4Hid;
	ds4::effects::Controller ds4Effects;
	bool ds4HidInitialized = false;
	bool puzzleWasSolved = false;
	bool puzzle3WasSolved = false;
	bool puzzle2WasSolved = false;

	// Filtrado nearest solo en las texturas de material del entorno: las incrustadas en los OBJ
	// (carteles, pistas) y las de la interfaz conservan el filtrado original. Es estado global de la
	// textura, asi que el editor y OpenXR necesitan que se restaure antes de dibujar.
	void applyEnvironmentTextureFilter(bool retroActive)
	{
		static bool aplicado = false;
		static std::size_t cantidad = 0;
		const bool nearest = retroActive && retroSettings.nearestTextures;
		if (nearest == aplicado && (!nearest || cantidad == sceneMaterialTextures.size())) return;
		GLint anterior = 0;
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &anterior);
		for (const auto& entrada : sceneMaterialTextures)
		{
			glBindTexture(GL_TEXTURE_2D, entrada.second);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
			// Los mipmaps se conservan para limitar el aliasing a distancia.
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
				nearest ? GL_NEAREST_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
		}
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(anterior));
		aplicado = nearest;
		cantidad = sceneMaterialTextures.size();
	}
}

namespace
{
	// Acciones de desarrollo del script ENTORNVGI_UI_PAD_SCRIPT (`tp` y `do`). Solo existen con el script activo.
	void ScriptDebugAction(const std::string& command, const std::string& arg, const float values[5])
	{
		if (command == "tp") { debugPlacePlayer(glm::vec3(values[0], values[1], values[2]), values[3], values[4]); return; }
		if (command == "skip_intro") { debugFinishIntro(); return; }
		// Development dump of the state a NEW game must restore (used by the regression scripts).
		if (command == "dump") {
			const glm::vec3 feet = physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : glm::vec3(0.0f);
			double dynamicSum = 0.0; int dynamicCount = 0;
			if (physicsScene) for (std::size_t i = 0; i < sceneObjects.size(); ++i) {
				glm::vec3 p;
				if (physicsScene->DynamicObjectPosition(static_cast<int>(i), p)) { dynamicSum += p.x * 1.0 + p.y * 3.0 + p.z * 7.0; ++dynamicCount; }
			}
			std::fprintf(stderr, "DUMP %s | state=%d feet=(%.2f,%.2f,%.2f) run=%.1f outcome=%d intro=%d hirityFound=%d flashlight=%d sliding=%d/%d broomStain=%d dynamics=%d checksum=%.3f\n",
				arg.c_str(), static_cast<int>(currentGameState), feet.x, feet.y, feet.z, runClock.Elapsed(), static_cast<int>(runClock.Result()),
				static_cast<int>(desktopIntroPhoneCollected() ? 1 : 0), hiritiAnimator.IsDiscovered() ? 1 : 0, phoneFlashlightEnabled ? 1 : 0,
				slidingPuzzle ? (slidingPuzzle->estaResuelto() ? 1 : 0) : -1, slidingPuzzle ? (slidingPuzzle->llaveRecogida() ? 1 : 0) : -1,
				broomPuzzle ? (broomPuzzle->manchaLimpia() ? 1 : 0) : -1, dynamicCount, dynamicSum);
			return;
		}
		if (command == "clean_stain") { if (broomPuzzle && !broomPuzzle->manchaLimpia()) broomPuzzle->limpiar(1000.0f); return; }
		if (command == "nav_dest") { setNavigationDebugDestination(arg); return; }
		if (command == "nav_assist") { retroSettings.navAssist = std::clamp(std::atoi(arg.c_str()), 0, 2); return; }
		if (command == "discover_hirity") { hiritiAnimator.DiscoverByInteraction(); return; }
		if (command == "quests") { questPanelOpen = !questPanelOpen; return; }
		if (command == "keypad") { openCodeEntry(); return; }
		if (command == "keys") { for (char c : arg) codeEntryPress(c); return; }
		if (command == "submit") { codeEntrySubmit(); return; }
		if (command == "hirity") { triggerHirityDialogue(arg, true); return; }
		// Preview of the infection state at N run seconds (does not touch the run clock); negative clears it.
		if (command == "infection") { rendering::infection::PreviewOverride() = std::atof(arg.c_str()); return; }
	}
}

void RunMainLoop(Ps1Framebuffer& ps1, float previous, const RetroPostFX& postFx)
{
	app::input::script::SetDebugHandler([](const std::string& command, const std::string& arg, const float values[5])
		{ ScriptDebugAction(command, arg, values); });
// Entorn VGI. Timer: Variables
	float time = elapsedTime;
	float now;
	float delta;
	audio::EnvironmentAudio environmentAudio;
	if (!ds4HidInitialized) {
		ds4HidInitialized = true;
		ds4Hid.setForceDirectEffects(app::input::Settings().forceDirectEffects);
		ds4Hid.initialize();
		ds4Hid.setSpeakerVolumePercent(app::input::Settings().speakerVolumePercent);
	}

// Loop until the user closes the window
	while (!glfwWindowShouldClose(window))
	{
		// Entorn VGI. Timer: common part, do this only once
		now = glfwGetTime();
		delta = now - previous;
		previous = now;
		renderMetrics::AddFrame(delta * 1000.0);
		renderMetrics::BeginRender();

		// Entorn VGI. Timer: for each timer do this
		time -= delta;
		if ((time <= 0.0) && (satelit || anima)) OnTimer();

		// Gather all discrete actions once per frame so keyboard and controller cannot double-trigger them.
		app::input::BeginInputFrame();
		// Poll for and process events
		glfwPollEvents();
		openXrManager.ProcessEvents();
		ds4Hid.setForceDirectEffects(app::input::Settings().forceDirectEffects);
		app::input::SetTouchpadLevel(ds4Hid.update());
		{
			ds4::InputState extended;
			app::input::SetExtendedBluetoothPad(ds4Hid.extendedBluetoothState(extended)
				? std::optional<ds4::InputState>(extended) : std::nullopt);
		}
		{
			// Arbitrate pads: with DS4Windows active the virtual pad feeds the game and the physical one is only observed.
			const auto ds4Status = ds4Hid.status();
			ds4::selection::GamepadHint hint;
			hint.preferVirtual = ds4Status.virtualPresent || ds4Status.ds4WindowsRunning;
			hint.virtualProduct = ds4Status.virtualProduct;
			hint.physicalProduct = ds4Status.physicalProduct;
			app::input::SetDeviceHint(hint);
			app::input::SetControllerStatus(ds4Status.text);
		}
		// While a menu, the pause screen or the missions panel is open, the pad belongs to the UI.
		const bool padCapturedByUi = currentGameState != GAME_STATE_PLAYING || questPanelOpen || codeEntryOpen || openNote >= 0 || sceneEditor.IsEnabled();
		app::input::PollGamepad(window, static_cast<float>(delta), sceneEditor.IsEnabled(), padCapturedByUi);
		ds4Hid.setSpeakerVolumePercent(app::input::Settings().speakerVolumePercent);
		ds4Hid.setSpeakerRoute(app::input::Settings().voiceMode != 0 && ds4Hid.usbSpeakerRoutable());
		const bool ds4VoiceOutput = audioManager.configureHirityOutput(
			app::input::Settings().voiceMode, app::input::Settings().voiceGain, ds4Hid.connected());
		(void)ds4VoiceOutput;
		const auto& gamepad = app::input::CurrentGamepadFrame();
		const bool puzzleSolved = slidingPuzzle && slidingPuzzle->estaResuelto();
		const bool puzzle3Solved = broomPuzzle && broomPuzzle->codigoResuelto();
		const bool puzzle2Solved = chemicalPuzzle && chemicalPuzzle->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto;
		subtitles::Visible voiceSubtitle;
		const bool voiceVisible = subtitleManager.Current(
			[](unsigned int id) { return audioManager.isPlaying(id); },
			[](unsigned int id) { return audioManager.playbackCursorSeconds(id); },
			{ true, true }, voiceSubtitle);
		ds4::effects::Request ds4EffectRequest;
		ds4EffectRequest.connected = ds4Hid.effectsDeliverable();
		ds4EffectRequest.paused = currentGameState != GAME_STATE_PLAYING || sceneEditor.IsEnabled() || !windowFocused;
		ds4EffectRequest.hiritySpeaking = voiceVisible && voiceSubtitle.speaker == "Hirity";
		ds4EffectRequest.warning = runClock.Running() && runClock.Remaining() <= 60.0;
		ds4EffectRequest.interference = !sanityEffects.Glitches().empty();
		ds4EffectRequest.phoneNotice = desktopFlashlightNoticePending();
		ds4EffectRequest.lowSanity = sanitySystem.Insanity() >= 0.72f;
		ds4EffectRequest.heartbeat = sanitySystem.HeartbeatPulse();
		{
			const auto horror = hirityHorrorEffects();
			ds4EffectRequest.horrorRumble = std::max(horror.rumble, 0.9f * behindScare.Intensity());
			ds4EffectRequest.horrorLightbar = horror.lightbar || behindScare.Visible();
		}
		ds4EffectRequest.puzzleCompleted = (puzzleSolved && !puzzleWasSolved) ||
			(puzzle2Solved && !puzzle2WasSolved) || (puzzle3Solved && !puzzle3WasSolved);
		{
			// «No mires detrás de ti»: this player's own window to turn round.
			const double forwardX = n[0] - opvN.x, forwardY = n[1] - opvN.y;
			const float lookYaw = static_cast<float>(glm::degrees(std::atan2(forwardY, forwardX)));
			static unsigned int behindPlayback = 0;
			const bool eligible = currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() && windowFocused &&
				!openXrManager.IsSessionRunning() && retroSettings.intenseScares && !desktopIntroActive() &&
				!desktopIntroPhoneOnDesk() && !hirityHorrorActive() && !runClock.Finished() && !codeEntryOpen &&
				openNote < 0 && !questPanelOpen && !(physicsScene && physicsScene->GrabbedObject() >= 0);
			if (const unsigned int warning = takeHirityBehindWarning(); warning && eligible) {
				behindPlayback = warning;
				scene::runtime::EnsureHirityFaceModelLoaded(sceneBindings(), rendering::night::kScaryFace);
				behindScare.Warn(lookYaw);
			}
			if (behindScare.Update({eligible, behindPlayback != 0 && audioManager.isPlaying(behindPlayback), lookYaw,
				static_cast<float>(delta)}))
				audioManager.playOneShot("assets/audio/sfx/behind_scare.wav", 0.9f * audioManager.editorSettings().effects);
		}
		{
			const bool hapticsActive = currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() && windowFocused;
			const auto room = audio::ServerRoomFromScene(sceneObjects, animatedObjects);
			float dreadTarget = 0.0f;
			if (room && hapticsActive && physicsWorld.HasPlayerBody()) {
				const glm::vec3 player = physicsWorld.PlayerFeetPosition();
				float nearestRack = std::numeric_limits<float>::max();
				for (const auto& object : sceneObjects) if (rendering::server_activity::IsRack(object.id))
					nearestRack = std::min(nearestRack, glm::length(glm::vec2(player.x - object.position.x, player.y - object.position.y)));
				ds4EffectRequest.serverLoad = audio::server::HapticLevel(*room, player, nearestRack,
					static_cast<float>(runClock.Elapsed()), true);
				dreadTarget = audio::server::Dread(*room, player, nearestRack);
			}
			serverDread = audio::server::ApproachDread(serverDread, dreadTarget,
				hapticsActive && !runClock.Finished(), static_cast<float>(delta));
		}
		const auto ds4Effect = ds4Effects.Update(ds4EffectRequest, static_cast<float>(delta));
		if (puzzleSolved && !puzzleWasSolved && !networkGame.IsClient()) {
			sanitySystem.TriggerPuzzleEffect(0.28f + 0.22f * sanitySystem.Insanity(), 4.0f);
			if (networkGame.IsHosting()) networkGame.PublishPuzzleSanityPulse(1);
		}
		if (puzzle3Solved && !puzzle3WasSolved && !networkGame.IsClient()) {
			sanitySystem.TriggerPuzzleEffect(0.28f + 0.22f * sanitySystem.Insanity(), 4.0f);
			if (networkGame.IsHosting()) networkGame.PublishPuzzleSanityPulse(3);
		}
		if (puzzle2Solved && !puzzle2WasSolved && !networkGame.IsClient()) {
			sanitySystem.TriggerPuzzleEffect(0.28f + 0.22f * sanitySystem.Insanity(), 4.0f);
			if (networkGame.IsHosting()) networkGame.PublishPuzzleSanityPulse(2);
		}
		std::vector<uint8_t> puzzleSanityPulses;
		networkGame.TakePuzzleSanityPulses(puzzleSanityPulses);
		for (uint8_t puzzleId : puzzleSanityPulses) {
			if (puzzleId == 1 || puzzleId == 2 || puzzleId == 3)
				sanitySystem.TriggerPuzzleEffect(0.28f + 0.22f * sanitySystem.Insanity(), 4.0f);
		}
		puzzleWasSolved = puzzleSolved;
		puzzle3WasSolved = puzzle3Solved;
		puzzle2WasSolved = puzzle2Solved;
		ds4Hid.setLightbar(ds4Effect.red, ds4Effect.green, ds4Effect.blue);
		ds4Hid.setMotors(ds4Effect.smallMotor, ds4Effect.largeMotor);
		if (gamepad.justDisconnected) cancelThrowChargeInput();
		if (gamepad.pausePressed && windowFocused && !sceneEditor.IsEnabled() && currentGameState != GAME_STATE_RESULT &&
			(currentGameState == GAME_STATE_PLAYING || currentGameState == GAME_STATE_PAUSED)) {
			if (currentGameState == GAME_STATE_PLAYING) {
				currentGameState = GAME_STATE_PAUSED;
				cancelThrowChargeInput();
			} else {
				currentGameState = GAME_STATE_PLAYING;
				fpsHasPreviousPosition = false;
				mouseDeltaX = mouseDeltaY = 0.0;
			}
		}
		// The missions panel closes with the touchpad or Circle; it also closes if the game leaves PLAYING.
		if (questPanelOpen && (gamepad.uiBackPressed || currentGameState != GAME_STATE_PLAYING)) questPanelOpen = false;
		if (codeEntryOpen && (gamepad.uiBackPressed || currentGameState != GAME_STATE_PLAYING)) closeCodeEntry();
		if (openNote >= 0 && (gamepad.uiBackPressed || currentGameState != GAME_STATE_PLAYING)) openNote = -1;
		// Cross on the Tab panel re-reads the papers found so far.
		{
			static bool confirmBefore = false;
			const bool confirm = app::input::CurrentUiPadState().confirm;
			if (confirm && !confirmBefore && questPanelOpen && !storyJournal.Empty()) {
				setInventoryPanelOpen(false);
				openNote = storyJournal.Step(game::story::kNoteCount - 1, 1);
			}
			confirmBefore = confirm;
		}
		if (currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() && !openXrManager.IsSessionRunning()) {
			// Square interacts/picks up/drops; R2 charges and throws a held object.
			if (gamepad.interactPressed && fpsInputActive()) handleGamepadInteractInput();
			if (gamepad.throwPressed && fpsInputActive()) startGamepadThrowCharge();
			if (gamepad.throwReleased && throwChargeActive && fpsInputActive()) throwHeldObject();
			if (gamepad.flashlightPressed && fpsInputActive() && !desktopIntroPhoneOnDesk())
				phoneFlashlightEnabled = !phoneFlashlightEnabled;
			if (gamepad.questsPressed)
			{
				if (questPanelOpen) setInventoryPanelOpen(false);
				else if (inventoryPanelAllowed(false)) setInventoryPanelOpen(true);
			}
			if (gamepad.connected && fpsInputActive() && !desktopIntroCameraControlled()) {
				const float yaw = ds4::input::StickCameraDelta(gamepad.lookX, app::input::Settings().cameraSensitivity,
					static_cast<float>(delta)) * 1.8f;
				const float pitch = ds4::input::StickCameraDelta(gamepad.lookY, app::input::Settings().cameraSensitivity,
					static_cast<float>(delta)) * (1.8f * 57.2957795f / 0.12f);
				turnFpsPlayer(-yaw);
				pitchFpsPlayer(pitch);
			}
		}

		// 2. Sincronizar la pausa interna del motor (libera/captura el ratón automáticamente)
		fpsPaused = (currentGameState != GAME_STATE_PLAYING);

		sceneEditor.Update(window, static_cast<float>(delta));
		syncFpsCursor(window);
		updateThrowChargeInput(window, static_cast<float>(delta), gamepad.connected && gamepad.throwHeld &&
			currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() && fpsInputActive() &&
			!openXrManager.IsSessionRunning());

		fps::StepState stepState = fps::StepState::Idle;
		// 3. Movimiento, física y VR (solo cuando estamos jugando)
		{
			static GameState estadoAnterior = currentGameState;
			const auto transition = app::GameplayMenuTransition(estadoAnterior, currentGameState, runClock, false);
			const bool nuevaPartida = transition.startsRun;
			const bool volverMenu = transition.returnsFromResult;
			// JUGAR in the main menu is always a NEW game: any world that has been played (result screen or an
			// abandoned run through the pause menu) is rebuilt from the saved scene. REANUDAR never gets here
			// (PAUSED -> PLAYING is not a new game). Online sessions never reach this: JUGAR is blocked there and
			// the host owns restarts.
			static bool worldPlayed = false;
			const bool resultadoPendiente = runClock.Result() != game::run::Outcome::None;
			const bool reiniciarMundo = game::run::ShouldRebuildWorld({ nuevaPartida, volverMenu, resultadoPendiente, worldPlayed,
				networkGame.IsOnline() || networkGame.IsActive() });
			const bool reiniciarResultado = reiniciarMundo;
			if (nuevaPartida) std::fprintf(stderr, "Nueva partida: resultado=%d mundo_jugado=%d reinicio=%d\n", resultadoPendiente ? 1 : 0, worldPlayed ? 1 : 0, reiniciarMundo ? 1 : 0);
			if (reiniciarMundo) {
				if (!restartCompletedGameplayRun()) {
					currentGameState = resultadoPendiente ? GAME_STATE_RESULT : GAME_STATE_MAIN_MENU;
					fpsPaused = true;
					syncFpsCursor(window);
				} else {
					worldPlayed = false;
					// A return to the menu also leaves a clean world for the next LAN or local game.
					if (transition.returnsFromResult) runClock = {};
					previous = static_cast<float>(glfwGetTime()); delta = 0.0f;
				}
			}
			if (transition.startsRun && currentGameState == GAME_STATE_PLAYING)
			{
				const bool hasSessionPhase = networkGame.IsClient() && networkGame.HasSessionPhase();
				const bool lateNetworkJoin = hasSessionPhase ? !networkGame.JoinedWhileWaiting() :
					(game::intro::ShouldPresentForSession(networkGame.IsClient(),
						networkGame.HasAuthoritativeRunClock(), runClock.Elapsed()) == false);
				runClock.Start();
				audioManager.resetMusicCursor();
				if (!reiniciarResultado && !networkGame.IsActive()) { resetSlidingPuzzle(); resetBroomPuzzle(); }
				if (!reiniciarResultado) resetGameplayInventory();
				resetGameplayTutorial();
				resetDesktopIntro();
				sanitySystem.Reset();
				sanityEffects.Reset();
				puzzleWasSolved = false;
				puzzle3WasSolved = false;
				puzzle2WasSolved = false;
				beginDesktopIntro(!lateNetworkJoin);
			}
			if (currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled()) worldPlayed = true;
			estadoAnterior = currentGameState;
			// La introduccion y pausas (incluido perder foco) no consumen cordura.
			static bool corduraActivaAntes = false;
			const bool corduraActiva = currentGameState == GAME_STATE_PLAYING && fpsInputActive() &&
				!desktopIntroActive() && !stereoTestMode && !openXrManager.IsSessionRunning() && !retroCaptureFreezesWorld() && !runClock.Finished();
			if (corduraActiva)
			{
				const auto room = audio::ServerRoomFromScene(sceneObjects, animatedObjects);
				const glm::vec3 feet = physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : glm::vec3(0.0f);
				const bool inCore = room && audio::server::Contains(*room, feet.x, feet.y, feet.z);
				const float multiplier = audio::server::ExposureMultiplier(inCore, static_cast<float>(runClock.Elapsed()));
				sanitySystem.UpdateCoreExposure(static_cast<float>(delta), inCore);
				if (sanitySystem.Update(static_cast<float>(delta), multiplier))
					audioManager.playSound("sanity_heartbeat", sanitySystem.HeartbeatVolume() *
						(voiceVisible && voiceSubtitle.speaker == "Hirity" ? 0.42f : 1.0f));
				else if (!sanitySystem.HeartbeatActive())
					audioManager.stopSound("sanity_heartbeat");
				// The continuous glitch/message generator remains available for development, but low sanity no longer
				// injects permanent visual noise into normal play.
				sanityEffects.Update(static_cast<float>(delta), 0.0f);
			}
			else if (corduraActivaAntes)
			{
				audioManager.stopSound("sanity_heartbeat");
				sanitySystem.SuspendHeartbeat();
			}
			corduraActivaAntes = corduraActiva;
			// Include the wake-up; pause/debug/focus loss never use up play time.
			// Reading a note blocks movement but never the run clock (shared with everyone on a LAN host).
			const bool readingNote = openNote >= 0 && windowFocused && !showDebugPanels && !sceneEditor.IsEnabled() &&
				!fpsPaused && !questPanelOpen && !codeEntryOpen && networkGame.MayControlWorld();
			const bool sharedHostRunning = networkGame.IsHosting() &&
				networkGame.CurrentSessionPhase() == netgame::SessionPhase::Active;
			runClock.Advance(delta, currentGameState == GAME_STATE_PLAYING &&
				(fpsInputActive() || readingNote || sharedHostRunning) &&
				!stereoTestMode && !openXrManager.IsSessionRunning() && !retroCaptureFreezesWorld() &&
				!desktopIntroActive() &&
				(!networkGame.IsClient() || !networkGame.HasAuthoritativeRunClock()), !networkGame.IsClient());
			if (runClock.Result() == game::run::Outcome::TimeExpired && currentGameState == GAME_STATE_PLAYING) {
				openNote = -1;
				showGameplayOutcome();
			}
			if (networkGame.IsHosting() && runClock.Finished() &&
				networkGame.CurrentSessionPhase() != netgame::SessionPhase::Finished)
				networkGame.PublishSessionPhase(netgame::SessionPhase::Finished);
		}
		updateGameplayEnding(delta);
		updateDesktopIntro(static_cast<float>(delta), currentGameState == GAME_STATE_PLAYING && fpsInputActive());
		if (networkGame.IsHosting() && networkGame.CurrentSessionPhase() == netgame::SessionPhase::Intro &&
			!desktopIntroActive())
			networkGame.PublishSessionPhase(netgame::SessionPhase::Active);
		if (currentGameState == GAME_STATE_PLAYING)
		{
			if (fpsModeActive() && fpsInputActive() && openXrManager.IsFocused())
				turnFpsPlayer(openXrManager.ConsumeSnapTurnRadians());
			const bool ctrlPulsado = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
				glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS ||
				(gamepad.connected && gamepad.crouch > 0.0f && !openXrManager.IsSessionRunning());
			const bool controlPosturaActivo = fpsModeActive() && fpsControlActive();
			const float deltaPostura = (sceneEditor.IsEnabled() || (fpsModeActive() && !fpsInputActive()))
				? 0.0f : fps::ClampDelta(static_cast<float>(delta));
			if (!desktopIntroActive() && playerSpawnCrouchPending && controlPosturaActivo && ctrlPulsado)
				playerSpawnCrouchPending = false;
			physicsWorld.UpdatePlayerCrouch(
				playerSpawnCrouchPending || (!desktopIntroActive() && controlPosturaActivo && ctrlPulsado), deltaPostura);

			// Movimiento WASD
			// Teclado conserva el yaw de cámara; el stick VR sigue el yaw horizontal de la cabeza.
			physicsWorld.SetPlayerVelocity(glm::vec3(0.0f));
			{
				float stickX = 0.0f;
				float stickY = 0.0f;
				if (openXrManager.IsSessionRunning())
					openXrManager.GetLeftThumbstick(stickX, stickY);
				else if (gamepad.connected && !sceneEditor.IsEnabled()) {
					stickX = gamepad.moveX;
					stickY = gamepad.moveY;
				}
				glm::vec2 stickForward;
				const glm::vec3 cameraForward(static_cast<float>(n[0] - opvN.x),
					static_cast<float>(n[1] - opvN.y), static_cast<float>(n[2] - opvN.z));
				glm::vec3 headForward;
				const bool hasHeadForward = openXrManager.GetHeadForward(cameraForward, headForward);
				if (hasHeadForward) stickForward = glm::vec2(headForward.x, headForward.y);
				const glm::vec2* stickForwardOverride = openXrManager.IsSessionRunning() && hasHeadForward
					? &stickForward : nullptr;

				const bool analogMovePressed = (stickX * stickX + stickY * stickY) > 0.0001f;

				fps::MovementInput entrada;
				// The world runs while the Tab panel is open: the player state keeps updating (stamina recovers)
				// and only the requested input is zeroed.
				entrada.activo = !desktopIntroActive() && !sceneEditor.IsEnabled() && fpsInputActive() && physicsWorld.HasPlayerBody();
				entrada.wantsToMove = entrada.activo && (movementKeyPressed(window) || analogMovePressed);
				entrada.sprintRequested = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
					glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS ||
					(gamepad.connected && gamepad.sprint && !openXrManager.IsSessionRunning());
				entrada.enSuelo = physicsWorld.IsPlayerGrounded();
				entrada.crouchRatio = physicsWorld.CrouchFraction();
				entrada = app::GateMovementInput(entrada, fpsControlActive());
				const float speed = playerMovement.Update(static_cast<float>(delta), entrada);
				if (entrada.activo && fpsControlActive())
					moveFirstPersonPlayer(window, speed, stickX, stickY, stickForwardOverride);
				if (entrada.wantsToMove) {
					stepState = entrada.crouchRatio > 0.5f ? fps::StepState::Crouched :
						playerMovement.IsSprinting() ? fps::StepState::Sprint : fps::StepState::Walking;
				}
				staminaBar.Update(static_cast<float>(delta), playerMovement.StaminaFraction(), playerMovement.IsSprinting());
				staminaBar.exhaustion.Update(delta, playerMovement.IsExhausted(),
					entrada.activo && !retroCaptureFreezesWorld());
			}

			updatePhoneMotion(window, retroCaptureFreezesWorld() ? 0.0f : static_cast<float>(delta));
			const bool animacionPausada = retroCaptureFreezesWorld() || netgame::ShouldPauseGameWorld(
				currentGameState == GAME_STATE_PLAYING, sceneEditor.IsEnabled(), fpsPaused,
				windowFocused, openXrManager.IsSessionRunning(), networkGame.IsHosting());
			if (slidingPuzzle) slidingPuzzle->actualizar(animacionPausada ? 0.0f : static_cast<float>(delta));
			updateDemoDoor(animacionPausada ? 0.0f : static_cast<float>(delta));
			const auto inicioAnimacion = std::chrono::steady_clock::now();
			glb::UpdateAnimatedObjects(animatedObjects, animacionPausada ? 0.0f : static_cast<float>(delta));
			if (renderMetrics::enabled) renderMetrics::animacionMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicioAnimacion).count();
			if (openXrManager.IsSessionRunning() && fpsInputActive())
			{
				if (openXrManager.GatilloRecienPulsado())
				{
					handleInteractInput();
				}
				if (openXrManager.TriggerJustReleased() && throwChargeActive)
					throwHeldObject();

				if (openXrManager.LeftTriggerJustPressed())
					phoneFlashlightEnabled = !phoneFlashlightEnabled;
			}

			physicsScene->SyncKinematics(animatedObjects);
			updateHeldObject(!animacionPausada && !showDebugPanels && fpsModeActive() &&
				(!networkGame.IsHosting() || fpsInputActive()));
			physicsWorld.SetPaused(animacionPausada);
			const auto inicioFisica = std::chrono::steady_clock::now();
			physicsWorld.Update(static_cast<float>(delta));
			if (renderMetrics::enabled) renderMetrics::fisicaMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicioFisica).count();
			syncPlayerWithCamera();
			updateCameraBobbing(static_cast<float>(delta));
		}

		// Red: los mensajes se aplican aqui (hilo de juego). Offline: no hace nada.
		if (networkGame.IsHosting()) {
			const auto elapsedMs = static_cast<uint32_t>(std::clamp(runClock.Elapsed() * 1000.0, 0.0, 4294967.0));
			const bool clockActive = networkGame.CurrentSessionPhase() == netgame::SessionPhase::Active;
			networkGame.PublishRunClock(elapsedMs, runClock.Running() && clockActive, runClock.Finished(), static_cast<uint8_t>(runClock.Result()));
		}
		updateNetwork(glfwGetTime(), currentGameState == GAME_STATE_PLAYING);
		if (networkGame.IsHosting()) {
			std::vector<netgame::NetworkGame::WaterEscapeRequest> requests;
			networkGame.TakeWaterEscapeRequests(requests);
			for (const auto& request : requests) {
				if (!runClock.Running() || runClock.Result() != game::run::Outcome::None ||
					networkGame.CurrentSessionPhase() != netgame::SessionPhase::Active) break;
				game::interaction::ValidateRemoteWaterEscape(interactionBindings(), request);
			}
		}
		game::interaction::UpdateSlidingPuzzleNetwork(interactionBindings());
		if (networkGame.IsClient()) {
			netgame::SessionPhase phase;
			const bool hasNewSessionPhase = networkGame.TakeSessionPhase(phase);
			netgame::RunClockState snapshot;
			const game::run::Outcome resultBefore = runClock.Result();
			if (networkGame.TakeRunClock(snapshot))
				runClock.ApplyAuthority(snapshot.elapsedMs / 1000.0, (snapshot.flags & 1) != 0,
					(snapshot.flags & 2) != 0, static_cast<game::run::Outcome>((snapshot.flags >> 2) & 3));
			// The host's clock decides the result, whatever order it and the phase arrive in, and even
			// while this player is in a local menu.
			if (resultBefore == game::run::Outcome::None && runClock.Result() != game::run::Outcome::None &&
				currentGameState != GAME_STATE_RESULT) {
				currentGameState = GAME_STATE_PLAYING;
				showGameplayOutcome();
			}
			else if (hasNewSessionPhase && currentGameState != GAME_STATE_RESULT &&
				phase != netgame::SessionPhase::Waiting && phase != netgame::SessionPhase::Finished)
				currentGameState = GAME_STATE_PLAYING;
		}

		// Una sola consulta de Bullet por fotograma; el HUD y E consumen el mismo objetivo.
		updateHiritiBehaviour(!desktopIntroActive() && !retroCaptureFreezesWorld() && currentGameState == GAME_STATE_PLAYING &&
			fpsInputActive() && !openXrManager.IsSessionRunning(),
			!desktopIntroActive() && !retroCaptureFreezesWorld() && currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() && !networkGame.IsClient(),
			(retroCaptureFreezesWorld() || currentGameState != GAME_STATE_PLAYING || sceneEditor.IsEnabled()) ? 0.0f : static_cast<float>(delta));
		updateHiritiNetwork();
		audioManager.setMenuMusic(currentGameState == GAME_STATE_MAIN_MENU && !retroCaptureFreezesWorld());
		updateAmbientSound(currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled(),
			static_cast<float>(delta));
		{
			// Player audio levels, applied when they change (and on the first frame).
			static std::array<float, 5> applied{ -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
			const std::array<float, 5> wanted{ retroSettings.audioMenuMusic, retroSettings.audioGameMusic,
				retroSettings.audioVoices, retroSettings.audioServers, retroSettings.audioFootsteps };
			if (wanted != applied) {
				applied = wanted;
				audioManager.setChannelLevels(wanted[0], wanted[3], wanted[4]);
				const auto& mix = audioManager.editorSettings();
				audioManager.setMix(mix.effects, mix.ambience, wanted[1]);
				hirityVoiceVolume() = wanted[2];
			}
		}
		audioManager.updateMusic();
		// The ambience starts during the wake-up; walking remains blocked by the intro.
		const bool environmentActive = currentGameState == GAME_STATE_PLAYING && fpsInputActive() &&
			!retroCaptureFreezesWorld() && !stereoTestMode && !openXrManager.IsSessionRunning() && physicsWorld.HasPlayerBody();
		audioManager.updateHirityDucking((voiceVisible && voiceSubtitle.speaker == "Hirity") || hirityHorrorEffects().tension > 0.2f,
			static_cast<float>(delta));
		glm::vec3 lampListener(0.0f);
		bool lampListenerValid = false;
		if (environmentActive) {
			glm::vec3 listener, direction;
			gazeOriginAndDirection(listener, direction);
			const float length = glm::length(direction);
			if (std::isfinite(length) && length > 1e-5f) {
				direction /= length;
				audioManager.updateListener(listener.x, listener.y, listener.z, direction.x, direction.y, direction.z);
				lampListener = listener;
				lampListenerValid = true;
			}
		}
		environmentAudio.Update(audioManager, animatedObjects, delta, environmentActive,
			physicsWorld.HasPlayerBody() && physicsWorld.IsPlayerGrounded(),
			desktopIntroActive() ? fps::StepState::Idle : stepState,
			physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : glm::vec3(0.0f),
			game::inventory::kLockedDoorId, takeGameplayDoorUnlockPlayback());
		audioManager.updateLampHum(environmentActive && lampListenerValid ? audio::CeilingLampSources(sceneObjects) : std::vector<CeilingLampSource>{},
			lampListener, delta, environmentActive && lampListenerValid);
		audio::UpdateServerAmbience(audioManager, sceneObjects, animatedObjects,
			lampListener, delta, environmentActive && lampListenerValid, static_cast<float>(runClock.Elapsed()));

		// Tab panel: closes when the game is no longer a local desktop session. Door/key messages follow the run.
		updateInventoryPanel();
		updateGameplayFeedback(static_cast<float>(delta), currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled());

		updateCurrentInteractionTarget(currentGameState == GAME_STATE_PLAYING && !desktopIntroActive());
		updateNavigation(static_cast<float>(delta), !desktopIntroActive() && !retroCaptureFreezesWorld() && currentGameState == GAME_STATE_PLAYING && !fpsPaused);
		updateGameplayTutorial(!desktopIntroActive() && !retroCaptureFreezesWorld() && currentGameState == GAME_STATE_PLAYING && fpsInputActive() && !sceneEditor.IsEnabled());

		// La linterna se ancla durante el dibujo, una vez calculada la ViewMatrix actual.
		if (currentGameState != GAME_STATE_PLAYING) llumGL[3].encesa = false;
		const auto inicioLuces = std::chrono::steady_clock::now();
		rendering::server_activity::SetTime(runClock.Elapsed());
		{
			// V7.5: secuencia del agua en los servidores (una sola vez; la fase la marca run::Clock tras la validacion).
			static game::run::FinalCueTracker finalCues;
			const double finalTime = runClock.FinalSequenceTime();
			rendering::final_sequence::Apply(finalTime, runClock.Result() == game::run::Outcome::Escaped, runClock.Elapsed(), runClock.FinalSequenceSerial());
			if (finalTime >= 0.0 && rendering::final_sequence::Current().impactRack < 0) rendering::final_sequence::SetImpactFromScene(sceneObjects);
			const auto cues = finalCues.Advance(finalTime);
			if (cues.splash) audioManager.playOneShot("assets/audio/sfx/final_short_circuit.wav", audioManager.editorSettings().effects);
			if (cues.hirityReact) hiritiAnimator.ReactFace(1, 2.6f);
		}
		// Temporary reaction of the infection to real Hirity state (speaking line, distress events); it never
		// moves the permanent progression, which only follows runClock.
		{
			static rendering::infection::ActivityEnvelope infectionActivity;
			static bool previousPlaying = false;
			const bool playing = currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled();
			if (!playing || !previousPlaying) infectionActivity.Reset();
			previousPlaying = playing;
			const int anomalies = consumeHirityAnomalyEvents();
			if (playing) infectionActivity.Update(static_cast<float>(delta), voiceVisible && voiceSubtitle.speaker == "Hirity", anomalies);
			rendering::infection::SetActivity(infectionActivity.Value());
		}
		updateSceneLights();
		updateMenuStorm(currentGameState == GAME_STATE_MAIN_MENU && !sceneEditor.IsEnabled() &&
			!stereoTestMode && !openXrManager.IsSessionRunning() && !retroCaptureEnabled(), delta);
		if (renderMetrics::enabled) renderMetrics::lucesMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicioLuces).count();

		retroCaptureBeforeUi(window);
		draw_Menu_ImGui();
		if (sceneEditor.ConsumeRebuildPhysicsRequest())
		{
			std::string errorEditor;
			if (!rebuildPhysicsAfterEditing(errorEditor))
			{
				std::cerr << "No se pudo actualizar Bullet tras cambiar instancias GLB: " << errorEditor << '\n';
				sceneEditor.ReportStatus("Physics rebuild failed: " + errorEditor, true);
			}
		}
		if (sceneEditor.ConsumeSaveRequest())
		{
			std::string errorGuardado;
			if (sceneSerializer.SaveScene(sceneObjects, sceneAnimatedData, errorGuardado))
			{
				sceneEditor.MarkSaved();
				sceneEditor.ReportStatus("Saved: " + sceneSerializer.Ruta().filename().string());
				std::cout << "Escena guardada en " << sceneSerializer.Ruta() << '\n';
				if (!sceneSerializer.RutaFuente().empty())
					std::cout << "Copia fuente actualizada en " << sceneSerializer.RutaFuente() << '\n';
				if (sceneEditor.ConsumeCloseAfterSave()) glfwSetWindowShouldClose(window, GLFW_TRUE);
			}
			else
			{
				sceneEditor.ReportStatus("Save failed: " + errorGuardado, true);
				std::cerr << "No se guardó la escena: " << errorGuardado << '\n';
			}
		}
		if (sceneEditor.ConsumeCloseConfirmed()) glfwSetWindowShouldClose(window, GLFW_TRUE);
		if (sceneEditor.ConsumePlayEntry())
		{
			std::string errorEditor;
			if (!rebuildPhysicsAfterEditing(errorEditor))
			{
				std::cerr << "No se pudo reconstruir Bullet al salir del editor: " << errorEditor << '\n';
				sceneEditor.SetActive(true);
			}
			else
			{
				physicsWorld.SetPlayerVelocity(glm::vec3(0.0f));
				if (networkGame.IsActive() && networkGame.IsHosting())
				{
					std::vector<netgame::SceneObjectState> estados;
					if (!captureNetworkSceneState(estados) || !networkGame.SetSceneState(estados, true))
						sceneEditor.ReportStatus("La sesión solo replica objetos existentes; no se sincronizaron altas, bajas o IDs no válidos.", true);
				}
			}
			// Sin saltos: se descartan el ultimo cursor, los deltas del raton y la referencia del balanceo.
			fpsHasPreviousPosition = false;
			mouseDeltaX = mouseDeltaY = 0.0;
			hasPreviousFrameFeet = false;
			syncFpsCursor(window);
		}

		// Con VR en marcha, la escena se dibuja en el visor (y se refleja en la ventana). Sin VR, o si el visor
		// no está mostrando imagen, se dibuja la vista de escritorio con normalidad.
		{
			static bool vrEnMarchaAntes = false;
			const bool vrEnMarcha = openXrManager.IsSessionRunning();
			if (vrEnMarcha != vrEnMarchaAntes)
			{	// xrWaitFrame ya marca el ritmo del visor: la sincronía vertical del monitor lo frenaría
				glfwSwapInterval(vrEnMarcha ? 0 : 1);
				vrEnMarchaAntes = vrEnMarcha;
			}

			// Editor, F2 y OpenXR conservan la presentacion anterior.
			const bool retroActivo = retro::IsActive(retroSettings, sceneEditor.IsEnabled(), stereoTestMode, vrEnMarcha);
			applyEnvironmentTextureFilter(retroActivo);
			const bool vrDibujado = !sceneEditor.IsEnabled() && vrEnMarcha && drawVrScene();
			if (!vrDibujado)
			{
				// Guardamos el tamaño real de la ventana antes de cambiar w y h para el FBO PS1
				int winW = 0, winH = 0;
				glfwGetFramebufferSize(window, &winW, &winH);

				// EDIT: resolución nativa.
				// PLAY: resolución interna del preset retro (sin efectos = 960x540).
				const bool modoEditor = sceneEditor.IsEnabled();
				const retro::Size interna = retro::InternalSize(retroSettings, retroActivo, winW, winH);
				if (!modoEditor)
					ps1.Resize(interna.width, interna.height);

				glBindFramebuffer(
					GL_FRAMEBUFFER,
					modoEditor ? 0 : ps1.fbo
				);

				w = modoEditor ? winW : ps1.width;
				h = modoEditor ? winH : ps1.height;

				glViewport(0, 0, w, h);
				OnPaint(window);


				// Solo escalar durante PLAY. Sin efectos (o sin shader) se usa el blit de siempre.
				if (!modoEditor)
				{
					if (retroActivo && postFx.Ready())
					{
						const auto inicioPostFx = std::chrono::steady_clock::now();
						beginGpuPostQuery();
						const bool sanityVisualsActive = currentGameState == GAME_STATE_PLAYING && fpsInputActive() &&
							!desktopIntroActive() && !sceneEditor.IsEnabled() && !stereoTestMode && !openXrManager.IsSessionRunning();
						const float sanityLevel = sanityVisualsActive ? sanitySystem.Insanity() : 0.0f;
						const float coreExposureEffect = sanityVisualsActive ? sanitySystem.Exposure() : 0.0f;
						postFx.Draw(ps1.color, { ps1.width, ps1.height }, winW, winH, retroSettings,
							sanityLevel, coreExposureEffect, sanityVisualsActive ? sanitySystem.PuzzleEffect() : 0.0f);
						endGpuPostQuery();
						if (renderMetrics::enabled) renderMetrics::retroPostMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicioPostFx).count();
					}
					else
					{
						glBindFramebuffer(GL_READ_FRAMEBUFFER, ps1.fbo);
						glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

						glBlitFramebuffer(
							0, 0, ps1.width, ps1.height,
							0, 0, winW, winH,
							GL_COLOR_BUFFER_BIT,
							GL_NEAREST
						);
					}
				}

				// Restaurar framebuffer y dimensiones reales.
				glBindFramebuffer(GL_FRAMEBUFFER, 0);

				w = winW;
				h = winH;

				glViewport(0, 0, winW, winH);

			}

			// Renderizado final de ImGui e intercambio de buffers
			ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
			retroCaptureAfterUi(window);
			app::input::script::AfterUi(window);
			glfwSwapBuffers(window);
		}
	}
	// Close the secondary output before releasing the USB route/device.
	audioManager.stopAllOneShots();
	audioManager.configureHirityOutput(0, app::input::Settings().voiceGain, false);
	ds4Hid.setMotors(0, 0);
	ds4Hid.setLightbar(0, 0, 0);
	ds4Hid.shutdown();
}
