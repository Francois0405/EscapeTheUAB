#include "src/rendering/HirityGaze.h"
#include "LegacyVgiSceneRenderer.h"
#include "src/rendering/LightingFeatureMask.h"
#include "src/rendering/ServerActivity.h"
#include "src/rendering/InfectionRenderer.h"
#include "src/rendering/HirityOverload.h"
#include "src/rendering/FinalSequenceVisuals.h"
#include "src/rendering/VictoryFxGpu.h"
#include "src/rendering/InfectionTimeline.h"
#include "NightApparition.h"
#include "src/rendering/SceneLightUniforms.h"
#include "src/rendering/LocalFill.h"
#include "src/rendering/AccentFixtures.h"
#include "src/rendering/SignGlow.h"
#include "src/rendering/PhoneScreenQuad.h"
#include "src/gameplay/interaction/HelpTimers.h"

#include "GlbDrawing.h"
#include "FrustumCulling.h"
#include "FlashlightShadow.h"
#include "HeldViewModel.h"
#include "RenderMetrics.h"
#include "UniformCache.h"
#include "WindowGlassPass.h"
#include "BloodDecal.h"
#include "NavSigns.h"
#include "MenuStorm.h"
#include "visualitzacio.h"
#include "src/animation/DoorAnimation.h"
#include "src/editor/SceneEditor.h"
#include "src/networking/replication/NetAvatar.h"
#include "src/networking/replication/NetGame.h"
#include "src/physics/ColliderDrawing.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/scene/SceneLoader.h"
#include "src/scene/escena.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <utility>

namespace
{
	int LocalHeldObject(const SceneRenderContext& ctx)
	{
		const int local = ctx.physicsScene->GrabbedObject();
		const bool cliente = ctx.networkGame.IsClient();
		if (local >= 0 || !cliente) return local;
		std::vector<std::uint32_t> hashes;
		hashes.reserve(ctx.sceneObjects.size());
		for (const SceneObject& obj : ctx.sceneObjects) hashes.push_back(netgame::HashId(obj.id));
		return viewmodel::SelectLocalHeld(local, cliente,
			ctx.networkGame.DynamicObjectOfPeer(ctx.networkGame.LocalPeerId()), hashes);
	}

	// Entrada suave: 0.15 s desde que cambia el objeto sostenido.
	float HeldSlide(int held)
	{
		static int anterior = -1;
		static double desde = 0.0;
		if (held != anterior) { anterior = held; desde = glfwGetTime(); }
		return std::clamp(static_cast<float>((glfwGetTime() - desde) / 0.15), 0.0f, 1.0f);
	}
	struct WorldGeometry
	{
		COBJModel* model = nullptr;
		std::vector<glm::mat4> matrices;
	};
	WorldGeometry GetWorldGeometry(const SceneRenderContext& ctx, std::size_t i)
	{
		const SceneObject& obj = ctx.sceneObjects[i];
		WorldGeometry result;
		auto it = ctx.roomModels.find(obj.modelo);
		const bool localHirity = obj.id == "hiriti" && !ctx.sceneEditor.IsEnabled();
		if (localHirity)
		{
			const auto alternativa = ctx.roomModels.find("hirity/" + std::to_string(ctx.hirityFaceVariant));
			if (alternativa != ctx.roomModels.end()) it = alternativa;
		}

		if (it == ctx.roomModels.end()) return result;

		// Un muro paramétrico se dibuja como paños generados al vuelo. El OBJ compartido
		// sigue intacto y el material/UV de mundo se comparte entre todas las secciones.
		std::vector<glm::mat4> matrices;
		if (obj.pared.presente && !obj.pared.aperturas.empty())
		{
			std::vector<SceneWallSection> secciones;
			std::string errorPared;
			if (GenerateWallSections(glm::abs(obj.escala), obj.pared.aperturas, secciones, errorPared))
			{
				const glm::mat4 giro = glm::rotate(glm::mat4(1.0f), glm::radians(obj.eulerRotation.z), glm::vec3(0, 0, 1));
				for (const auto& seccion : secciones)
				{
					glm::mat4 m = glm::translate(glm::mat4(1.0f), obj.position + glm::vec3(giro * glm::vec4(seccion.centroLocal, 0.0f)));
					m = glm::rotate(m, glm::radians(obj.eulerRotation.z), glm::vec3(0, 0, 1));
					matrices.push_back(glm::scale(m, seccion.mitad));
				}
			}
			else std::cerr << "Pared paramétrica '" << obj.id << "' inválida: " << errorPared << '\n';
		}
		if (matrices.empty()) matrices.push_back(ctx.sceneEditor.IsEnabled()
			? physics::ObjectMatrix(obj) : ctx.physicsScene->VisualMatrixOf(static_cast<int>(i), obj));
		if (localHirity && ctx.hirityGazeWeight > 0.0f && matrices.size() == 1)
		{
			matrices.front() = rendering::BlendHirityGaze(matrices.front(), ctx.hirityGazeRotation, ctx.hirityGazeWeight);
		}
		result.model = it->second.get();
		result.matrices = std::move(matrices);
		return result;
	}

	rendering::FlashlightShadow flashlightShadow;
	rendering::accent::DesktopFixtures accentFixtures;

