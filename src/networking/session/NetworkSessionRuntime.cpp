#include "src/networking/session/NetworkSessionRuntime.h"

#include "src/networking/replication/Game/HostPhysicsPublication.h"
#include "src/networking/replication/Game/SceneNetworkState.h"
#include "src/networking/session/SessionRules.h"

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <sstream>
#include <utility>

namespace netgame::session
{
	namespace
	{
		// Adaptador de entrada. SOLO LEE la camara/mandos; nunca los modifica (la pose local manda).
		bool BuildLocalPose(const SessionContext& context, net::PoseEntry& pose)
		{
			return context.localPose && context.localPose(pose);
		}

		bool FindDynamicObject(const SessionContext& context, uint32_t id, std::size_t& indice)
		{
			const auto& sceneObjects = context.sceneObjects;
			return netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(id, sceneObjects, indice);
		}

		bool ApplySceneState(const SessionContext& context, const std::vector<netgame::SceneObjectState>& estados)
		{
			auto& sceneObjects = context.sceneObjects;
			auto& networkGame = context.session;
			const auto& rebuildPhysicsAfterEditing = context.rebuildPhysics;

			std::vector<std::pair<std::size_t, const netgame::SceneObjectState*>> aplicaciones;
			std::map<uint32_t, bool> idsRecibidos;
			for (const auto& e : estados)
			{
				if (!netgame::IsValidSceneObjectState(e)) return false;
				idsRecibidos[e.id] = true; // varios cambios fiables del mismo objeto se aplican en orden
			}
			for (const auto& par : idsRecibidos)
			{
				const auto it = std::find_if(estados.rbegin(), estados.rend(), [&](const auto& e) { return e.id == par.first; });
				if (it == estados.rend()) return false;
				std::size_t indice = sceneObjects.size(), coincidencias = 0;
				for (std::size_t i = 0; i < sceneObjects.size(); ++i)
					if (netgame::HashId(sceneObjects[i].id) == par.first) { indice = i; ++coincidencias; }
				if (coincidencias != 1) return false; // desconocido o ID de escena ambiguo
				aplicaciones.push_back({ indice, &*it });
			}
			std::vector<std::pair<std::size_t, SceneObject>> anteriores;
			for (const auto& aplicacion : aplicaciones)
			{
				SceneObject& objeto = sceneObjects[aplicacion.first];
				anteriores.push_back({ aplicacion.first, objeto });
				const auto& e = *aplicacion.second;
				objeto.position = e.position; objeto.eulerRotation = e.eulerRotation; objeto.escala = e.escala;
				objeto.fisica.presente = e.hasCollision;
				objeto.fisica.tipo = netgame::ReplicaPhysicsType(e.hasCollision, e.collisionKind,
					objeto.fisica.tipo, physics::BodyType::Dynamic, physics::BodyType::Bouncer,
					physics::BodyType::Static);
				objeto.fisica.halfExtents = e.halfExtents; objeto.fisica.desplazamiento = e.desplazamiento; objeto.fisica.masa = e.masa;
			}
			std::string error;
			if (!aplicaciones.empty() && !rebuildPhysicsAfterEditing(error, !networkGame.IsClient()))
			{
				for (const auto& anterior : anteriores) sceneObjects[anterior.first] = anterior.second;
				std::cerr << "Red: se rechazo un cambio de escena porque Bullet no pudo reconstruirlo: " << error << '\n';
				return false;
			}
			return true;
		}
	}

	bool CaptureSceneState(const SessionContext& context, std::vector<SceneObjectState>& salida)
	{
		return netgame::scene_network_state::CaptureSceneNetworkStates(context.sceneObjects, salida);
	}

