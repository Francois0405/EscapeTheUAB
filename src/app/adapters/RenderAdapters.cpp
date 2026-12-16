#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/scene/SceneRuntime.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/RenderAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/legacy_vgi/VgiStatusBar.h"
#include "src/app/render/GpuFrameTimer.h"
#include "src/app/render/HandheldDevices.h"
#include "src/app/render/MaterialTextures.h"
#include "src/app/render/SceneLighting.h"
#include "src/app/render/RetroCapture.h"
#include "src/rendering/NightApparition.h"
#include "src/gameplay/slidingPuzzle/slidingPuzzleObj.h"
#include "src/rendering/AccentSurfaces.h"

// State used only by this file.
namespace
{
	const glm::vec3 demoDoorHalfSize(0.05f, 0.5f, 1.0f);   // puerta de 1 m de ancho, 10 cm de grosor y 2 m de alto
	const glm::vec3 demoDoorHinge(6.0f, -0.5f, -1.7f);      // punto del mundo (a ras de suelo)
}

// Viewport i dibuix del fotograma: implementacions a src/rendering/RuntimeRenderer.cpp.
RuntimeRenderer& runtimeRenderer()
{
	static RuntimeRenderer renderizador{
		.w = w,
		.h = h,
		.width_old = width_old,
		.height_old = height_old,
		.projeccio = projeccio,
		.camera = camera,
		.Vis_Polar = Vis_Polar,
		.OPV = OPV,
		.OPV_G = OPV_G,
		.opvN = opvN,
		.n = n,
		.pan = pan,
		.tr_cpv = tr_cpv,
		.tr_cpvF = tr_cpvF,
		.ViewMatrix = ViewMatrix,
		.ProjectionMatrix = ProjectionMatrix,
		.c_fons = c_fons,
		.col_obj = col_obj,
		.objecte = objecte,
		.mida = mida,
		.pas = pas,
		.front_faces = front_faces,
		.oculta = oculta,
		.test_vis = test_vis,
		.back_line = back_line,
		.ilumina = ilumina,
		.llum_ambient = llum_ambient,
		.llumGL = llumGL,
		.ifixe = ifixe,
		.ilum2sides = ilum2sides,
		.eixos = eixos,
		.grid = grid,
		.hgrid = hgrid,
		.statusB = statusB,
		.stereoTestMode = stereoTestMode,
		.shader_programID = shader_programID,
		.eixos_programID = eixos_programID,
		.eixos_Id = eixos_Id,
		.shaderEixos = shaderEixos,
		.shaderLighting = shaderLighting,
		.sceneEditor = sceneEditor,
		.openXrManager = openXrManager,
		.lastVrHead = lastVrHead,
		.hasVrHead = hasVrHead,
		.configura_Escena = [] { configura_Escena(); },
		.dibuixa_Escena = [] { dibuixa_Escena(); },
		.Barra_Estat = [] { Barra_Estat(); },
		.cameraVisualOffset = [] { return cameraVisualOffset(); },
		.cameraSanityLookOffset = [] { return cameraSanityLookOffset(); },
		.cameraFovDegrees = [] { return hirityHorrorFovDegrees(); },
		.piesJugador = [] { return physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : feetPositionFromCamera(); },
		.alturaOjosJugador = [] { return physicsWorld.PlayerEyeHeight(); },
		.cinematicMenuCameraActive = [] { return currentGameState == GAME_STATE_MAIN_MENU; }
	};
	return renderizador;
}

void OnSize(GLFWwindow* window, int width, int height) { runtimeRenderer().OnSize(window, width, height); }

void OnFramebufferSize(GLFWwindow* window, int width, int height) { runtimeRenderer().OnFramebufferSize(window, width, height); }

bool drawVrScene() { return runtimeRenderer().drawVrScene(); }

void OnPaint(GLFWwindow* window) { runtimeRenderer().OnPaint(window); }

// configura_Escena: Funcio que configura els parametres de Model i dibuixa les
//                   primitives OpenGL dins classe Model
void configura_Escena() {

// Aplicar Transformacions Geometriques segons persiana Transformacio i Quaternions
	GTMatrix = instancia(transf, TG, TGF);
}