	bool DrawFlashlightShadow(const SceneRenderContext& ctx, int held, float heldSlide)
	{
		const auto& light = ctx.llumGL[3];
		if (!ctx.desktopFlashlightShadows || !light.encesa || ctx.sceneEditor.IsEnabled() ||
			!ctx.physicsScene || glGetUniformLocation(ctx.shader_programID, "uFlashlightShadowEnabled") < 0)
			return false;
		return flashlightShadow.Render(
			glm::vec3(light.posicio.x, light.posicio.y, light.posicio.z),
			glm::vec3(light.spotdirection.x, light.spotdirection.y, light.spotdirection.z),
			[&](GLuint program, const glm::mat4& vp)
			{
				const GLint modelLocation = glGetUniformLocation(program, "modelMatrix");
				for (std::size_t i = 0; i < ctx.sceneObjects.size(); ++i)
				{
					if (!ctx.sceneObjects[i].visible || !ctx.sceneEditor.IsObjectVisible(i) ||
						!ctx.physicsScene->IsObjectEnabled(static_cast<int>(i))) continue;
					auto geometry = GetWorldGeometry(ctx, i);
					if (!geometry.model) continue;
					Vector3D lo{}, hi{};
					const bool hasBounds = geometry.model->GetLocalBounds(lo, hi);
					// First-person substitute is not part of the world shadow geometry.
					if (static_cast<int>(i) == held && hasBounds)
					{
						const auto& obj = ctx.sceneObjects[i];
						glm::mat4 viewModel(1.0f);
						if (viewmodel::Build({obj.id, obj.eulerRotation, obj.escala,
							glm::vec3(lo.fX,lo.fY,lo.fZ), glm::vec3(hi.fX,hi.fY,hi.fZ)},
							ctx.ViewMatrix, ctx.ProjectionMatrix, heldSlide, viewModel)) continue;
					}
					for (const auto& matrix : geometry.matrices)
					{
						if (hasBounds && BoxOutsideFrustum(vp, matrix,
							glm::vec3(lo.fX,lo.fY,lo.fZ), glm::vec3(hi.fX,hi.fY,hi.fZ))) continue;
						glUniformMatrix4fv(modelLocation, 1, GL_FALSE, &matrix[0][0]);
						geometry.model->DrawShadowDepth();
					}
				}
				if (ctx.animatedObjectsReady && ctx.sceneEditor.ShowAnimated())
					glb::DrawAnimatedObjects(ctx.animatedObjects, program, vp, true, true);
			});
	}
}

void ReleaseFlashlightShadow() { accentFixtures.Release(); flashlightShadow.Destroy(); rendering::ReleaseBloodDecals(); rendering::ReleaseNavSigns(); }

