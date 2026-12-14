#include "src/gameplay/hirity/HiritiRuntime.h"
#include "src/gameplay/hirity/HiritiSoundVolume.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <random>
#include <sstream>

namespace game::hiriti
{
	namespace
	{
		float radioHiriti(const SceneObject& objeto)
		{
			return std::max({ std::abs(objeto.escala.x), std::abs(objeto.escala.y), std::abs(objeto.escala.z) });
		}

		float volumenSonidoHiriti(const HiritiContext& context, float volumenBase)
		{
			auto& sceneObjects = context.sceneObjects;
			auto& physicsScene = context.physicsScene;
			auto& physicsWorld = context.physicsWorld;

			if (!physicsWorld.HasPlayerBody() || !physicsScene) return volumenBase;

			glm::vec3 posicionHiriti(0.0f);
			const auto hiriti = std::find_if(sceneObjects.begin(), sceneObjects.end(),
				[](const SceneObject& objeto) { return objeto.id == "hiriti"; });
			if (hiriti == sceneObjects.end()) return volumenBase;

			posicionHiriti = hiriti->position;
			const int indice = static_cast<int>(std::distance(sceneObjects.begin(), hiriti));
			physicsScene->DynamicObjectPosition(indice, posicionHiriti);

			const glm::vec3 posicionJugador = physicsWorld.PlayerFeetPosition() +
				glm::vec3(0.0f, 0.0f, physicsWorld.PlayerEyeHeight());
			const float distancia = glm::length(posicionHiriti - posicionJugador);
			return AttenuateVolumeByDistance(volumenBase, distancia);
		}

		void reproducirSonidoAparicionHiriti(const HiritiContext& context)
		{
			// Use the approved Hiro cue. Directory enumeration could select retired
			// takes (including the old musical joke) from a stale runtime directory.
			// Alterna el saludo y la risa "Hee hee"; el cooldown de catalogo evita que la risa se repita.
			if (context.hiritiAnimation.TakeLaughTurn() &&
				PlayHiritiSound(context, "assets/audio/hirity/dialogue/reaction/voice_45.ogg", 1.0f)) return;
			PlayHiritiSound(context, "assets/audio/hirity/dialogue/appear/anotop_50.ogg", 1.0f);
		}

		bool reaparecerHiritiDetrasDelJugador(const HiritiContext& context, int indice, const SceneObject& objeto,
			const glm::vec3& piesJugador, glm::vec3& centroAparicion)
		{
			auto& physicsScene = context.physicsScene;

			const glm::vec2 frenteSinNormalizar = context.cameraHorizontalForward();
			const float longitudFrente = glm::length(frenteSinNormalizar);
			if (longitudFrente < 1.0e-4f) return false;
			const glm::vec2 atras = -frenteSinNormalizar / longitudFrente;
			const float radio = std::max(0.15f, radioHiriti(objeto));
			constexpr float angulos[] = { 0.0f, 0.5235987756f, -0.5235987756f,
				1.0471975512f, -1.0471975512f };
			constexpr float distancias[] = { 2.4f, 2.9f, 3.4f };

			for (float distancia : distancias)
			{
				for (float angulo : angulos)
				{
					const glm::vec2 direccion(
						atras.x * std::cos(angulo) - atras.y * std::sin(angulo),
						atras.x * std::sin(angulo) + atras.y * std::cos(angulo));
					const glm::vec3 candidato = piesJugador + glm::vec3(
						direccion.x * distancia, direccion.y * distancia, radio + 0.04f);
					const float distanciaObstaculo = physicsScene->DynamicObjectObstacleDistanceOnRay(
						indice, piesJugador + glm::vec3(0.0f, 0.0f, radio + 0.04f),
						glm::vec3(direccion.x, direccion.y, 0.0f), distancia);
					if (distanciaObstaculo < distancia - radio * 0.5f ||
						!physicsScene->CanPlaceDynamicObject(indice, candidato))
						continue;
					centroAparicion = candidato;
					return physicsScene->TeleportDynamicObject(indice, centroAparicion);
				}
			}
			return false;
		}
	}