void dibuixa_Escena()
{
	const bool result = currentGameState == GAME_STATE_RESULT;
	const bool defeat = result && runClock.Result() == game::run::Outcome::TimeExpired && runClock.EndingActive();
	const int face = defeat ? rendering::night::kScaryFace : hiritiAnimator.FaceVariant();
	if (!sceneEditor.IsEnabled())
		scene::runtime::EnsureHirityFaceModelLoaded(sceneBindings(), face);

	// Until the phone is picked up the player has no light: Hirity's face keeps its own minimum brightness.
	// Follows the intro state (not a timer) and fades; a skipped or finished intro never turns it back on.
	static float introFill = 0.0f;
	static double lastFill = glfwGetTime();
	const double fillNow = glfwGetTime();
	const float fillStep = static_cast<float>(std::clamp(fillNow - lastFill, 0.0, 0.1));
	lastFill = fillNow;
	const float fillTarget = !sceneEditor.IsEnabled() && !result && desktopIntroPhoneOnDesk() ? 0.55f : 0.0f;
	introFill += std::clamp(fillTarget - introFill, -0.8f * fillStep, 0.8f * fillStep);

	// Local help towards the classroom exit after a long search.
	static game::help::ExitHint exitHint;
	if (result || currentGameState == GAME_STATE_MAIN_MENU) exitHint.Reset();
	bool exitClosed = true;
	for (const auto& door : animatedObjects.objetos)
		if (door.id == game::help::kClassroomExitDoorId) exitClosed = door.estado == glb::DoorState::Closed;
	const float exitHighlight = exitHint.Update(!desktopIntroPhoneOnDesk() && game::help::InStartingClassroom(
		physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : feetPositionFromCamera()),
		exitClosed, currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled(), fillStep);

	static game::help::ChemistryHelp chemistryHelp;
	if (result || currentGameState == GAME_STATE_MAIN_MENU) chemistryHelp.Reset();
	else if (chemicalPuzzle) {
		bool nearBench = false;
		const glm::vec3 feet = physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : feetPositionFromCamera();
		for (const auto& object : sceneObjects)
			if (object.id == "obj_plantaPuzle2") nearBench = glm::distance(glm::vec2(object.position), glm::vec2(feet)) < 5.0f;
		const bool solved = chemicalPuzzle->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto ||
			chemicalPuzzle->tarjetaVerdeRecogida();
		if (const int event = chemistryHelp.Update(solved, nearBench,
			currentGameState == GAME_STATE_PLAYING && !fpsPaused && !showDebugPanels &&
			!sceneEditor.IsEnabled() && networkGame.MayControlWorld(), fillStep); event != 0)
			plaqueQueue.Push({event == game::help::ChemistryHelp::kSolved ? game::plaques::Kind::Completed : game::plaques::Kind::Hint,
				game::help::ChemistryHelp::Text(event), event == game::help::ChemistryHelp::kSolved});
	}

	// After a minute without finding a hidden piece, mark the pending ones for this player.
	static game::help::PieceHelp pieceHelp;
	if (result || currentGameState == GAME_STATE_MAIN_MENU) pieceHelp.Reset();
	const bool piecesPending = slidingPuzzle && slidingPuzzle->piezasEncontradas() < slidingPuzzle->piezasEscondidas();
	const float pieceStrength = pieceHelp.Update(piecesPending && !desktopIntroPhoneOnDesk(),
		slidingPuzzle ? slidingPuzzle->piezasEncontradas() : 0,
		currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() &&
		glfwGetWindowAttrib(glfwGetCurrentContext(), GLFW_FOCUSED) != 0, fillStep);
	std::array<int, 2> pendingPieces{-1, -1};
	if (piecesPending)
		for (int slot = 0; slot < 2; ++slot) {
			const int index = slidingPuzzle->indiceCopia(slot == 0 ? 6 : 14);
			if (slidingPuzzle->piezaEscondidaPendiente(index)) pendingPieces[slot] = index;
		}
	const bool sanityVisualsActive = currentGameState == GAME_STATE_PLAYING && fpsInputActive() &&
		!desktopIntroActive() && !sceneEditor.IsEnabled() && !stereoTestMode && !openXrManager.IsSessionRunning();

	RenderLegacyVgiScene({
		.shader_programID = shader_programID,
		.eixos_programID = eixos_programID,
		.eixos_Id = eixos_Id,
		.ProjectionMatrix = ProjectionMatrix,
		.ViewMatrix = ViewMatrix,
		.SkyBoxCube = SkyBoxCube,
		.skC_programID = skC_programID,
		.cubemapTexture = cubemapTexture,
		.Vis_Polar = Vis_Polar,
		.eixos = eixos,
		.grid = grid,
		.hgrid = hgrid,
		.objecte = objecte,
		.col_obj = col_obj,
		.sw_material = sw_material,
		.textura = textura,
		.texturesID = texturesID,
		.textura_map = textura_map,
		.tFlag_invert_Y = tFlag_invert_Y,
		.npts_T = npts_T,
		.PC_t = PC_t,
		.pas_CS = pas_CS,
		.sw_Punts_Control = sw_Punts_Control,
		.dibuixa_TriedreFrenet = dibuixa_TriedreFrenet,
		.ObOBJ = ObOBJ,
		.GTMatrix = GTMatrix,
		.optimizedRendering = optimizedRendering,
		.sceneIndirectIntensity = sceneIndirectIntensity,
		.sceneBaseAmbientIntensity = sceneBaseAmbientIntensity,
		.sceneDirectLightScale = sceneDirectLightScale,
		.lightingDiagnosticMode = lightingDiagnosticMode,
		.sceneGroundBounceColor = sceneGroundBounceColor,
		.sceneSkyBounceColor = sceneSkyBounceColor,
		.labLampsEnabled = labLampsEnabled,
		.llumGL = llumGL,
		.showHeldViewModel = retroSettings.heldViewModel && !result && currentGameState != GAME_STATE_MAIN_MENU && !stereoTestMode && !openXrManager.IsSessionRunning(),
		.desktopFlashlightShadows = !stereoTestMode && !openXrManager.IsSessionRunning(),
		.fogDensity = retro::IsActive(retroSettings, sceneEditor.IsEnabled(), stereoTestMode,
			openXrManager.IsSessionRunning()) ? retroSettings.fogDensity : 0.0f,
		.sanityInsanity = sanityVisualsActive ? sanitySystem.Insanity() : 0.0f,
		.sanityTime = sanityVisualsActive ? static_cast<float>(glfwGetTime()) : 0.0f,
		.showPhone = showPhone && !result && currentGameState != GAME_STATE_MAIN_MENU,
		.introPhoneOnDesk = desktopIntroPhoneOnDesk(),
		.introPhoneWorldMatrix = desktopIntroPhoneWorldMatrix(),
		.phoneOBJ = phoneOBJ,
		.phoneScale = phoneScale,
		.phoneScreenTexture = desktopPhoneScreenTexture(),
		.phoneScreenAlpha = stereoTestMode || openXrManager.IsSessionRunning() ? 0.0f : desktopFlashlightNoticeAlpha(),
		.phoneRaisedLocalMatrix = raisedPhoneLocalMatrix(
			stereoTestMode || openXrManager.IsSessionRunning() ? 0.0f : desktopFlashlightNoticeLift()),
		.sceneObjects = sceneObjects,
		.hirityFaceVariant = face,
		.hirityGazeWeight = hiritiAnimator.HasGaze() ? hiritiAnimator.GazeWeight() : 0.0f,
		.hirityGazeRotation = hiritiAnimator.VisualGaze(),
		.roomModels = roomModels,
		.sceneEditor = sceneEditor,
		.physicsScene = physicsScene,
		.demoDoorHalfSize = demoDoorHalfSize,
		.demoDoorHinge = demoDoorHinge,
		.demoDoorAngle = demoDoorAngle,
		.fallingCubeDemo = fallingCubeDemo,
		.animatedObjectsReady = animatedObjectsReady,
		.animatedObjects = animatedObjects,
		.showColliders = showColliders,
		.physicsWorld = physicsWorld,
		.networkGame = networkGame,
		.beginGpuQuery = beginGpuQuery,
		.updatePhongOccluders = updatePhongOccluders,
		.fpsModeActive = fpsModeActive,
		.leftControllerWorldMatrix = leftControllerWorldMatrix,
		.currentPhoneLocalMatrix = currentPhoneLocalMatrix,
		.updatePhoneFlashlight = updatePhoneFlashlight,
		.uploadPhoneFlashlight = uploadPhoneFlashlight,
		.materialTexture = materialTexture,
		.materialNormalTexture = materialNormalTexture,
		.drawVrControllerRay = drawVrControllerRay,
		.endGpuQuery = endGpuQuery,
		.drawWorldDust = [] {
			if (currentGameState != GAME_STATE_PLAYING || sceneEditor.IsEnabled() || !retroSettings.dustParticles ||
				stereoTestMode || openXrManager.IsSessionRunning() || !fpsModeActive()) return;
			beginGpuDustQuery();
			drawAmbientDust(retroSettings.dustBudget, retroCaptureEnabled() ? 2.0f : static_cast<float>(glfwGetTime()));
			endGpuDustQuery();
		},
		.menuStorm = currentGameState == GAME_STATE_MAIN_MENU && !sceneEditor.IsEnabled() &&
			!stereoTestMode && !openXrManager.IsSessionRunning() ? menuStormStrength() : 0.0f,
		.fixedSceneLights = ifixe,
		.defeatEndingTime = defeat ? static_cast<float>(runClock.EndingTime()) : -1.0f,
		.exitHighlight = exitHighlight,
		.scareTime = behindScare.Visible() ? behindScare.Time() : -1.0f,
		.pieceHelp = pieceStrength,
		.pieceHelpObjects = pendingPieces,
		.hirityIntroFill = introFill,
	});
}