void RenderLegacyVgiScene(const SceneRenderContext& ctx)
{
	const auto inicioEscena = std::chrono::steady_clock::now();
	glcache::enabled = ctx.optimizedRendering;
	ctx.beginGpuQuery();
	if (ctx.defeatEndingTime >= rendering::night::kStageAt)
	{
		// Isolated shot: actual Hirity geometry with its scary material. No physics
		// mutation, scene objects, world lights, flashlight, held model or occluders.
		const GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
		const GLboolean cull = glIsEnabled(GL_CULL_FACE);
		GLboolean depthMask = GL_TRUE;
		GLint depthFunc = GL_LESS;
		GLfloat background[4]{};
		glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
		glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
		glGetFloatv(GL_COLOR_CLEAR_VALUE, background);
		glEnable(GL_DEPTH_TEST);
		glDepthMask(GL_TRUE);
		glDepthFunc(GL_LESS);
		glDisable(GL_CULL_FACE);
		glClearColor(0.006f, 0.012f, 0.012f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		for (std::size_t i = 0; i < ctx.sceneObjects.size(); ++i)
		{
			if (ctx.sceneObjects[i].id != "hiriti") continue;
			auto model = ctx.roomModels.find("hirity/" + std::to_string(ctx.hirityFaceVariant));
			if (model == ctx.roomModels.end()) model = ctx.roomModels.find(ctx.sceneObjects[i].modelo);
			Vector3D lo{}, hi{};
			if (model == ctx.roomModels.end() || !model->second || !model->second->GetLocalBounds(lo, hi)) break;
			const glm::mat4 matrix = rendering::night::ApparitionMatrix(ctx.ViewMatrix,
				{lo.fX,lo.fY,lo.fZ}, {hi.fX,hi.fY,hi.fZ}, ctx.defeatEndingTime);
			glUseProgram(ctx.shader_programID);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uLightingDebugMode"), 6);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uWorldTiling"), GL_FALSE);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uHasNormalMap"), GL_FALSE);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtStrength"), 0.0f);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uInsanity"), 0.0f);
			dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
				OBJOBJ, ctx.col_obj, ctx.sw_material, true, ctx.texturesID, ctx.textura_map,
				ctx.tFlag_invert_Y, ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control,
				ctx.dibuixa_TriedreFrenet, model->second.get(), matrix);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uLightingDebugMode"), ctx.lightingDiagnosticMode);
			break;
		}
		glClearColor(background[0],background[1],background[2],background[3]);
		glDepthMask(depthMask);
		glDepthFunc(static_cast<GLenum>(depthFunc));
		if (!depthTest) glDisable(GL_DEPTH_TEST);
		if (cull) glEnable(GL_CULL_FACE);
		ctx.endGpuQuery();
		return;
	}
	glUseProgram(ctx.shader_programID);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uIndirectIntensity"), ctx.sceneIndirectIntensity);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uIndirectAmbientBase"), ctx.sceneBaseAmbientIntensity);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uSceneDirectScale"), ctx.sceneDirectLightScale);
	glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uLightingDebugMode"), ctx.lightingDiagnosticMode);
	glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uLightingFeatureMask"), rendering::BenchLightingFeatureMask());
	glUniform3f(glcache::UniformLocation(ctx.shader_programID, "uIndirectFloorColor"),
		ctx.sceneGroundBounceColor.r, ctx.sceneGroundBounceColor.g, ctx.sceneGroundBounceColor.b);
	glUniform3f(glcache::UniformLocation(ctx.shader_programID, "uIndirectSkyColor"),
		ctx.sceneSkyBounceColor.r, ctx.sceneSkyBounceColor.g, ctx.sceneSkyBounceColor.b);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uLampEmissionScale"), 1.0f);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uFogDensity"), ctx.fogDensity);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uInsanity"), ctx.sanityInsanity);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uInsanityTime"), ctx.sanityTime);
	const rendering::localfill::State localFill = rendering::localfill::FromScene(ctx.sceneObjects);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uMazeFill"), localFill.maze);
	glUniform4fv(glcache::UniformLocation(ctx.shader_programID, "uMazeFillRect"), 1, rendering::localfill::kMazeRect);
	glUniform4f(glcache::UniformLocation(ctx.shader_programID, "uSpecimenFill"),
		localFill.specimen.x, localFill.specimen.y, localFill.specimen.z, localFill.specimen.w);
	rendering::infection::BeginFrame(ctx.shader_programID, rendering::infection::FrameInput{
		rendering::server_activity::Time(), rendering::infection::Activity(), ctx.fogDensity, !ctx.sceneEditor.IsEnabled() });
	const bool renderizarMovil = ctx.fpsModeActive() && !ctx.sceneEditor.IsEnabled()
		&& ctx.showPhone && ctx.phoneOBJ != nullptr;
	glm::mat4 matrizMovilMundo(1.0f);
	glm::mat4 matrizMovilDibujo(1.0f);   // only the picture moves when the phone is raised
	bool pantallaMovil = false;
	if (renderizarMovil)
	{
		glm::mat4 mundoMandoIzq(1.0f);
		bool enMano = false;
		if (ctx.introPhoneOnDesk) matrizMovilMundo = ctx.introPhoneWorldMatrix;
		else if (ctx.leftControllerWorldMatrix(mundoMandoIzq))
		{
			// En VR: anclado al mando izquierdo
			glm::mat4 ajusteLocal(1.0f);
			ajusteLocal = glm::rotate(ajusteLocal, glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
			ajusteLocal = glm::scale(ajusteLocal, glm::vec3(ctx.phoneScale));
			matrizMovilMundo = mundoMandoIzq * ajusteLocal;
		}
		else
		{
			// En PC: anclado a la cámara
			matrizMovilMundo = glm::inverse(ctx.ViewMatrix) * ctx.currentPhoneLocalMatrix();
			enMano = true;
		}
		matrizMovilDibujo = enMano ? glm::inverse(ctx.ViewMatrix) * ctx.phoneRaisedLocalMatrix : matrizMovilMundo;
		pantallaMovil = enMano;

		if (ctx.introPhoneOnDesk) ctx.llumGL[3].encesa = false;
		else ctx.updatePhoneFlashlight(matrizMovilMundo);
	}
	else ctx.llumGL[3].encesa = false;
	ctx.uploadPhoneFlashlight();
	const int sostenido = ctx.showHeldViewModel && ctx.fpsModeActive() && !ctx.sceneEditor.IsEnabled()
		? LocalHeldObject(ctx) : -1;
	const float entradaMano = HeldSlide(sostenido);
	const bool shadowMapReady = DrawFlashlightShadow(ctx, sostenido, entradaMano);
	ctx.updatePhongOccluders(!shadowMapReady); // only build local boxes if the real map is unavailable
	glUseProgram(ctx.shader_programID);
	flashlightShadow.BindForScene(ctx.shader_programID, shadowMapReady);
	// Borrow the otherwise idle general-light slots only for this draw. The
	// existing Phong point-light path tests solid wall sections and doors.
	std::array<bool, rendering::menu_storm::SlotCount> stormSlots{};
	const auto borrowSlot = [&](int slot, const rendering::SceneLight& source) {
		if (!source.on || ctx.llumGL[slot].encesa) return false; // preserve explicit VGI debug lights
		LLUM light{};
		const glm::vec4 pos = ctx.fixedSceneLights ? source.position : ctx.ViewMatrix * source.position;
		light.posicio = {pos.x, pos.y, pos.z, pos.w};
		light.difusa = {source.diffuse.r, source.diffuse.g, source.diffuse.b, source.diffuse.a};
		light.especular = {source.specular.r, source.specular.g, source.specular.b, source.specular.a};
		light.atenuacio = {source.attenuation.x, source.attenuation.y, source.attenuation.z};
		light.restringida = source.restricted;
		light.spotdirection = {source.spotDirection.x, source.spotDirection.y, source.spotDirection.z, 0.0};
		light.spotcoscutoff = source.spotCosCutoff;
		light.spotInnerCosCutoff = source.spotInnerCosCutoff;
		light.spotexponent = source.spotExponent;
		light.encesa = true;
		SubirLlum(ctx.shader_programID, slot, light);
		return true;
	};
	if (ctx.menuStorm > 0.0f) {
		const auto lights = rendering::menu_storm::Lights(ctx.sceneObjects, ctx.menuStorm);
		for (std::size_t i = 0; i < lights.size(); ++i)
			stormSlots[i] = borrowSlot(rendering::menu_storm::FirstSlot + static_cast<int>(i), lights[i]);
	}
	// The corridor lamp that does not fit in the lamp slots uses an idle general slot.
	bool corridorSpill = false;
	{
		rendering::SceneLight lamp;
		constexpr std::size_t stormIndex = rendering::kCorridorSpillSlot - rendering::menu_storm::FirstSlot;
		if (!stormSlots[stormIndex] && rendering::CorridorSpillLamp(ctx.sceneObjects, ctx.labLampsEnabled, lamp))
			corridorSpill = borrowSlot(rendering::kCorridorSpillSlot, lamp);
	}

	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtStrength"), 0.0f);
	glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uTextureEmission"), 0.0f);
	glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uMobileSurface"), GL_FALSE);

	// Dibuix SkyBox Cúbic.
	// El Skybox se muestra en PLAY, pero no en EDIT.
	if (ctx.SkyBoxCube && !ctx.sceneEditor.IsEnabled())
	{
		dibuixa_Skybox(
			ctx.skC_programID,
			ctx.cubemapTexture,
			ctx.Vis_Polar,
			ctx.ProjectionMatrix,
			ctx.ViewMatrix
		);
	}
	// Dibuix Coordenades Món i Reixes.
	dibuixa_Eixos(ctx.eixos_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid, ctx.ProjectionMatrix, ctx.ViewMatrix);


	// Luminarias de puertas y pizarra, las mismas que en Quest: la geometria va antes para el lavado de pizarra.
	const bool accents = !ctx.sceneEditor.IsEnabled() && ctx.animatedObjectsReady;
	if (accents) {
		glm::mat4 board{1.0f};
		glm::vec3 boardLo{}, boardHi{};
		bool hasBoard = false;
		for (const auto& object : ctx.sceneObjects) {
			if (object.id != "obj_pizarra") continue;
			const auto model = ctx.roomModels.find(object.modelo);
			Vector3D lo{}, hi{};
			if (model != ctx.roomModels.end() && model->second && model->second->GetLocalBounds(lo, hi)) {
				board = physics::ObjectMatrix(object);
				boardLo = {lo.fX, lo.fY, lo.fZ};
				boardHi = {hi.fX, hi.fY, hi.fZ};
				hasBoard = true;
			}
			break;
		}
		accentFixtures.Update(ctx.animatedObjects, hasBoard ? &board : nullptr, boardLo, boardHi,
			rendering::server_activity::Time());
		accentFixtures.SetHighlight(game::help::kClassroomExitDoorId, ctx.exitHighlight);
	}

	// Ayuda de las piezas escondidas: lampara calida local en cada pieza pendiente (sin ocupar luces Phong).
	struct PieceOutline { COBJModel* model{}; glm::mat4 matrix{1.0f}; };
	std::array<PieceOutline, 2> pieceOutlines{};
	{
		const glm::vec3 eye(glm::inverse(ctx.ViewMatrix)[3]);
		std::array<glm::vec4, 2> lamps{};
		for (std::size_t slot = 0; slot < pieceOutlines.size(); ++slot) {
			const int index = ctx.pieceHelpObjects[slot];
			if (ctx.pieceHelp <= 0.0f || ctx.sceneEditor.IsEnabled() || index < 0 ||
				index >= static_cast<int>(ctx.sceneObjects.size()) || !ctx.physicsScene->IsObjectEnabled(index)) continue;
			auto geometry = GetWorldGeometry(ctx, static_cast<std::size_t>(index));
			Vector3D lo{}, hi{};
			if (!geometry.model || geometry.matrices.empty() || !geometry.model->GetLocalBounds(lo, hi)) continue;
			const glm::vec3 low(lo.fX, lo.fY, lo.fZ), high(hi.fX, hi.fY, hi.fZ);
			const glm::mat4& matrix = geometry.matrices.front();
			lamps[slot] = glm::vec4(glm::vec3(matrix * glm::vec4((low + high) * 0.5f, 1.0f)), game::help::PiecePulse(ctx.pieceHelp, rendering::server_activity::Time()));
			pieceOutlines[slot] = {geometry.model, game::help::OutlineMatrix(matrix, low, high, eye)};
		}
		glUseProgram(ctx.shader_programID);
		glUniform4f(glcache::UniformLocation(ctx.shader_programID, "uHintFlat"), 0.0f, 0.0f, 0.0f, 0.0f);
		glUniform4fv(glcache::UniformLocation(ctx.shader_programID, "uHintLamp"), 2, &lamps[0].x);
	}

	COBJModel* modeloEnMano = nullptr;
	const SceneObject* objetoEnMano = nullptr;
	glm::mat4 matrizEnMano(1.0f);
	struct GlassDraw { COBJModel* model; glm::mat4 matrix; };
	std::vector<GlassDraw> windowGlass;
	std::vector<rendering::BloodDecalDraw> bloodDecals;   // manchas del puzzle 3: pase transparente propio

	// Dibuja cada objeto de la habitacion con su transformacion.
	if (!ctx.sceneObjects.empty())
	{
		for (std::size_t i = 0; i < ctx.sceneObjects.size(); ++i)
		{
			const SceneObject& obj = ctx.sceneObjects[i];
			if (!obj.visible) continue;
			if (!ctx.sceneEditor.IsEnabled() && !ctx.physicsScene->IsObjectEnabled(static_cast<int>(i))) continue;
			if (!ctx.sceneEditor.IsObjectVisible(i)) continue;   // visibilidad TEMPORAL de la vista de edicion
			if (rendering::IsBloodDecalObject(obj.id))
			{
				// La opacidad la fija el puzzle en material.runtimeTint.x; sin puzzle (editor) se ve entera.
				bloodDecals.push_back({ physics::ObjectMatrix(obj), ctx.materialTexture(obj.material),
					obj.material.runtimeTintEnabled ? obj.material.runtimeTint.x : 1.0f,
					rendering::IsInkMaskDecal(obj.id), 0.62f });
				continue;
			}
			auto geometry = GetWorldGeometry(ctx, i);
			COBJModel* model = geometry.model;
			if (!model) continue;
			auto& matrices = geometry.matrices;
			bool enMano = false;
			if (static_cast<int>(i) == sostenido)
			{
				Vector3D minimo{}, maximo{};
				glm::mat4 enPantalla(1.0f);
				// El objeto fisico solo se sustituye si el viewmodel es valido.
				if (model->GetLocalBounds(minimo, maximo) && viewmodel::Build(
					{ obj.id, obj.eulerRotation, obj.escala, glm::vec3(minimo.fX, minimo.fY, minimo.fZ),
						glm::vec3(maximo.fX, maximo.fY, maximo.fZ) },
					ctx.ViewMatrix, ctx.ProjectionMatrix, entradaMano, enPantalla))
				{
					matrices.assign(1, enPantalla);
					enMano = true;
				}
			}
			if (ctx.optimizedRendering && !enMano)
			{
				Vector3D minimo{}, maximo{};
				if (model->GetLocalBounds(minimo, maximo))
				{
					const glm::vec3 lo(minimo.fX, minimo.fY, minimo.fZ), hi(maximo.fX, maximo.fY, maximo.fZ);
					const glm::mat4 vp = ctx.ProjectionMatrix * ctx.ViewMatrix;
					matrices.erase(std::remove_if(matrices.begin(), matrices.end(), [&](const glm::mat4& m)
					{
						const bool fuera = BoxOutsideFrustum(vp, m, lo, hi);
						if (renderMetrics::enabled) { if (fuera) ++renderMetrics::descartados; else ++renderMetrics::visibles; }
						return fuera;
					}), matrices.end());
				}
				else if (renderMetrics::enabled) ++renderMetrics::visibles;
			}
			else if (renderMetrics::enabled) ++renderMetrics::visibles;
			if (matrices.empty()) continue;
			if (enMano)
			{
				// Se sustituye la geometria del mundo y se guarda para el pase local posterior.
				// Asi el resultado ya no depende del orden de objetos ni de paredes cercanas.
				modeloEnMano = model;
				objetoEnMano = &obj;
				matrizEnMano = matrices.front();
				continue;
			}
			if (model->HasWindowGlass())
				for (const auto& matrix : matrices) windowGlass.push_back({model, matrix});
			const GLuint texturaOverride = ctx.materialTexture(obj.material);
			const GLuint mapaNormal = ctx.materialNormalTexture(obj.material);
			const float rugosidad = std::clamp(obj.material.roughness, 0.0f, 1.0f);
			const float brilloPhong = 4.0f + std::pow(1.0f - rugosidad, 4.0f) * 124.0f;
			glm::vec3 runtimeTint = obj.material.runtimeTintEnabled ? obj.material.runtimeTint : glm::vec3(1.0f);
			if (obj.id == "hiriti") {
				const auto corruption = rendering::infection::HirityTint(
					rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
				runtimeTint *= glm::vec3(corruption[0], corruption[1], corruption[2]);
				runtimeTint *= rendering::hirity_overload::Tint(rendering::hirity_overload::Level(), glfwGetTime());
				// V7.6: perdida de energia y reaccion corporal (sacudida, susto, colapso) a partir de Current().
				runtimeTint *= rendering::victory_fx::HirityEnergyTint(rendering::final_sequence::Current());
				const glm::mat4 victoryPose = rendering::victory_fx::HirityPose(rendering::final_sequence::Current());
				for (glm::mat4& matrix : matrices) matrix = matrix * victoryPose;
				rendering::final_sequence::SetHirityWorld(matrices.front());
			}
			model->SetInstanceMaterialOverride(texturaOverride, obj.material.presente ? brilloPhong : -1.0f, runtimeTint);
			glUseProgram(ctx.shader_programID);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uWorldTiling"),
				obj.material.presente ? GL_TRUE : GL_FALSE);
			glUniform2f(glcache::UniformLocation(ctx.shader_programID, "uWorldTileSize"),
				obj.material.tileSize.x, obj.material.tileSize.y);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtStrength"), obj.material.dirtStrength);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtScale"), obj.material.dirtScale);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtSeed"), obj.material.dirtSeed);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uNormalMap"), 1);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uHasNormalMap"), mapaNormal ? GL_TRUE : GL_FALSE);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uNormalMapStrength"),
				obj.material.presente ? obj.material.normalStrength : 1.0f);
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, mapaNormal);
			glActiveTexture(GL_TEXTURE0);
			const float emisionLuminaria = obj.luz.presente
				? (obj.luz.encendida && ctx.labLampsEnabled ? rendering::server_activity::FixtureScale(obj.id, rendering::server_activity::Time()) : 0.0f)
				: rendering::server_activity::FixtureScale(obj.id, rendering::server_activity::Time());
			model->SetServerLedLevels(rendering::server_activity::RackLevels(obj.id, rendering::server_activity::Time()));
			// HIRITY_CORRUPTION_V9: only the receiver surfaces of the server room sample the mask atlas.
			rendering::infection::SetObjectActive(ctx.shader_programID, rendering::infection::IsReceiver(obj.id));
			{
				// Green -> lilac for the fixture mesh only (the light colour is tinted in SceneLighting).
				const bool fixture = obj.id == rendering::server_activity::FixtureId;
				const auto tint = rendering::infection::FixtureEmissionTint(rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
				glUniform3f(glcache::UniformLocation(ctx.shader_programID, "uLampEmissionTintDelta"),
					fixture ? tint[0] - 1.0f : 0.0f, fixture ? tint[1] - 1.0f : 0.0f, fixture ? tint[2] - 1.0f : 0.0f);
			}
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uLampEmissionScale"), emisionLuminaria);
			const bool board = obj.id == "obj_pizarra";
			if (board && accents) accentFixtures.BindBoard(ctx.shader_programID);
			const bool introFill = ctx.hirityIntroFill > 0.001f && obj.id == "hiriti";
			if (introFill) glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uHirityFill"), ctx.hirityIntroFill);

			for (const glm::mat4& matriz : matrices)
				dibuixa_EscenaGL(
					ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
					OBJOBJ, ctx.col_obj, ctx.sw_material,
					true, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
					ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
					model, matriz
				);
			if (introFill) glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uHirityFill"), 0.0f);
			if (board) rendering::accent::DesktopFixtures::Unbind(ctx.shader_programID);
			rendering::infection::SetObjectActive(ctx.shader_programID, false);
			glUniform3f(glcache::UniformLocation(ctx.shader_programID, "uLampEmissionTintDelta"), 0.0f, 0.0f, 0.0f);
			model->SetServerLedLevels(rendering::server_activity::Steady);
			model->SetInstanceMaterialOverride(0, -1.0f);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uLampEmissionScale"), 1.0f);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uWorldTiling"), GL_FALSE);
			glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtStrength"), 0.0f);
		}
	}
	else
	{
		// Dibujar el objeto seleccionado cuando no hay una habitación cargada.
		dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
			ctx.objecte, ctx.col_obj, ctx.sw_material,
			ctx.textura, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
			ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
			ctx.ObOBJ, ctx.GTMatrix);
	}

	// Contorno ambar de la silueta: se oculta tras paredes y muebles como cualquier otra geometria.
	for (const PieceOutline& outline : pieceOutlines) {
		if (!outline.model) continue;
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE), offset = glIsEnabled(GL_POLYGON_OFFSET_FILL);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDisable(GL_CULL_FACE);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(-2.0f, -2.0f);
		glUseProgram(ctx.shader_programID);
		glUniform4f(glcache::UniformLocation(ctx.shader_programID, "uHintFlat"), 1.0f, 0.70f, 0.24f, 0.92f * ctx.pieceHelp);
		dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
			OBJOBJ, ctx.col_obj, ctx.sw_material, true, ctx.texturesID, ctx.textura_map,
			ctx.tFlag_invert_Y, ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control,
			ctx.dibuixa_TriedreFrenet, outline.model, outline.matrix);
		glUseProgram(ctx.shader_programID);
		glUniform4f(glcache::UniformLocation(ctx.shader_programID, "uHintFlat"), 0.0f, 0.0f, 0.0f, 0.0f);
		glPolygonOffset(0.0f, 0.0f);
		if (!offset) glDisable(GL_POLYGON_OFFSET_FILL);
		if (culling) glEnable(GL_CULL_FACE);
		if (!blend) glDisable(GL_BLEND);
	}

	// DEMO FASE 1: la puerta usa el cubo test.obj ya cargado por la escena.
	for (const auto& modelo : ctx.roomModels)
	{
		if (!modelo.first.ends_with("test.obj")) continue;
		dibuixa_EscenaGL(
			ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
			OBJOBJ, ctx.col_obj, ctx.sw_material,
			false, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
			ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
			modelo.second.get(),
			animation::HingedDoorMatrix(ctx.demoDoorHalfSize, ctx.demoDoorHinge, ctx.demoDoorAngle)
		);
		break;
	}

	// DEMO FÍSICA: dibuja el cubo con la pose que calcula Bullet (reutiliza test.obj, de ±1 m).
	if (ctx.fallingCubeDemo.IsRunningNow())
	{
		for (const auto& modelo : ctx.roomModels)
		{
			if (!modelo.first.ends_with("test.obj")) continue;
			const physics::BodyPose pose = ctx.fallingCubeDemo.CubePose();
			// Matriz = traslación * rotación * escala (la escala es la mitad del tamaño, porque el modelo mide ±1).
			const glm::mat4 matrizCubo = glm::translate(glm::mat4(1.0f), pose.position)
				* glm::mat4_cast(pose.eulerRotation)
				* glm::scale(glm::mat4(1.0f), ctx.fallingCubeDemo.CubeHalfSize());
			dibuixa_EscenaGL(
				ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
				OBJOBJ, ctx.col_obj, ctx.sw_material,
				false, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
				ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
				modelo.second.get(), matrizCubo
			);
			break;
		}
	}

	// Objetos animados GLB (puertas...): mismo shader y cámara que el resto de la escena.
	if (ctx.animatedObjectsReady && ctx.sceneEditor.ShowAnimated())
	{
		glUseProgram(ctx.shader_programID);
		glb::DrawAnimatedObjects(ctx.animatedObjects, ctx.shader_programID,
			ctx.ProjectionMatrix * ctx.ViewMatrix, ctx.optimizedRendering, false,
			[&](const glb::AnimatedObject& door) { accentFixtures.BindDoor(ctx.shader_programID, door.id); });
		rendering::accent::DesktopFixtures::Unbind(ctx.shader_programID);
		if (accents)
			accentFixtures.Draw(ctx.ProjectionMatrix * ctx.ViewMatrix,
				glm::vec3(glm::inverse(ctx.ViewMatrix)[3]), ctx.fogDensity);
		if (accents)
			for (const SceneObject& obj : ctx.sceneObjects)
				if (obj.id == rendering::sign::kObjectId) {
					accentFixtures.DrawSignGlow(ctx.ProjectionMatrix * ctx.ViewMatrix, physics::ObjectMatrix(obj),
						glm::vec3(glm::inverse(ctx.ViewMatrix)[3]), ctx.fogDensity,
						rendering::server_activity::FixtureScale(obj.id, rendering::server_activity::Time()));
					break;
				}
	}

	// After every opaque object: the glass is additive and does not write depth.
	if (localFill.specimen.w > 0.0f)
		for (const SceneObject& obj : ctx.sceneObjects)
			if (obj.id == rendering::localfill::kSpecimenId) {
				accentFixtures.DrawSpecimenGlass(ctx.ProjectionMatrix * ctx.ViewMatrix, physics::ObjectMatrix(obj),
					glm::vec3(glm::inverse(ctx.ViewMatrix)[3]), ctx.fogDensity);
				break;
			}

	if (renderizarMovil)
	{
		glUseProgram(ctx.shader_programID);
		// The phone must not illuminate its own screen. Only suppress light 3
		// for this desktop draw; the world and shadow map keep the LED source.
		const bool restorePhoneLight = ctx.desktopFlashlightShadows && ctx.llumGL[3].encesa;
		if (restorePhoneLight) {
			ctx.llumGL[3].encesa = false;
			ctx.uploadPhoneFlashlight();
		}
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uFlashlightShadowEnabled"), GL_FALSE);
		const bool texturaAnterior = ctx.textura;
		ctx.textura = true;
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uMobileSurface"), GL_TRUE);
		glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uTextureEmission"), 0.045f);
		dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
			OBJOBJ, ctx.col_obj, ctx.sw_material,
			ctx.textura, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
			ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
			ctx.phoneOBJ, matrizMovilDibujo);
		glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uTextureEmission"), 0.0f);
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uMobileSurface"), GL_FALSE);
		ctx.textura = texturaAnterior;
		if (pantallaMovil)
			rendering::phone_screen::Draw(ctx.ProjectionMatrix * ctx.ViewMatrix, matrizMovilDibujo,
				ctx.phoneScreenTexture, ctx.phoneScreenAlpha);
		glUseProgram(ctx.shader_programID);
		if (restorePhoneLight) {
			ctx.llumGL[3].encesa = true;
			ctx.uploadPhoneFlashlight();
		}
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uFlashlightShadowEnabled"), shadowMapReady ? GL_TRUE : GL_FALSE);
	}

	// En EDIT se visualizan las cajas derivadas de la transformación actual; en PLAY las de Bullet.
	if (ctx.sceneEditor.IsEnabled() && ctx.sceneEditor.ShowCollidersEnabled())
	{
		std::vector<physics::CollisionBox> cajasEditor;
		for (std::size_t objectIndex = 0; objectIndex < ctx.sceneObjects.size(); ++objectIndex)
		{
			const SceneObject& objeto = ctx.sceneObjects[objectIndex];
			if (!objeto.fisica.presente || !ctx.sceneEditor.IsObjectVisible(objectIndex)) continue;
			glm::mat4 giro(1.0f);
			giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.z), glm::vec3(0, 0, 1));
			giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.y), glm::vec3(0, 1, 0));
			giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.x), glm::vec3(1, 0, 0));
			physics::CollisionBox caja;
			caja.tipo = objeto.fisica.tipo;
			caja.pose.position = objeto.position + glm::vec3(giro * glm::vec4(objeto.escala * objeto.fisica.desplazamiento, 0.0f));
			caja.pose.eulerRotation = glm::quat_cast(glm::mat3(giro));
			caja.halfExtents = glm::abs(objeto.escala) * objeto.fisica.halfExtents;
			cajasEditor.push_back(caja);
		}
		physics::DrawColliders(ctx.eixos_programID, ctx.ProjectionMatrix, ctx.ViewMatrix, cajasEditor);
	}
	else if (ctx.showColliders && !ctx.sceneEditor.IsEnabled())
		physics::DrawColliders(ctx.eixos_programID, ctx.ProjectionMatrix, ctx.ViewMatrix, ctx.physicsWorld.CollisionBoxes());

	// Multijugador: jugadores remotos (el local NUNCA se dibuja) y objeto compartido de prueba.
	if (ctx.networkGame.IsActive() && !ctx.sceneEditor.IsEnabled())
	{
		netgame::DrawRemoteAvatars(ctx.eixos_programID, ctx.ProjectionMatrix, ctx.ViewMatrix,
			ctx.networkGame.RemotePlayersToDraw(glfwGetTime()),
			ctx.networkGame.Objeto().conocido, ctx.networkGame.ObjectVisualPosition(), ctx.networkGame.OwnsObject(),
			ctx.networkGame.Objeto().dueno != netgame::kSinDueno);
	}

	// Transparent world pass: windows retain the sky, monster and opaque objects behind them.
	if (!windowGlass.empty())
	{
		std::sort(windowGlass.begin(), windowGlass.end(), [&](const GlassDraw& a, const GlassDraw& b) {
			return (ctx.ViewMatrix * a.matrix)[3].z < (ctx.ViewMatrix * b.matrix)[3].z;
		});
		GLint previousProgram = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		rendering::WindowGlassPass glassPass;
		glUseProgram(ctx.shader_programID);
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uWorldTiling"), GL_FALSE);
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uHasNormalMap"), GL_FALSE);
		glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uDirtStrength"), 0.0f);
		glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uLampEmissionScale"), 1.0f);
		glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uTextureEmission"), rendering::menu_storm::GlassGlow(ctx.menuStorm));
		for (const auto& glass : windowGlass)
		{
			glass.model->SetWindowGlassPass(true);
			dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
				OBJOBJ, ctx.col_obj, ctx.sw_material,
				true, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
				ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
				glass.model, glass.matrix);
			glass.model->SetWindowGlassPass(false);
		}
		glUniform1f(glcache::UniformLocation(ctx.shader_programID, "uTextureEmission"), 0.0f);
		glUseProgram(previousProgram);
	}

	// Manchas de sangre: transparentes, despues del cristal y sin escribir profundidad.
	// Raices 3D de la infeccion de Hirity (opacas): antes de los pases transparentes.
	rendering::infection::DrawRoots(ctx.ProjectionMatrix, ctx.ViewMatrix, rendering::infection::FrameInput{
		rendering::server_activity::Time(), rendering::infection::Activity(), ctx.fogDensity, !ctx.sceneEditor.IsEnabled() });
	rendering::DrawBloodDecals(ctx.ProjectionMatrix, ctx.ViewMatrix, bloodDecals);
	// Flechas de Hirity sobre las paredes (lista que prepara src/app/adapters/NavigationAdapters).
	rendering::DrawNavSigns(ctx.ProjectionMatrix, ctx.ViewMatrix);

	// Restore ordinary lights without touching the application light array.
	if (ctx.menuStorm > 0.0f || corridorSpill) {
		GLint previousProgram = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glUseProgram(ctx.shader_programID);
		for (std::size_t i = 0; i < stormSlots.size(); ++i)
			if (stormSlots[i]) {
				const int slot = rendering::menu_storm::FirstSlot + static_cast<int>(i);
				SubirLlum(ctx.shader_programID, slot, ctx.llumGL[slot]);
			}
		if (corridorSpill) SubirLlum(ctx.shader_programID, rendering::kCorridorSpillSlot, ctx.llumGL[rendering::kCorridorSpillSlot]);
		glUseProgram(previousProgram);
	}

	// «No mires detrás de ti»: a separate copy of Hirity in front of the eye; the real one never moves.
	if (ctx.scareTime >= 0.0f) {
		for (const auto& object : ctx.sceneObjects) {
			if (object.id != "hiriti") continue;
			auto model = ctx.roomModels.find("hirity/" + std::to_string(rendering::night::kScaryFace));
			if (model == ctx.roomModels.end()) model = ctx.roomModels.find(object.modelo);
			Vector3D lo{}, hi{};
			if (model == ctx.roomModels.end() || !model->second || !model->second->GetLocalBounds(lo, hi)) break;
			const glm::mat4 matrix = rendering::night::ScareMatrix(ctx.ViewMatrix, {lo.fX,lo.fY,lo.fZ}, {hi.fX,hi.fY,hi.fZ}, ctx.scareTime);
			GLfloat range[2]{0.0f, 1.0f};
			glGetFloatv(GL_DEPTH_RANGE, range);
			const GLboolean cull = glIsEnabled(GL_CULL_FACE);
			glDisable(GL_CULL_FACE);
			glDepthRange(0.0, 0.02);   // in front of walls, keeping its own depth order
			glUseProgram(ctx.shader_programID);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uLightingDebugMode"), 6);
			dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
				OBJOBJ, ctx.col_obj, ctx.sw_material, true, ctx.texturesID, ctx.textura_map,
				ctx.tFlag_invert_Y, ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control,
				ctx.dibuixa_TriedreFrenet, model->second.get(), matrix);
			glUseProgram(ctx.shader_programID);
			glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uLightingDebugMode"), ctx.lightingDiagnosticMode);
			glDepthRange(range[0], range[1]);
			if (cull) glEnable(GL_CULL_FACE);
			break;
		}
	}

	// Finish the world query before the separate dust GPU timer; preserve world depth.
	ctx.endGpuQuery();
	if (ctx.drawWorldDust) ctx.drawWorldDust();
	{	// V7.6: salpicadura, chispas y arcos de la victoria (un draw call; solo durante la secuencia final).
		static rendering::victory_fx::Gpu victoryFx;
		victoryFx.Draw(rendering::final_sequence::Current(), ctx.ProjectionMatrix * ctx.ViewMatrix, ctx.ViewMatrix,
			false, false);
	}

	// Pase local de primera persona. El mundo ya no necesita su profundidad para dibujar
	// mas geometria: se conserva el color, se limpia solo depth y el modelo mantiene su
	// auto-oclusion. Evita el depth range estrecho aplicado durante el recorrido mundial.
	if (modeloEnMano && objetoEnMano)
	{
		GLdouble depthRangeAnterior[2]{};
		GLdouble clearDepthAnterior = 1.0;
		GLint depthFuncAnterior = GL_LESS;
		GLint programaAnterior = 0;
		GLboolean depthMaskAnterior = GL_TRUE;
		const GLint uWorldTiling = glcache::UniformLocation(ctx.shader_programID, "uWorldTiling");
		const GLint uWorldTileSize = glcache::UniformLocation(ctx.shader_programID, "uWorldTileSize");
		const GLint uDirtStrength = glcache::UniformLocation(ctx.shader_programID, "uDirtStrength");
		const GLint uDirtScale = glcache::UniformLocation(ctx.shader_programID, "uDirtScale");
		const GLint uDirtSeed = glcache::UniformLocation(ctx.shader_programID, "uDirtSeed");
		const GLint uLampEmissionScale = glcache::UniformLocation(ctx.shader_programID, "uLampEmissionScale");
		GLint worldTilingAnterior = GL_FALSE;
		GLfloat worldTileSizeAnterior[2]{};
		GLfloat dirtStrengthAnterior = 0.0f, dirtScaleAnterior = 1.0f, dirtSeedAnterior = 0.0f, lampEmissionAnterior = 1.0f;
		if (uWorldTiling >= 0) glGetUniformiv(ctx.shader_programID, uWorldTiling, &worldTilingAnterior);
		if (uWorldTileSize >= 0) glGetUniformfv(ctx.shader_programID, uWorldTileSize, worldTileSizeAnterior);
		if (uDirtStrength >= 0) glGetUniformfv(ctx.shader_programID, uDirtStrength, &dirtStrengthAnterior);
		if (uDirtScale >= 0) glGetUniformfv(ctx.shader_programID, uDirtScale, &dirtScaleAnterior);
		if (uDirtSeed >= 0) glGetUniformfv(ctx.shader_programID, uDirtSeed, &dirtSeedAnterior);
		if (uLampEmissionScale >= 0) glGetUniformfv(ctx.shader_programID, uLampEmissionScale, &lampEmissionAnterior);
		glGetDoublev(GL_DEPTH_RANGE, depthRangeAnterior);
		glGetDoublev(GL_DEPTH_CLEAR_VALUE, &clearDepthAnterior);
		glGetIntegerv(GL_DEPTH_FUNC, &depthFuncAnterior);
		glGetIntegerv(GL_CURRENT_PROGRAM, &programaAnterior);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMaskAnterior);
		const GLboolean depthTestAnterior = glIsEnabled(GL_DEPTH_TEST);
		const GLboolean scissorAnterior = glIsEnabled(GL_SCISSOR_TEST);

		glDisable(GL_SCISSOR_TEST);
		glDepthMask(GL_TRUE);
		glDepthRange(0.0, 1.0);
		glClearDepth(1.0);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_DEPTH_TEST);
		glDepthFunc(GL_LESS);

		glUseProgram(ctx.shader_programID);
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uFlashlightShadowEnabled"), GL_FALSE);
		const GLuint texturaOverride = ctx.materialTexture(objetoEnMano->material);
		const float rugosidad = std::clamp(objetoEnMano->material.roughness, 0.0f, 1.0f);
		const float brilloPhong = 4.0f + std::pow(1.0f - rugosidad, 4.0f) * 124.0f;
		modeloEnMano->SetInstanceMaterialOverride(texturaOverride,
			objetoEnMano->material.presente ? brilloPhong : -1.0f,
			objetoEnMano->material.runtimeTintEnabled
				? objetoEnMano->material.runtimeTint : glm::vec3(1.0f));
		glUseProgram(ctx.shader_programID);
		glUniform1i(uWorldTiling, objetoEnMano->material.presente ? GL_TRUE : GL_FALSE);
		glUniform2f(uWorldTileSize,
			objetoEnMano->material.tileSize.x, objetoEnMano->material.tileSize.y);
		glUniform1f(uDirtStrength, objetoEnMano->material.dirtStrength);
		glUniform1f(uDirtScale, objetoEnMano->material.dirtScale);
		glUniform1f(uDirtSeed, objetoEnMano->material.dirtSeed);
		glUniform1f(uLampEmissionScale, 1.0f);
		dibuixa_EscenaGL(ctx.shader_programID, ctx.eixos, ctx.eixos_Id, ctx.grid, ctx.hgrid,
			OBJOBJ, ctx.col_obj, ctx.sw_material,
			true, ctx.texturesID, ctx.textura_map, ctx.tFlag_invert_Y,
			ctx.npts_T, ctx.PC_t, ctx.pas_CS, ctx.sw_Punts_Control, ctx.dibuixa_TriedreFrenet,
			modeloEnMano, matrizEnMano);
		modeloEnMano->SetInstanceMaterialOverride(0, -1.0f);
		if (uWorldTiling >= 0) glUniform1i(uWorldTiling, worldTilingAnterior);
		if (uWorldTileSize >= 0) glUniform2fv(uWorldTileSize, 1, worldTileSizeAnterior);
		if (uDirtStrength >= 0) glUniform1f(uDirtStrength, dirtStrengthAnterior);
		if (uDirtScale >= 0) glUniform1f(uDirtScale, dirtScaleAnterior);
		if (uDirtSeed >= 0) glUniform1f(uDirtSeed, dirtSeedAnterior);
		if (uLampEmissionScale >= 0) glUniform1f(uLampEmissionScale, lampEmissionAnterior);

		glDepthRange(depthRangeAnterior[0], depthRangeAnterior[1]);
		glClearDepth(clearDepthAnterior);
		glDepthFunc(static_cast<GLenum>(depthFuncAnterior));
		glDepthMask(depthMaskAnterior);
		if (!depthTestAnterior) glDisable(GL_DEPTH_TEST);
		if (scissorAnterior) glEnable(GL_SCISSOR_TEST);
		glUseProgram(static_cast<GLuint>(programaAnterior));
	}

	if (shadowMapReady) {
		GLint previousProgram = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glUseProgram(ctx.shader_programID);
		glUniform1i(glcache::UniformLocation(ctx.shader_programID, "uFlashlightShadowEnabled"), GL_FALSE);
		glUseProgram(static_cast<GLuint>(previousProgram));
	}
	flashlightShadow.Unbind();
	// Dibujar el rayo láser del mando derecho en VR.
	ctx.drawVrControllerRay();
	if (renderMetrics::enabled)
		renderMetrics::escenaMs += std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - inicioEscena).count();
}