	glm::vec3 HiritiPosition(const HiritiContext& context)
	{
		const auto it = std::find_if(context.sceneObjects.begin(), context.sceneObjects.end(),
			[](const SceneObject& object) { return object.id == "hiriti"; });
		if (it == context.sceneObjects.end()) return glm::vec3(0.0f);
		glm::vec3 position = it->position;
		if (context.physicsScene) context.physicsScene->DynamicObjectPosition(
			static_cast<int>(std::distance(context.sceneObjects.begin(), it)), position);
		return position;
	}

	bool PlayHiritiSound(const HiritiContext& context, const std::string& ruta, float volumenBase)
	{
		return context.playVoice && context.playVoice(ruta, volumenSonidoHiriti(context, volumenBase));
	}

	void UpdateHiriti(const HiritiContext& context, bool puedeDescubrir, bool puedeProcesarColisiones, float delta)
	{
		auto& hiritiAnimator = context.hiritiAnimation;
		auto& sceneObjects = context.sceneObjects;
		auto& physicsScene = context.physicsScene;
		auto& physicsWorld = context.physicsWorld;
		auto& networkGame = context.session;
		auto& hiritiFollowPlayerEnabled = context.hiritiFollowEnabled;
		auto& hiritiFollowStopDistance = context.hiritiStopDistance;
		auto& hiritiFollowMaxSpeed = context.hiritiMaxSpeed;
		auto& gazeOriginAndDirection = context.lookRay;
		auto& grabTraceEnabled = context.grabDiagnosticsEnabled;
		auto& emitGrabTrace = context.emitGrabDiagnostic;
		auto& traceGrab = context.traceGrab;

		const auto hiriti = std::find_if(sceneObjects.begin(), sceneObjects.end(),
			[](const SceneObject& objeto) { return objeto.id == "hiriti"; });
		if (hiriti == sceneObjects.end())
		{
			hiritiAnimator.Reset();
			hiritiFollowPlayerEnabled = false;
			return;
		}
		hiritiFollowPlayerEnabled = hiritiAnimator.IsDiscovered();

		if (puedeDescubrir && hiritiAnimator.UpdateGrabMe(delta))
			PlayHiritiSound(context, "assets/audio/hirity/dialogue/story/grab_me_keyboard_52.ogg");

		glm::vec3 origen(0.0f), direccion(0.0f);
		if (puedeDescubrir) gazeOriginAndDirection(origen, direccion);
		const int indice = static_cast<int>(std::distance(sceneObjects.begin(), hiriti));
		glm::vec3 velocidadHiriti(0.0f);
		physicsScene->DynamicObjectVelocity(indice, velocidadHiriti);
		const uint32_t idHiriti = netgame::HashId(hiriti->id);
		const bool propietarioRed = networkGame.IsActive() &&
			networkGame.DynamicOwner(idHiriti) != netgame::kSinDueno;
		if (networkGame.IsHosting() && propietarioRed) hiritiAnimator.ApplyNetworkDiscovery(true);
		const bool jugadorManipulaHiriti = physicsScene->HeldDynamicObject(indice) || propietarioRed;
		const bool puedeSeguir = hiritiAnimator.UpdateFollowSuspension(
			jugadorManipulaHiriti, velocidadHiriti, delta);
		const int varianteDanio = hiritiAnimator.UpdateContact(
			puedeProcesarColisiones && physicsScene->HasDynamicObjectContact(indice));
		if (varianteDanio >= 0)
		{
			traceGrab("hiriti-contact", idHiriti, networkGame.LocalPeerId(),
				networkGame.DynamicOwner(idHiriti), hiriti->position, velocidadHiriti,
				varianteDanio == 0 ? "contact-damage-audio" : "contact-damage-audio-long");
			PlayHiritiSound(context, varianteDanio == 0
				? "assets/audio/hirity/dialogue/interaction/damage_short_56.ogg"
				: "assets/audio/hirity/damage/damegehiritylong.ogg");
		}

		glm::vec3 centro = hiriti->position;
		physicsScene->DynamicObjectPosition(indice, centro);
		const net::PeerId owner = networkGame.IsActive() ? networkGame.DynamicOwner(idHiriti) : netgame::kSinDueno;
		hiritiAnimator.UpdateGazeTarget(owner, netgame::kSinDueno, delta);
		glm::vec3 ojos(0.0f);
		bool objetivoDisponible = false;
		// El propietario actual tiene prioridad sobre el ultimo objetivo guardado.
		const net::PeerId objetivo = jugadorManipulaHiriti
			? (owner != netgame::kSinDueno ? owner : networkGame.LocalPeerId())
			: hiritiAnimator.GazeTargetPeer();
		if (networkGame.IsActive() && objetivo != netgame::kSinDueno && objetivo != networkGame.LocalPeerId())
		{
			net::PoseEntry remota;
			if (networkGame.PoseOfPeer(objetivo, remota)) { ojos = netgame::PositionOfPose(remota.head); objetivoDisponible = true; }
		}
		else if (physicsWorld.HasPlayerBody())
		{
			// lookRay procede de la cabeza en escritorio y Quest; si no hay una
			// mirada de descubrimiento valida, se usan los ojos fisicos del jugador.
			ojos = jugadorManipulaHiriti && puedeDescubrir ? origen
				: physicsWorld.PlayerFeetPosition() + glm::vec3(0, 0, physicsWorld.PlayerEyeHeight());
			objetivoDisponible = true;
		}
		if (objetivoDisponible && hiritiAnimator.GazeEnabled())
		{
			const glm::vec3 haciaOjos = ojos - centro;
			const float distancia = glm::length(haciaOjos);
			if (!std::isfinite(distancia) || distancia > 10.0f || distancia < 1.0e-4f)
				objetivoDisponible = false;
			else if (!jugadorManipulaHiriti &&
				physicsScene->DynamicObjectObstacleDistanceOnRay(indice, centro, haciaOjos, distancia) < distancia - 0.6f)
				objetivoDisponible = false;
		}
		hiritiAnimator.SetGazeTargetAvailable(objetivoDisponible);
		if (jugadorManipulaHiriti && std::isfinite(delta) && delta > 0.0f)
			hiritiAnimator.UpdateHeldGaze(ojos - centro, objetivoDisponible);
		else
			hiritiAnimator.UpdateVisualGaze(ojos - centro, objetivoDisponible, !puedeSeguir, delta);
		if (grabTraceEnabled())
		{
			static double ultimaMuestraHiriti = 0.0;
			if (context.clockSeconds() - ultimaMuestraHiriti >= 0.5)
			{
				const net::PeerId propietario = networkGame.IsActive()
					? networkGame.DynamicOwner(idHiriti) : netgame::kSinDueno;
				std::ostringstream registro;
				registro << "[grab] hiriti id=" << idHiriti << " owner=" << propietario
					<< " body=" << (networkGame.IsClient() ? "kinematic-replica" : "authoritative-dynamic")
					<< " held=" << (jugadorManipulaHiriti ? "yes" : "no")
					<< " tracking=" << (networkGame.IsClient() ? "host-authoritative-unknown" :
						(puedeSeguir ? "eligible" : "suspended-or-stabilizing"))
					<< " followTarget=" << (networkGame.IsHosting() ? "host-local-player" : (networkGame.IsClient() ? "host-authoritative" : "offline-local-player"))
					<< " respawnElapsed=" << hiritiAnimator.TimeSinceRespawn()
					<< " pos=(" << centro.x << ',' << centro.y << ',' << centro.z << ") velocity=("
					<< velocidadHiriti.x << ',' << velocidadHiriti.y << ',' << velocidadHiriti.z << ')';
				emitGrabTrace(registro.str());
				ultimaMuestraHiriti = context.clockSeconds();
			}
		}
		bool reaparecio = false;
		if (puedeProcesarColisiones && physicsWorld.HasPlayerBody())
		{
			const glm::vec3 piesJugador = physicsWorld.PlayerFeetPosition();
			const float distanciaAlJugador = glm::length(glm::vec2(
				piesJugador.x - centro.x, piesJugador.y - centro.y));
			const bool interaccionJugador = jugadorManipulaHiriti || !puedeSeguir;
			if (hiritiAnimator.UpdateRespawnTimer(
				distanciaAlJugador > game::HiritiAnimator::DistanciaParaReaparecer,
				interaccionJugador, delta))
			{
				glm::vec3 centroAparicion(0.0f);
				if (reaparecerHiritiDetrasDelJugador(context, indice, *hiriti, piesJugador, centroAparicion))
				{
					centro = centroAparicion;
					reaparecio = true;
					hiritiAnimator.RegisterRespawn();
					traceGrab("hiriti-respawn", idHiriti, net::kHostPeerId,
						networkGame.DynamicOwner(idHiriti), centro, centroAparicion,
						"host-authoritative-respawn-after-distance-and-cooldown-conditions");
					reproducirSonidoAparicionHiriti(context);
				}
			}
		}
		if (!reaparecio && hiritiFollowPlayerEnabled && puedeProcesarColisiones && physicsWorld.HasPlayerBody() &&
			puedeSeguir && delta > 0.0f)
		{
			const glm::vec3 piesJugador = physicsWorld.PlayerFeetPosition();
			const glm::vec2 haciaJugador(piesJugador.x - centro.x, piesJugador.y - centro.y);
			const float distanciaJugador = glm::length(haciaJugador);
			const glm::vec2 direccionObjetivo = distanciaJugador > 1.0e-4f
				? haciaJugador / distanciaJugador : glm::vec2(0.0f);
			constexpr float angulosSonda[] = { 0.0f, 0.7853981634f, -0.7853981634f,
				1.5707963268f, -1.5707963268f };
			std::array<float, 5> distanciasObstaculos{};
			for (std::size_t i = 0; i < distanciasObstaculos.size(); ++i)
			{
				const float coseno = std::cos(angulosSonda[i]);
				const float seno = std::sin(angulosSonda[i]);
				const glm::vec3 direccion(
					direccionObjetivo.x * coseno - direccionObjetivo.y * seno,
					direccionObjetivo.x * seno + direccionObjetivo.y * coseno,
					0.0f);
				distanciasObstaculos[i] = physicsScene->DynamicObjectObstacleDistanceOnRay(
					indice, centro, direccion, game::HiritiAnimator::AlcanceAnticipacionObstaculos);
			}
			const glm::vec3 direccionSeguimiento = game::HiritiAnimator::ComputeFollowDirection(
				centro, piesJugador, distanciasObstaculos);
			const glm::vec3 aceleracion = game::HiritiAnimator::ComputeFollowAcceleration(
				centro, piesJugador, velocidadHiriti, direccionSeguimiento,
				hiritiFollowStopDistance, hiritiFollowMaxSpeed, 3.2f);
			physicsScene->ApplyDynamicObjectHorizontalAcceleration(
				indice, aceleracion, std::min(delta, 0.05f));
		}
		// La primera mirada dispara el saludo y el impulso inicial.
		if (hiritiAnimator.Update(puedeDescubrir, origen, direccion, centro, radioHiriti(*hiriti)))
		{
			hiritiFollowPlayerEnabled = true;
			// Solo el host/offline impulsa el cuerpo; el adaptador activa el dialogo local.
			if (puedeProcesarColisiones &&
				!physicsScene->PushDynamicObject(indice, glm::vec3(0.0f, 0.0f, 0.75f)))
				std::cerr << "No se pudo dar el impulso inicial a Hiriti.\n";
			std::cout << "Has descubierto a Hirity.\n";
		}
	}

	void UpdateAmbientAudio(const HiritiContext& context, bool activo, float delta)
	{
		auto& hiritiAudioTimer = context.hiritiAudioTimer;
		static std::mt19937 generador(std::random_device{}());
		static int ultimoAmbiente = -1;
		switch (hiritiAudioTimer.Update(activo, delta))
		{
		case game::HiritiAudioTimer::AudioEvent::Ambient:
			if (ultimoAmbiente < 0) ultimoAmbiente = std::uniform_int_distribution<int>(0, 1)(generador);
			else ultimoAmbiente = 1 - ultimoAmbiente;
			PlayHiritiSound(context, ultimoAmbiente == 0
				? "assets/audio/hirity/ambient/cough.ogg"
				: "assets/audio/hirity/ambient/pasosfuertes.ogg");
			break;
		case game::HiritiAudioTimer::AudioEvent::Searching:
			break;
		case game::HiritiAudioTimer::AudioEvent::None:
			break;
		}
	}
}