	void StartSession(const SessionContext& context, const NetworkConfig& cfg)
	{
		auto& networkGame = context.session;
		auto& animatedObjects = context.animatedObjects;
		auto& networkDoors = context.networkDoors;
		bool& fisicaRedEnModoReplica = context.state.physicsInReplicaMode;
		auto& objetosDormidosAntes = context.state.sleepingObjects;
		auto& bufferFisicaRemota = context.state.remotePhysics;
		const auto& rebuildPhysicsAfterEditing = context.rebuildPhysics;

		if (cfg.rol == net::Role::Offline)
		{
			const bool eraCliente = networkGame.IsClient();
			networkGame.Stop();
			if (eraCliente || fisicaRedEnModoReplica) { std::string error; rebuildPhysicsAfterEditing(error, true); fisicaRedEnModoReplica = false; }
			return;
		}
		std::fprintf(stderr, "Red: solicitud de %s (puerto UDP %u, nombre '%s', fase actual %d).\n",
			cfg.rol == net::Role::Host ? "crear sala" : "conectar", static_cast<unsigned>(cfg.puerto), cfg.nombre.c_str(),
			static_cast<int>(networkGame.GetDiagnosticInfo().fase));
		if (networkGame.IsOnline())
		{
			std::fprintf(stderr, "Red: solicitud ignorada, ya hay una sesion en marcha; se debe detener antes.\n");
			return;
		}
		bufferFisicaRemota.clear(); objetosDormidosAntes.clear();
		networkDoors = std::make_unique<netgame::GlbDoors>(animatedObjects);
		const std::string nombreEscena = context.sceneName();
		std::vector<netgame::SceneObjectState> estadoEscena;
		if (!CaptureSceneState(context, estadoEscena) || !networkGame.SetSceneState(estadoEscena, false))
		{
			networkGame.ReportStartFailure("La escena tiene IDs duplicados o propiedades no validas: no se inicia la sesion.");
			return;
		}
		const std::string escena = netgame::SceneNetworkFingerprint(nombreEscena, estadoEscena);
		const glm::vec3 posicionObjetoPrueba = SharedObjectSpawnPosition(context.eyePosition(), context.viewForward());
		if (!networkGame.Start(cfg, escena, networkDoors.get(), posicionObjetoPrueba))
		{
			std::fprintf(stderr, "Red: NetworkGame::Start rechazo la solicitud (estado %s).\n", networkGame.GetDiagnosticInfo().estado.c_str());
			return;
		}
		std::fprintf(stderr, "Red: arrancando %s en UDP %u (ENet se inicializa y abre el socket en un hilo aparte).\n",
			cfg.rol == net::Role::Host ? "host" : "cliente", static_cast<unsigned>(cfg.puerto));
		std::string errorFisica;
		if (!rebuildPhysicsAfterEditing(errorFisica, cfg.rol != net::Role::Client))
		{
			std::cerr << "Red: no se pudo preparar la autoridad fisica de la escena: " << errorFisica << '\n';
			networkGame.Stop();
		}
		else fisicaRedEnModoReplica = cfg.rol == net::Role::Client;
	}

	void StopSession(const SessionContext& context)
	{
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;
		bool& fisicaRedEnModoReplica = context.state.physicsInReplicaMode;
		auto& objetosDormidosAntes = context.state.sleepingObjects;
		auto& agarresRemotosDesdeCabeza = context.state.headAnchoredRemoteGrabs;
		auto& bufferFisicaRemota = context.state.remotePhysics;
		const auto& rebuildPhysicsAfterEditing = context.rebuildPhysics;
		const auto& traceGrab = context.traceGrab;

		const bool eraCliente = networkGame.IsClient();
		if (networkGame.IsHosting())
		{
			for (const auto& par : networkGame.PropietariosDinamicos())
			{
				if (par.second == netgame::kSinDueno || par.second == net::kHostPeerId) continue;
				std::size_t indice = 0;
				if (FindDynamicObject(context, par.first, indice))
				{
					const bool liberado = physicsScene->ReleaseRemoteDynamic(static_cast<int>(indice), glm::vec3(0.0f));
					glm::vec3 position(0.0f);
					if (liberado) physicsScene->DynamicObjectPosition(static_cast<int>(indice), position);
					traceGrab("disconnect-release", par.first, par.second, par.second, position,
						glm::vec3(0.0f), liberado ? "host-session-stopped-and-cleared-peer-owner" : "host-session-stopped-constraint-not-active");
				}
				agarresRemotosDesdeCabeza.erase(par.first);
				networkGame.SetDynamicOwner(par.first, netgame::kSinDueno);
			}
		}
		networkGame.Stop();
		bufferFisicaRemota.clear(); objetosDormidosAntes.clear();
		agarresRemotosDesdeCabeza.clear();
		if (eraCliente || fisicaRedEnModoReplica)
		{
			std::string error;
			if (!rebuildPhysicsAfterEditing(error, true)) std::cerr << "Offline: no se pudo restaurar la simulacion local: " << error << '\n';
			fisicaRedEnModoReplica = false;
		}
	}

