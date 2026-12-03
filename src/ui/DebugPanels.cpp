#include "src/ui/RuntimeUi.h"

#include <GL/glew.h>
#include "imgui.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "src/animation/DoorAnimation.h"
#include "src/animation/GlbAnimatedObjects.h"
#include "src/audio/SubtitleManager.h"
#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/gameplay/player/FpsMovement.h"
#include "src/networking/replication/Game/SceneNetworkState.h"
#include "src/networking/replication/NetGame.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/rendering/RenderMetrics.h"
#include "src/rendering/RetroSettings.h"
#ifdef ENTORNVGI_LOAD_DIAGNOSTICS
#include "src/scene/LoadDiagnostics.h"
#include "src/scene/ObjTextureCache.h"
#endif
#include "src/scene/SceneLoader.h"
#include "src/vr/OpenXRManager.h"

namespace runtimeui
{
void DrawDebugPanels(const DebugPanelsContext& context)
{
	auto& showPhone = context.showPhone;
	auto& phonePosition = context.phonePosition;
	auto& phoneRotation = context.phoneRotation;
	auto& phoneScale = context.phoneScale;
	auto& idleSwayIntensity = context.idleIntensity;
	auto& walkSwayIntensity = context.walkingIntensity;
	auto& mouseSwayIntensity = context.mouseIntensity;
	auto& deltaFPS = context.frameDeltaSeconds;
	auto& playerMovement = context.movement;
	auto& cameraBob = context.cameraSway;
	auto& showStaminaPercent = context.showStaminaPercent;
	auto& showFpsCounter = context.showFpsCounter;
	auto& optimizedRendering = context.optimizedRendering;
	auto& lastGpuMs = context.lastGpuMs;
	auto& lightingDiagnosticMode = context.lightingView;
	auto& demoDoorPlayback = context.doorDemoPlayer;
	auto& demoDoorAngle = context.doorDemoAngle;
	auto& showColliders = context.showColliders;
	auto& hiritiFollowPlayerEnabled = context.hiritiFollowEnabled;
	auto& hiritiFollowStopDistance = context.hiritiStopDistance;
	auto& hiritiFollowMaxSpeed = context.hiritiMaxSpeed;
	auto& stereoTestMode = context.stereoPreview;
	auto& openXrManager = context.openXR;
	auto& physicsWorld = context.physicsWorld;
	auto& physicsScene = context.physicsScene;
	auto& fallingCubeDemo = context.cubeDemo;
	auto& networkGame = context.session;
	auto& sceneObjects = context.sceneObjects;
	auto& animatedObjects = context.animatedObjects;

	ImGui::Begin("Movil FPS");
	ImGui::Checkbox("Mostrar movil", &showPhone);
	ImGui::InputFloat3("Posicion", &phonePosition.x, "%.3f");
	ImGui::InputFloat3("Rotacion (grados)", &phoneRotation.x, "%.1f");
	ImGui::SliderFloat("Escala", &phoneScale, 0.02f, 0.40f, "%.3f");
	ImGui::SliderFloat("Intensidad idle", &idleSwayIntensity, 0.0f, 0.02f, "%.4f");
	ImGui::SliderFloat("Intensidad walking", &walkSwayIntensity, 0.0f, 0.08f, "%.3f");
	ImGui::SliderFloat("Intensidad mouse", &mouseSwayIntensity, 0.0f, 0.003f, "%.4f");
	ImGui::Text("deltaTime: %.4f s", deltaFPS);
	ImGui::End();

	ImGui::Begin("Hirity");
	int face = context.hirityAnimator.FaceVariant();
	ImGui::Checkbox("Mirar al jugador", &context.hirityAnimator.GazeEnabled());
	ImGui::SliderFloat("Velocidad de mirada", &context.hirityAnimator.GazeSpeed(), 0.1f, 10.0f, "%.1f");
	if (context.hirityAnimator.GazeTargetPeer() == 0xffff)
		ImGui::Text("Objetivo visual: jugador local (%s)", context.hirityAnimator.GazeTargetAvailable() ? "disponible" : "no disponible");
	else ImGui::Text("Objetivo visual: peer %u (%s)", static_cast<unsigned>(context.hirityAnimator.GazeTargetPeer()),
		context.hirityAnimator.GazeTargetAvailable() ? "disponible" : "no disponible");
	ImGui::Checkbox("Expresiones automaticas", &context.hirityAnimator.AutomaticExpressions());
	if (ImGui::SliderInt("Variante local (0-12)", &face, 0, 12))
	{
		context.hirityAnimator.AutomaticExpressions() = false;
		context.hirityAnimator.SetFaceVariant(face);
	}
	ImGui::TextUnformatted("Requiere modelos locales importados; sin ellos se usa Hiriti.obj.");
	ImGui::Checkbox("Sonidos ambientales de Hirity", &context.hirityAmbientEnabled);
	ImGui::SliderFloat("Volumen de Hirity", &context.hirityVoiceVolume, 0.0f, 1.0f, "%.2f");
	ImGui::SliderFloat("Intervalo ambiental (s)", &context.hirityAmbientInterval, 90.0f, 180.0f, "%.0f");
	if (ImGui::Button("Reiniciar tutorial")) context.resetTutorial();
	const auto dialogues = context.hirityDialogues.DialogueLines();
	static int selected = 0;
	if (!dialogues.empty())
	{
		selected = std::clamp(selected, 0, static_cast<int>(dialogues.size()) - 1);
		if (ImGui::BeginCombo("Frase", dialogues[selected].id.c_str()))
		{
			for (int i = 0; i < static_cast<int>(dialogues.size()); ++i)
				if (ImGui::Selectable(dialogues[i].id.c_str(), selected == i)) selected = i;
			ImGui::EndCombo();
		}
		ImGui::TextWrapped("%s", dialogues[selected].text.c_str());
		std::error_code error;
		ImGui::Text("Grabacion: %s", std::filesystem::is_regular_file(dialogues[selected].audio, error) ? "disponible" : "pendiente");
		if (ImGui::Button("Previsualizar frase"))
		{
			context.hirityAnimator.AutomaticExpressions() = true;
			context.triggerHirityDialogue(dialogues[selected].id, true);
		}
	}
	if (ImGui::Button("Reiniciar historial de dialogos")) context.resetHirityDialogue();
	ImGui::End();

	ImGui::Begin("Movimiento FPS");
	{
		fps::MovementParameters& pm = playerMovement.parametros;
		fps::BobParameters& pb = cameraBob.parametros;
		ImGui::Text("Estamina: %.1f / %.1f%s", playerMovement.StaminaValue(), pm.maxStamina,
			playerMovement.IsExhausted() ? "  (AGOTADA)" : (playerMovement.IsSprinting() ? "  (corriendo)" : ""));
		ImGui::Text("Velocidad: %.2f m/s | agachado: %.0f %% | en suelo: %s", playerMovement.VelocityValue(),
			physicsWorld.CrouchFraction() * 100.0f, physicsWorld.IsPlayerGrounded() ? "si" : "no");
		ImGui::Checkbox("Porcentaje junto a la barra", &showStaminaPercent);
		if (ImGui::Button("Rellenar estamina")) playerMovement.Reset();
		ImGui::Checkbox("Mostrar FPS en esquina superior derecha", &showFpsCounter);
		ImGui::Checkbox("Renderizado optimizado (frustum culling)", &optimizedRendering);
#ifdef ENTORNVGI_LOAD_DIAGNOSTICS
		const auto textureCache = scene::objtextures::GetCacheStats();
		ImGui::Text("Cache OBJ: solicitudes %llu | cargas reales %llu | aciertos %llu",
			static_cast<unsigned long long>(textureCache.requests),
			static_cast<unsigned long long>(textureCache.actualLoads),
			static_cast<unsigned long long>(textureCache.hits));
		ImGui::Text("Texturas OBJ activas: %zu | referencias: %zu",
			textureCache.uniqueLoaded, textureCache.activeReferences);
#endif
		ImGui::Checkbox("Instrumentacion de render", &renderMetrics::enabled);
		if (renderMetrics::enabled)
		{
			ImGui::Text("Frame actual %.2f ms (%.1f FPS), muestras: %zu", renderMetrics::lastFrameMs,
				renderMetrics::lastFrameMs > 0.0 ? 1000.0 / renderMetrics::lastFrameMs : 0.0, renderMetrics::frameMs.size());
			ImGui::Text("Frame P50/P95/P99: %.2f / %.2f / %.2f ms", renderMetrics::Percentile(0.50), renderMetrics::Percentile(0.95), renderMetrics::Percentile(0.99));
			ImGui::Text("Draw calls OBJ/GLB: %llu | objetos visibles/descartados: %llu / %llu",
				renderMetrics::drawCalls, renderMetrics::visibles, renderMetrics::descartados);
			ImGui::Text("CPU escena %.3f ms | oclusores %.3f ms", renderMetrics::escenaMs, renderMetrics::oclusoresMs);
			ImGui::Text("CPU fisica %.3f ms | animacion %.3f ms | update luces %.3f ms", renderMetrics::fisicaMs, renderMetrics::animacionMs, renderMetrics::lucesMs);
			ImGui::Text("GPU escena (consulta retardada): %.3f ms", lastGpuMs);
		}
		ImGui::SeparatorText("Velocidades (m/s)");
		ImGui::SliderFloat("Caminar", &pm.walkSpeed, 0.5f, 6.0f, "%.2f");
		ImGui::SliderFloat("Agachado", &pm.crouchSpeed, 0.3f, 4.0f, "%.2f");
		ImGui::SliderFloat("Sprint", &pm.sprintSpeed, 1.0f, 9.0f, "%.2f");
		ImGui::SliderFloat("Suavizado de velocidad", &pm.velocitySmoothing, 1.0f, 30.0f, "%.1f");
		ImGui::SeparatorText("Estamina");
		ImGui::SliderFloat("Maxima", &pm.maxStamina, 10.0f, 300.0f, "%.0f");
		ImGui::SliderFloat("Consumo / s", &pm.drainPerSecond, 1.0f, 100.0f, "%.1f");
		ImGui::SliderFloat("Recuperacion / s", &pm.recoveryPerSecond, 1.0f, 100.0f, "%.1f");
		ImGui::SliderFloat("Retardo de recuperacion (s)", &pm.retardoRecuperacion, 0.0f, 5.0f, "%.2f");
		ImGui::SliderFloat("Minimo tras agotarse", &pm.minimoTrasAgotarse, 0.0f, 100.0f, "%.0f");
		ImGui::SeparatorText("Cordura");
		ImGui::SliderFloat("Duracion de cordura (s)", &context.sanityDegradationDurationSeconds,
			10.0f, 900.0f, "%.0f");
		ImGui::TextUnformatted("Tiempo total hasta llegar a 0 %; el cambio se aplica al instante.");
		ImGui::SeparatorText("Balanceo de camara y movil");
		ImGui::SliderFloat("Intensidad global", &pb.multiplicador, 0.0f, 3.0f, "%.2f");
		ImGui::SliderFloat("Amplitud caminar (m)", &pb.amplitudCaminar, 0.0f, 0.05f, "%.4f");
		ImGui::SliderFloat("Amplitud correr (m)", &pb.amplitudCorrer, 0.0f, 0.08f, "%.4f");
		ImGui::SliderFloat("Amplitud agachado (m)", &pb.amplitudAgachado, 0.0f, 0.03f, "%.4f");
		ImGui::SliderFloat("Lateral relativo", &pb.lateralRelativo, 0.0f, 1.5f, "%.2f");
		ImGui::SliderFloat("Zancada caminar (m)", &pb.walkStride, 0.5f, 3.0f, "%.2f");
		ImGui::SliderFloat("Zancada correr (m)", &pb.runStride, 0.5f, 4.0f, "%.2f");
		ImGui::SliderFloat("Amortiguacion al parar", &pb.salida, 1.0f, 20.0f, "%.1f");
		ImGui::Text("fase: %.2f rad | peso: %.2f", cameraBob.CurrentPhase(), cameraBob.WeightValue());
	}
	ImGui::End();

	retro::Settings& retroSettings = context.retroSettings;
	ImGui::Begin("Graficos retro");
	const char* presets[] = { "Original", "Retro Cinematic", "PSX Classic (oficial)" };
	int preset = static_cast<int>(retroSettings.preset);
	if (ImGui::Combo("Preset", &preset, presets, IM_ARRAYSIZE(presets)))
		retro::ApplyPreset(retroSettings, static_cast<retro::Preset>(preset));
	if (retroSettings.preset != retro::Preset::Original)
	{
		if (retroSettings.modified) ImGui::Text("%s (modificado)", presets[static_cast<int>(retroSettings.preset)]);
		if (ImGui::Button("Restaurar preset")) retro::ApplyPreset(retroSettings, retroSettings.preset);
		bool cambiado = false;
		const int alturas[] = { 360, 480, 540, 720 };
		const char* nombres[] = { "360p", "480p", "540p", "720p" };
		int altura = -1;
		for (int i = 0; i < IM_ARRAYSIZE(alturas); ++i)
			if (alturas[i] == retroSettings.internalHeight) altura = i;
		if (ImGui::Combo("Resolucion interna", &altura, nombres, IM_ARRAYSIZE(nombres)))
		{ retroSettings.internalHeight = alturas[altura]; cambiado = true; }
		cambiado |= ImGui::SliderInt("Bits por canal", &retroSettings.bitsPerChannel, 3, 8);
		const char* modos[] = { "Desactivado", "Monocromatico", "Cromatico" };
		int modo = static_cast<int>(retroSettings.dither);
		if (ImGui::Combo("Dithering", &modo, modos, IM_ARRAYSIZE(modos)))
		{ retroSettings.dither = static_cast<retro::DitherMode>(modo); cambiado = true; }
		const char* patrones[] = { "Bayer 4x4", "Bayer 8x8", "Ruido espacial" };
		int patron = static_cast<int>(retroSettings.pattern);
		if (ImGui::Combo("Patron", &patron, patrones, IM_ARRAYSIZE(patrones)))
		{ retroSettings.pattern = static_cast<retro::Pattern>(patron); cambiado = true; }
		cambiado |= ImGui::SliderFloat("Intensidad dithering", &retroSettings.ditherStrength, 0.0f, 1.5f, "%.2f");
		cambiado |= ImGui::SliderFloat("Saturacion", &retroSettings.saturation, 0.5f, 1.5f, "%.2f");
		cambiado |= ImGui::SliderFloat("Contraste", &retroSettings.contrast, 0.8f, 1.3f, "%.2f");
		cambiado |= ImGui::SliderFloat("Exposicion (EV)", &retroSettings.exposureEV, -1.0f, 1.0f, "%.2f");
		cambiado |= ImGui::SliderFloat("Granulado", &retroSettings.grain, 0.0f, 0.03f, "%.3f");
		cambiado |= ImGui::SliderFloat("Vineta", &retroSettings.vignette, 0.0f, 0.10f, "%.2f");
		cambiado |= ImGui::SliderFloat("Tono frio/calido", &retroSettings.grading, 0.0f, 0.15f, "%.2f");
		cambiado |= ImGui::SliderFloat("Niebla", &retroSettings.fogDensity, 0.0f, 0.08f, "%.3f");
		cambiado |= ImGui::Checkbox("Texturas de entorno nearest", &retroSettings.nearestTextures);
		if (cambiado) retroSettings.modified = true;
		retro::Sanitize(retroSettings);
	}
	ImGui::Checkbox("Halo selectivo de luminarias (experimental)", &retroSettings.lampBloom);
	ImGui::Checkbox("Polvo ambiental (solo escritorio)", &retroSettings.dustParticles);
	if (retroSettings.dustParticles)
		ImGui::SliderInt("Presupuesto de particulas", &retroSettings.dustBudget, 0, 256);
	retro::Sanitize(retroSettings);
	ImGui::Separator();
	ImGui::Checkbox("Subtitulos", &retroSettings.subtitles);
	ImGui::Checkbox("Subtitulos grandes (32 px a 1080p)", &retroSettings.largeSubtitles);
	ImGui::Checkbox("Describir sonidos", &retroSettings.soundCaptions);
	ImGui::Checkbox("Mostrar textos sin verificar", &retroSettings.unverifiedSubtitles);
	ImGui::Checkbox("Objeto sostenido en primera persona", &retroSettings.heldViewModel);
	ImGui::Checkbox("Aviso al agarrar", &retroSettings.pickupNotice);
	ImGui::SeparatorText("HUD de juego");
	ImGui::Checkbox("HUD retro (estamina circular + escala angular)", &retroSettings.retroHudEnabled);
	ImGui::TextUnformatted("Desactívalo para usar el HUD clásico con barra de estamina y anillo de carga.");
	ImGui::TextUnformatted("Los efectos no afectan a F2, OpenXR ni al editor.");
	ImGui::End();

	ImGui::Begin("Diagnostico de iluminacion");
	const char* modosIluminacion[] = { "Final", "Ambiental", "Directa", "Indirecta", "Normales", "Albedo" };
	ImGui::Combo("Vista", &lightingDiagnosticMode, modosIluminacion, IM_ARRAYSIZE(modosIluminacion));
	ImGui::TextUnformatted("Solo afecta al shader Phong; vuelve a Final para la escena normal.");
	ImGui::End();

	ImGui::Begin("Demo puerta");
	if (ImGui::Button("Abrir puerta")) context.startDoorDemo();
	ImGui::Text("tiempo: %.2f / %.2f s", demoDoorPlayback.tiempo, demoDoorPlayback.duracion);
	ImGui::Text("angulo: %.1f grados", demoDoorAngle);
	ImGui::End();

	ImGui::Begin("Fisica (Bullet)");
	ImGui::Checkbox("Mostrar colisionadores", &showColliders);
	ImGui::Text("Hiriti sigue al jugador: %s", hiritiFollowPlayerEnabled ? "BUSCANDO" : "inactivo");
	ImGui::SliderFloat("Distancia de parada Hiriti (m)", &hiritiFollowStopDistance, 1.0f, 3.0f);
	ImGui::SliderFloat("Velocidad maxima Hiriti (m/s)", &hiritiFollowMaxSpeed, 0.5f, 4.0f);
	ImGui::TextUnformatted("azul: estatico  verde: dinamico  naranja: cinematico");
	ImGui::Text("cuerpos en el mundo: %d (habitacion: %d, dinamicos: %d)", physicsWorld.BodyCount(),
		physicsScene->BodyCount(), physicsScene->DynamicCount());
	ImGui::Text("pasos fisicos: %lld", physicsWorld.PasosTotales());
	ImGui::Checkbox("Vista estereoscopica de prueba (F2) - NO es VR real", &stereoTestMode);
	ImGui::Separator();
	ImGui::Text("OpenXR (VR real, F3): %s", vr::NombreDelEstado(openXrManager.CurrentState()));
	if (!vr::OpenXrManager::IsCompiledIn())
		ImGui::TextUnformatted("No incluido en esta compilacion (macOS u OpenXR no instalado).");
	else if (ImGui::Button(openXrManager.HasResources() ? "Desactivar OpenXR" : "Activar OpenXR"))
		context.toggleOpenXR();
	ImGui::TextWrapped("%s", openXrManager.Mensaje().c_str());
	if (openXrManager.HasResources())
	{
		ImGui::Text("Sesion: %s%s | espacio: %s | ojos: %d", openXrManager.NombreEstadoSesion(),
			openXrManager.IsSessionRunning() ? " (en marcha)" : "",
			openXrManager.ReferenceSpaceHandle() == vr::ReferenceSpaceKind::Floor ? "STAGE" : (openXrManager.ReferenceSpaceHandle() == vr::ReferenceSpaceKind::Local ? "LOCAL" : "-"),
			openXrManager.EyeCount());
	}
	if (!openXrManager.NetworkDiagnostics().empty() && ImGui::TreeNode("Diagnostico OpenXR"))
	{
		ImGui::TextWrapped("%s", openXrManager.NetworkDiagnostics().c_str());
		ImGui::TreePop();
	}
	ImGui::Separator();
	bool estadoAgarreMostrado = false;
	const int agarradoLocal = physicsScene->GrabbedObject();
	if (agarradoLocal >= 0 && agarradoLocal < static_cast<int>(sceneObjects.size()))
	{
		ImGui::Text("en tu mano: %s", sceneObjects[agarradoLocal].id.c_str());
		estadoAgarreMostrado = true;
	}
	else if (networkGame.IsClient())
	{
		const uint32_t idPropio = networkGame.DynamicObjectOfPeer(networkGame.LocalPeerId());
		const auto propio = std::find_if(sceneObjects.begin(), sceneObjects.end(), [idPropio](const SceneObject& objeto)
			{ return idPropio != 0 && netgame::HashId(objeto.id) == idPropio; });
		if (propio != sceneObjects.end())
		{
			ImGui::Text("en tu mano (host autoritativo): %s", propio->id.c_str());
			estadoAgarreMostrado = true;
		}
	}
	if (!estadoAgarreMostrado && networkGame.IsHosting())
	{
		for (const auto& par : networkGame.PropietariosDinamicos())
			if (par.second != netgame::kSinDueno && par.second != net::kHostPeerId)
			{
				std::size_t indice = 0;
				if (netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(par.first, sceneObjects, indice))
				{
					ImGui::Text("sujeto por peer %u: %s", static_cast<unsigned>(par.second), sceneObjects[indice].id.c_str());
					estadoAgarreMostrado = true;
					break;
				}
			}
	}
	if (!estadoAgarreMostrado)
		ImGui::TextUnformatted("mano vacia (E sobre un objeto dinamico para agarrarlo)");
	if (physicsWorld.HasPlayerBody())
	{
		const glm::vec3 pies = physicsWorld.PlayerFeetPosition();
		ImGui::Text("jugador (pies): (%.2f, %.2f, %.2f) m  %s", pies.x, pies.y, pies.z,
			physicsWorld.IsPlayerGrounded() ? "en el suelo" : "en el aire");
	}
	ImGui::Separator();
	ImGui::TextUnformatted("Demo: cubo que cae (independiente de la habitacion)");
	if (!fallingCubeDemo.IsRunningNow())
	{
		if (ImGui::Button("Activar demo cubo")) fallingCubeDemo.Start();
	}
	else
	{
		if (ImGui::Button("Reiniciar demo")) fallingCubeDemo.Start();
		ImGui::SameLine();
		if (ImGui::Button("Quitar demo")) fallingCubeDemo.Stop();
		const physics::BodyPose pose = fallingCubeDemo.CubePose();
		const glm::vec3 speed = fallingCubeDemo.CubeVelocity();
		const glm::vec3 gravedad = physicsWorld.GravityValue();
		ImGui::Text("gravedad: (%.2f, %.2f, %.2f) m/s2", gravedad.x, gravedad.y, gravedad.z);
		ImGui::Text("cubo pos: (%.3f, %.3f, %.3f) m", pose.position.x, pose.position.y, pose.position.z);
		ImGui::Text("cubo vel: (%.3f, %.3f, %.3f) m/s", speed.x, speed.y, speed.z);
		ImGui::Text("estado: %s", fallingCubeDemo.CubeAtRest() ? "en reposo (dormido)" : "en movimiento");
	}
	ImGui::End();

#ifdef ENTORNVGI_LOAD_DIAGNOSTICS
	ImGui::Begin("Diagnostico de carga");
	const auto loadStats = scene::load_diagnostics::GetStats();
	const auto textureStats = scene::objtextures::GetCacheStats();
	if (loadStats.sceneLoadAttempts == 0)
		ImGui::TextUnformatted("Todavia no se ha cargado ninguna escena.");
	else
	{
		const auto& last = loadStats.lastScene;
		ImGui::TextWrapped("Ultima escena: %s (%s)", last.path.c_str(),
			last.succeeded ? "correcta" : "fallida");
		ImGui::Text("Tiempo ultima escena: %.3f ms | media: %.3f ms | intentos: %llu",
			last.elapsedMs,
			loadStats.totalSceneLoadMs / static_cast<double>(loadStats.sceneLoadAttempts),
			static_cast<unsigned long long>(loadStats.sceneLoadAttempts));
		ImGui::Text("OBJ en ultima escena: solicitados %llu | cargados %llu | reutilizados %llu",
			static_cast<unsigned long long>(last.objRequests),
			static_cast<unsigned long long>(last.objLoads),
			static_cast<unsigned long long>(last.objReuses));
		ImGui::Text("Texturas OBJ/MTL en ultima escena: solicitadas %llu | cargas reales %llu | aciertos cache %llu",
			static_cast<unsigned long long>(last.textureRequests),
			static_cast<unsigned long long>(last.textureLoads),
			static_cast<unsigned long long>(last.textureHits));
		ImGui::Text("Variantes Hirity cargadas en ultima escena: %llu",
			static_cast<unsigned long long>(last.hirityVariantLoads));
	}
	std::size_t hirityVariantsLoaded = 0;
	for (const auto& variant : loadStats.hirityVariants)
		if (variant.successfulLoads > 0) ++hirityVariantsLoaded;
	ImGui::Text("Variantes Hirity distintas cargadas: %zu/13 (cargas acumuladas: %llu)",
		hirityVariantsLoaded, static_cast<unsigned long long>(loadStats.hirityVariantLoads));
	ImGui::Text("Texturas OBJ/MTL activas: %zu | memoria estimada con mipmaps: %.2f MiB",
		textureStats.uniqueLoaded, static_cast<double>(textureStats.estimatedBytes) / (1024.0 * 1024.0));
	ImGui::TextWrapped("La memoria OBJ/MTL es una estimacion a partir de dimensiones/formato y mipmaps, no una medicion de memoria GPU.");
	if (ImGui::TreeNode("Tiempos de carga por variante Hirity"))
	{
		for (std::size_t i = 0; i < loadStats.hirityVariants.size(); ++i)
		{
			const auto& variant = loadStats.hirityVariants[i];
			if (variant.attempts == 0) continue;
			ImGui::Text("Variante %02zu: ultima %.3f ms | total %.3f ms | cargas correctas %llu/%llu",
				i, variant.lastLoadMs, variant.totalLoadMs,
				static_cast<unsigned long long>(variant.successfulLoads),
				static_cast<unsigned long long>(variant.attempts));
		}
		ImGui::TreePop();
	}
	ImGui::End();
#endif

	ImGui::Begin("Objetos animados GLB");
	ImGui::Text("Objetos animados GLB (Blender)");
	if (animatedObjects.objetos.empty())
		ImGui::TextUnformatted("Ninguno cargado (ver consola)");
	for (glb::AnimatedObject& objeto : animatedObjects.objetos)
	{
		ImGui::PushID(objeto.id.c_str());   // cada fila necesita un ID distinto para sus botones
		if (ImGui::Button("Abrir")) glb::BeginAnimation(objeto);     // depuración: reinicia la apertura
		ImGui::SameLine();
		if (ImGui::Button("Alternar") && !networkGame.IsClient()) glb::ToggleDoor(objeto);   // igual que pulsar E junto a la puerta
		ImGui::SameLine();
		ImGui::Text("%s  %s  %.2f / %.2f s", objeto.id.c_str(), glb::NombreDelEstado(objeto.estado),
			objeto.reproductor.tiempo, objeto.reproductor.duracion);
		ImGui::PopID();
	}
	ImGui::End();
}
}