	void UpdateSession(const SessionContext& context, double ahora, bool jugando)
	{
		auto& sceneObjects = context.sceneObjects;
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;
		bool& fisicaRedEnModoReplica = context.state.physicsInReplicaMode;
		auto& objetosDormidosAntes = context.state.sleepingObjects;
		auto& agarresRemotosDesdeCabeza = context.state.headAnchoredRemoteGrabs;
		auto& bufferFisicaRemota = context.state.remotePhysics;
		const auto& rebuildPhysicsAfterEditing = context.rebuildPhysics;
		const auto& traceGrab = context.traceGrab;
		const auto& grabTraceEnabled = context.grabDebugActive;
		const auto& fpsInputActive = context.fpsInputActive;
		const auto& gazeOriginAndDirection = context.lookRay;

		if (!networkGame.IsOnline())
		{
			if (fisicaRedEnModoReplica)
			{
				std::string error;
				if (!rebuildPhysicsAfterEditing(error, true)) std::cerr << "Red: no se pudo restaurar Bullet local: " << error << '\n';
				fisicaRedEnModoReplica = false;
			}
			return;
		}
		net::PoseEntry pose;
		const bool hayPose = BuildLocalPose(context, pose);
		networkGame.Update(ahora, hayPose ? &pose : nullptr);
		if (networkGame.IsHosting())
		{
			std::vector<netgame::DynamicObjectRequest> solicitudes;
			networkGame.TakePhysicsRequests(solicitudes);
			for (const auto& solicitud : solicitudes)
			{
				const net::PeerId propietario = networkGame.DynamicOwner(solicitud.id);
				std::size_t indice = 0;
				if (solicitud.grabActionHandle)
				{
					if (!netgame::CanAcquireDynamic(propietario, solicitud.peer,
						networkGame.DynamicObjectOfPeer(solicitud.peer)) || !FindDynamicObject(context, solicitud.id, indice))
					{
						traceGrab("reject", solicitud.id, solicitud.peer, propietario, solicitud.origen,
							solicitud.direccion, "owned-busy-or-unknown-dynamic-id");
						continue;
					}
					net::PoseEntry poseRemota;
					if (!networkGame.PoseOfPeer(solicitud.peer, poseRemota))
					{
						traceGrab("reject", solicitud.id, solicitud.peer, propietario, solicitud.origen,
							solicitud.direccion, "peer-pose-unavailable");
						continue;
					}
					if (!RemoteGrabRayMatchesPose(solicitud.origen, solicitud.direccion, poseRemota))
					{
						traceGrab("reject", solicitud.id, solicitud.peer, propietario, solicitud.origen,
							solicitud.direccion, "ray-origin-or-direction-does-not-match-peer-pose");
						continue;
					}
					if (!physicsScene->HoldRemoteDynamic(static_cast<int>(indice), solicitud.origen, solicitud.direccion))
					{
						traceGrab("reject", solicitud.id, solicitud.peer, propietario, solicitud.origen,
							solicitud.direccion, "host-ray-missed-target-or-target-already-constrained");
						continue;
					}
					// En escritorio el rayo sale de la cabeza, mientras que la mano del avatar es un
					// marcador visual a 0,5 m. En VR el rayo y la pose real salen del mismo mando.
					const bool desdeCabeza = GrabAnchorsToHead(solicitud.origen, poseRemota);
					agarresRemotosDesdeCabeza[solicitud.id] = desdeCabeza;
					networkGame.SetDynamicOwner(solicitud.id, solicitud.peer);
					glm::vec3 posicionObjeto(0.0f);
					physicsScene->DynamicObjectPosition(static_cast<int>(indice), posicionObjeto);
					const net::Transform7& poseAgarre = desdeCabeza ? poseRemota.head : poseRemota.rightHand;
					const glm::vec3 puntoAgarre = physics::PhysicsScene::GrabDestination(
						netgame::PositionOfPose(poseAgarre), netgame::RotationOfPose(poseAgarre) * glm::vec3(0, 1, 0));
					traceGrab("accepted", solicitud.id, solicitud.peer, solicitud.peer, posicionObjeto,
						puntoAgarre, desdeCabeza ? "host-dynamic-remote-constraint-head-anchor" : "host-dynamic-remote-constraint-vr-hand-anchor");
					if (sceneObjects[indice].id == "hiriti") context.onHiritiGrabbed();
				}
				else if (propietario == solicitud.peer)
				{
					const bool liberado = FindDynamicObject(context, solicitud.id, indice) &&
						physicsScene->ReleaseRemoteDynamic(static_cast<int>(indice), solicitud.speed);
					glm::vec3 posicionLiberada(0.0f);
					if (liberado) physicsScene->DynamicObjectPosition(static_cast<int>(indice), posicionLiberada);
					traceGrab(solicitud.desconexionPeer ? "disconnect-release" : (liberado ? "released" : "release-rejected"), solicitud.id, solicitud.peer,
						propietario, posicionLiberada, solicitud.speed,
						solicitud.desconexionPeer
							? (liberado ? "peer-left-and-host-restored-gravity" : "peer-left-but-constraint-not-active")
							: (liberado ? "host-restored-gravity-and-applied-throw-velocity" : "constraint-was-not-active"));
					if (liberado && sceneObjects[indice].id == "hiriti")
						context.onHiritiThrown(ThrowChargeFromReleaseVelocity(solicitud.speed));
					agarresRemotosDesdeCabeza.erase(solicitud.id);
					// La propiedad también se limpia si el cuerpo ya no existe/reconstruyó.
					networkGame.SetDynamicOwner(solicitud.id, netgame::kSinDueno);
				}
				else if (!solicitud.grabActionHandle)
				{
					traceGrab("release-rejected", solicitud.id, solicitud.peer, propietario,
						solicitud.speed, glm::vec3(0.0f), "requester-is-not-current-owner");
				}
			}

			for (const auto& par : networkGame.PropietariosDinamicos())
			{
				if (par.second == netgame::kSinDueno) continue;
				static std::map<uint32_t, double> ultimaMuestraAgarre;
				std::size_t indice = 0; net::PoseEntry poseRemota;
				if (!FindDynamicObject(context, par.first, indice)) continue;
				if (par.second == net::kHostPeerId)
				{
					if (physicsScene->GrabbedObject() != static_cast<int>(indice))
					{
						traceGrab("auto-drop", par.first, par.second, par.second, glm::vec3(0.0f),
							glm::vec3(0.0f), "host-owner-set-but-local-constraint-missing-owner-cleared");
						agarresRemotosDesdeCabeza.erase(par.first);
						networkGame.SetDynamicOwner(par.first, netgame::kSinDueno);
					}
					else if (grabTraceEnabled())
					{
						auto& ultima = ultimaMuestraAgarre[par.first];
						if (ahora - ultima >= 0.5)
						{
							glm::vec3 position(0.0f);
							if (physicsScene->DynamicObjectPosition(static_cast<int>(indice), position))
								traceGrab("holding", par.first, net::kHostPeerId, net::kHostPeerId, position,
									position, "host-local-dynamic-constraint-active");
							ultima = ahora;
						}
					}
					continue;
				}
				if (!networkGame.PoseOfPeer(par.second, poseRemota)) continue;
				const auto anclaje = agarresRemotosDesdeCabeza.find(par.first);
				const bool desdeCabeza = anclaje != agarresRemotosDesdeCabeza.end() && anclaje->second;
				const net::Transform7& poseAnclaje = desdeCabeza ? poseRemota.head : poseRemota.rightHand;
				const glm::vec3 origenAgarre = netgame::PositionOfPose(poseAnclaje);
				const glm::vec3 direccionAgarre = netgame::RotationOfPose(poseAnclaje) * glm::vec3(0, 1, 0);
				const glm::vec3 destino = physicsScene->RemoteGrabDestination(static_cast<int>(indice), origenAgarre, direccionAgarre);
				glm::vec3 posicionActual(0.0f);
				if (!physicsScene->DynamicObjectPosition(static_cast<int>(indice), posicionActual))
				{
					traceGrab("auto-drop", par.first, par.second, par.second, glm::vec3(0.0f),
						glm::vec3(0.0f), "host-body-missing-position-unavailable-owner-cleared");
					agarresRemotosDesdeCabeza.erase(par.first);
					networkGame.SetDynamicOwner(par.first, netgame::kSinDueno);
				}
				else if (glm::distance(posicionActual, destino) > physics::PhysicsScene::SoltarSiSeAleja)
				{
					const bool liberado = physicsScene->ReleaseRemoteDynamic(static_cast<int>(indice), glm::vec3(0.0f));
					traceGrab(liberado ? "auto-release" : "auto-drop", par.first, par.second, par.second, posicionActual,
						destino, liberado ? "host-dynamic-constraint-exceeded-two-meter-limit" : "distance-limit-but-constraint-not-active");
					agarresRemotosDesdeCabeza.erase(par.first);
					networkGame.SetDynamicOwner(par.first, netgame::kSinDueno);
				}
				else
				{
					physicsScene->UpdateRemoteGrab(static_cast<int>(indice), destino);
					if (grabTraceEnabled())
					{
						auto& ultima = ultimaMuestraAgarre[par.first];
						if (ahora - ultima >= 0.5)
						{
							traceGrab("holding", par.first, par.second, par.second, posicionActual,
								destino, physicsScene->HeldDynamicObject(static_cast<int>(indice))
									? "host-dynamic-constraint-active" : "owner-set-but-constraint-missing");
							ultima = ahora;
						}
					}
				}
			}

			if (jugando)
			{
				std::vector<physics::PhysicsScene::DynamicState> fisicos;
				physicsScene->CaptureDynamicStates(fisicos);
				std::vector<net::DynamicStateEntry> estados;
				estados.reserve(fisicos.size());
				for (const auto& fisico : fisicos)
				{
					if (fisico.objectIndex < 0 || fisico.objectIndex >= static_cast<int>(sceneObjects.size())) continue;
					net::DynamicStateEntry estado;
					estado.objectId = netgame::HashId(sceneObjects[fisico.objectIndex].id);
					estado.tick = PhysicsSnapshotTick(ahora);
					estado.transform = netgame::ToTransform(fisico.pose.position, fisico.pose.eulerRotation);
					for (int i = 0; i < 3; ++i)
					{
						estado.linearVelocity[i] = fisico.speed[i];
						estado.angularVelocity[i] = fisico.angularSpeed[i];
					}
					estado.owner = networkGame.DynamicOwner(estado.objectId);
					estado.flags = PhysicsStateFlags(fisico.activo, estado.owner);
					estados.push_back(estado);
					if (netgame::publication::ObserveHostSleepTransition(
						objetosDormidosAntes, estado.objectId, fisico.activo))
						networkGame.PublishFinalPhysicsState(estado);
				}
				networkGame.SendPhysicsStates(estados);
			}
		}
		if (networkGame.IsClient())
		{
			const uint32_t objetoPropio = networkGame.DynamicObjectOfPeer(networkGame.LocalPeerId());
			const auto hiritiPropio = std::find_if(sceneObjects.begin(), sceneObjects.end(), [objetoPropio](const SceneObject& objeto)
				{ return objetoPropio != 0 && netgame::HashId(objeto.id) == objetoPropio && objeto.id == "hiriti"; });
			if (hiritiPropio != sceneObjects.end()) context.onHiritiGrabbed();

			std::vector<netgame::SceneObjectState> estados;
			networkGame.TakeSceneStates(estados);
			if (!estados.empty() && !ApplySceneState(context, estados))
				std::cerr << "Red: actualizacion de objeto desconocido, ambiguo o incompatible descartada.\n";

			std::vector<net::DynamicStateEntry> finales;
			networkGame.TakeReliablePhysicsStates(finales);
			for (const auto& estado : finales)
				netgame::timeline::ApplyReliableFinalPhysicsState(bufferFisicaRemota, estado, ahora);
			for (const auto& par : networkGame.EstadosFisicosRemotos())
				netgame::timeline::StoreRemotePhysicsSample(bufferFisicaRemota, par.second, ahora);

			static double ultimoTiempoFisica = ahora;
			const float delta = std::clamp(static_cast<float>(ahora - ultimoTiempoFisica), 0.0f, 0.1f);
			ultimoTiempoFisica = ahora;
			std::vector<physics::PhysicsScene::DynamicState> locales;
			const bool hayObjetosActivos = std::any_of(bufferFisicaRemota.begin(), bufferFisicaRemota.end(),
				[](const auto& par) { return !par.second.empty() && (par.second.back().state.flags & 1) != 0; });
			if (hayObjetosActivos) physicsScene->CaptureDynamicStates(locales);
			for (auto& par : bufferFisicaRemota)
			{
				std::size_t indice = 0;
				if (!FindDynamicObject(context, par.first, indice) || par.second.empty()) continue;
				auto objetivo = netgame::timeline::InterpolateRemotePhysicsState(par.second, ahora);
				physics::PhysicsScene::DynamicState aplicado;
				aplicado.objectIndex = static_cast<int>(indice);
				aplicado.pose.position = netgame::PositionOfPose(objetivo.transform);
				aplicado.pose.eulerRotation = netgame::RotationOfPose(objetivo.transform);
				if ((objetivo.flags & 1) != 0)
				{
					auto actual = std::find_if(locales.begin(), locales.end(), [&](const auto& e) { return e.objectIndex == static_cast<int>(indice); });
					if (actual != locales.end())
					{
						const auto mezcla = netgame::timeline::BlendRemotePhysicsPose(
							actual->pose.position, actual->pose.eulerRotation,
							aplicado.pose.position, aplicado.pose.eulerRotation, delta);
						aplicado.pose.position = mezcla.position;
						aplicado.pose.eulerRotation = mezcla.rotation;
					}
				}
				physicsScene->ApplyReplicatedState(aplicado);
				const net::PeerId propietario = networkGame.DynamicOwner(par.first);
				if (grabTraceEnabled() && propietario != netgame::kSinDueno &&
					networkGame.IsClient())
				{
					static std::map<uint32_t, double> ultimaMuestraReplica;
					auto& ultima = ultimaMuestraReplica[par.first];
					if (ahora - ultima >= 0.5)
					{
						const auto& eulerRotation = aplicado.pose.eulerRotation;
						const auto rotacionObjetivo = netgame::RotationOfPose(objetivo.transform);
						std::ostringstream detalle;
						detalle << "client-kinematic;hostSnapshotTick=" << objetivo.tick << ";position-is-interpolated-from-host;rotation=("
							<< eulerRotation.x << ',' << eulerRotation.y << ',' << eulerRotation.z << ',' << eulerRotation.w
							<< ");host-target-rotation=(" << rotacionObjetivo.x << ',' << rotacionObjetivo.y << ','
							<< rotacionObjetivo.z << ',' << rotacionObjetivo.w << ')';
						traceGrab("replica", par.first, propietario, propietario, aplicado.pose.position,
							netgame::PositionOfPose(objetivo.transform), detalle.str().c_str());
						ultima = ahora;
					}
				}
			}
			// The host remains the only physics authority, but the client holding an object should see
			// its own hand move it immediately. Apply a presentation-only pose after remote snapshots;
			// the next host snapshot still reconciles the kinematic replica and other peers see authority.
			if (jugando && hayPose && fpsInputActive())
			{
				const uint32_t objetoPropioConfirmado = networkGame.DynamicObjectOfPeer(networkGame.LocalPeerId());
				const uint32_t objetoPropioPendiente = networkGame.PendingDynamicGrab(ahora);
				const uint32_t objetoPropio = objetoPropioConfirmado != 0
					? objetoPropioConfirmado : objetoPropioPendiente;
				std::size_t indice = 0;
				if (objetoPropio != 0 && FindDynamicObject(context, objetoPropio, indice))
				{
					glm::vec3 origen, direccionMirada;
					gazeOriginAndDirection(origen, direccionMirada);
					const bool desdeCabeza = GrabAnchorsToHead(origen, pose);
					const net::Transform7& anclaje = desdeCabeza ? pose.head : pose.rightHand;
					const glm::vec3 mano = netgame::PositionOfPose(anclaje);
					const glm::vec3 direccion = netgame::RotationOfPose(anclaje) * glm::vec3(0, 1, 0);
					const glm::vec3 destino = physics::PhysicsScene::GrabDestination(mano, direccion);
					if (physicsScene->CanPlaceDynamicObject(static_cast<int>(indice), destino))
						physicsScene->SetKinematicDynamicObjectPosition(static_cast<int>(indice), destino);
				}
			}
		}
		if (jugando && networkGame.IsActive() && fpsInputActive())
		{
			glm::vec3 origen, direccion;
			gazeOriginAndDirection(origen, direccion);
			networkGame.UpdateCarry(origen, direccion, ahora);
		}
	}
}
