#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/gameplay/interaction/InteractionQueries.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <algorithm>
#include <cmath>

namespace game::interaction
{
	namespace
	{
		// Point of the door leaf reached by the ray of the query that identified it; null when it is not finite.
		std::optional<glm::vec3> RayHitPoint(const glm::vec3& origin, const glm::vec3& direction, float distance)
		{
			const float length = glm::length(direction);
			if (!std::isfinite(length) || length <= 1.0e-6f || !std::isfinite(distance) || distance < 0.0f)
				return std::nullopt;
			const glm::vec3 hit = origin + direction / length * distance;
			if (!std::isfinite(hit.x) || !std::isfinite(hit.y) || !std::isfinite(hit.z)) return std::nullopt;
			return hit;
		}

		bool UsesDoorLock(const InteractionContext& context)
		{
			return context.keyInventory && !context.session.IsOnline() && !context.xrSessionRunning();
		}

		bool HeldObjectAimedAtGlassware(const InteractionContext& context, int& glasswareIndex)
		{
			if (context.session.IsActive() || !context.chemicalPuzzle ||
				!context.physicsScene || !context.physicsScene->HasGrab()) return false;

			glm::vec3 origin, direction;
			context.lookRay(origin, direction);
			const physics::IdCuerpo body = context.physicsWorld.BodyAtRayEnd(origin, direction,
				std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION),
				nullptr, context.physicsWorld.HeldBody());
			glasswareIndex = context.physicsScene->IndexObjectOfBody(body);
			return context.chemicalPuzzle->esVasoPrincipal(glasswareIndex);
		}

		bool HeldChemicalAimedAtGlassware(const InteractionContext& context,
			int& bottleIndex, int& glasswareIndex, int& chemicalIndex)
		{
			if (!context.chemicalPuzzle || !context.physicsScene || !context.physicsScene->HasGrab())
				return false;
			bottleIndex = context.physicsScene->GrabbedObject();
			chemicalIndex = context.chemicalPuzzle->indiceQuimicoDeObjeto(bottleIndex);
			return chemicalIndex >= 0 && HeldObjectAimedAtGlassware(context, glasswareIndex);
		}

		bool HeldMixedVesselAimedAtTelevision(const InteractionContext& context, int& televisionIndex)
		{
			if (context.session.IsActive() || !context.chemicalPuzzle ||
				!context.chemicalPuzzle->usaValidacionEnTelevision() ||
				!context.physicsScene || !context.physicsScene->HasGrab()) return false;

			const int heldIndex = context.physicsScene->GrabbedObject();
			if (!context.chemicalPuzzle->esVasoPrincipal(heldIndex)) return false;

			glm::vec3 origin, direction;
			context.lookRay(origin, direction);
			const physics::IdCuerpo body = context.physicsWorld.BodyAtRayEnd(origin, direction,
				std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION),
				nullptr, context.physicsWorld.HeldBody());
			televisionIndex = context.physicsScene->IndexObjectOfBody(body);
			return context.chemicalPuzzle->esTelevision(televisionIndex);
		}

		std::string ChemicalPourPrompt(const ChemicalPuzzleObj& puzzle, int chemicalIndex)
		{
			std::string prompt = "[E] Verter color " + std::to_string(chemicalIndex + 1) + " | Mezcla:";
			const auto& amounts = puzzle.puzzle().getActuales();
			for (int i = 0; i < ChemicalPuzzle::NUM_QUIMICOS; ++i)
				prompt += " " + std::to_string(amounts[static_cast<std::size_t>(i)]);
			return prompt;
		}

		std::string ChemicalValidationPrompt(const ChemicalPuzzleObj& puzzle)
		{
			switch (puzzle.resultadoValidacion()) {
			case ChemicalPuzzleObj::ResultadoValidacion::Correcto:
				return "Solución correcta";
			case ChemicalPuzzleObj::ResultadoValidacion::Incorrecto:
				return "Solución incorrecta. Mezcla reiniciada";
			case ChemicalPuzzleObj::ResultadoValidacion::Ninguno:
				return "[E] Comprobar mezcla";
			}
			return "[E] Comprobar mezcla";
		}

		bool TryPourHeldChemical(const InteractionContext& context)
		{
			int bottleIndex = -1, glasswareIndex = -1, chemicalIndex = -1;
			return HeldChemicalAimedAtGlassware(context, bottleIndex, glasswareIndex, chemicalIndex) &&
				context.chemicalPuzzle->verterDesdeFrascoObjeto(bottleIndex);
		}

		bool TryValidateHeldObjectAtGlassware(const InteractionContext& context)
		{
			if (!context.chemicalPuzzle || !context.physicsScene || !context.physicsScene->HasGrab())
				return false;
			if (context.chemicalPuzzle->usaValidacionEnTelevision()) return false;
			const int heldIndex = context.physicsScene->GrabbedObject();
			if (context.chemicalPuzzle->indiceQuimicoDeObjeto(heldIndex) >= 0)
				return false;
			int glasswareIndex = -1;
			if (!HeldObjectAimedAtGlassware(context, glasswareIndex))
				return false;
			context.chemicalPuzzle->validarMezcla();
			return true;
		}
	}

	bool PlayerHasGrab(const InteractionContext& context)
	{
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;

		return physicsScene->HasGrab() ||
			(networkGame.IsClient() && networkGame.DynamicObjectOfPeer(networkGame.LocalPeerId()) != 0);
	}

	InteractionTarget FindInteractionTarget(const InteractionContext& context)
	{
		if (PlayerHasGrab(context))
		{
			int televisionIndex = -1;
			if (HeldMixedVesselAimedAtTelevision(context, televisionIndex))
				return { InteractionAction::ValidateChemical, televisionIndex, nullptr, 0.0f,
					ChemicalValidationPrompt(*context.chemicalPuzzle) };

			int bottleIndex = -1, glasswareIndex = -1, chemicalIndex = -1;
			if (HeldChemicalAimedAtGlassware(context, bottleIndex, glasswareIndex, chemicalIndex))
				return { InteractionAction::PourChemical, glasswareIndex, nullptr, 0.0f,
					ChemicalPourPrompt(*context.chemicalPuzzle, chemicalIndex) };
			if ((!context.chemicalPuzzle || !context.chemicalPuzzle->usaValidacionEnTelevision()) &&
				HeldObjectAimedAtGlassware(context, glasswareIndex) &&
				context.chemicalPuzzle->indiceQuimicoDeObjeto(context.physicsScene->GrabbedObject()) < 0)
				return { InteractionAction::ValidateChemical, glasswareIndex, nullptr, 0.0f,
					ChemicalValidationPrompt(*context.chemicalPuzzle) };
			return {};
		}
		glm::vec3 origen, direccion;
		context.lookRay(origen, direccion);
		const WorldTarget target = FindWorldTarget(context.sceneObjects, *context.physicsScene,
			context.physicsWorld, context.animatedObjects, origen, direccion);
		if (target.kind == WorldTargetKind::SceneObject) {
			const int index = target.objectIndex;
			if (!context.session.IsActive() && context.chemicalPuzzle &&
				!context.chemicalPuzzle->usaValidacionEnTelevision() &&
				index >= 0 && index < static_cast<int>(context.sceneObjects.size()) &&
				context.sceneObjects[static_cast<std::size_t>(index)].id == "obj_Glassware" &&
				context.chemicalPuzzle->esVasoPrincipal(index))
				return { InteractionAction::ValidateChemical, index, nullptr, target.distance,
					ChemicalValidationPrompt(*context.chemicalPuzzle) };
			return {};
		}
		if (target.kind == WorldTargetKind::DynamicObject) {
			const auto& id = context.sceneObjects[target.objectIndex].id;
			if (id == "obj_Glassware" &&
				(!context.chemicalPuzzle || !context.chemicalPuzzle->usaValidacionEnTelevision())) return {};
			const char* prompt = "[E] Coger";
			if (context.chemicalPuzzle && context.chemicalPuzzle->usaValidacionEnTelevision() &&
				context.chemicalPuzzle->esTarjetaVerde(target.objectIndex)) prompt = "[E] Guardar tarjeta";
			else if (game::puzzle::IsKey(id)) prompt = "[E] Recoger llave";
			else if (id.rfind("obj_pieza", 0) == 0)
				prompt = context.slidingPuzzle && context.slidingPuzzle->puedeMoverObjeto(target.objectIndex)
					? "[E] Mover pieza" : "Solo piezas junto al hueco";
			return { InteractionAction::PickUp, target.objectIndex, nullptr, target.distance, prompt };
		}
		if (target.kind != WorldTargetKind::AnimatedObject || target.animatedObject == nullptr) return {};

		const InteractionAction accion =
			(target.animatedObject->estado == glb::DoorState::Closed || target.animatedObject->estado == glb::DoorState::Closing)
			? InteractionAction::Open : InteractionAction::Close;
		if (accion == InteractionAction::Open && UsesDoorLock(context)) {
			const auto access = context.keyInventory->Access(target.animatedObject->id);
			if (access != inventory::DoorAccess::Normal)
				return { InteractionAction::UseLockedDoor, -1, target.animatedObject, target.distance,
					access == inventory::DoorAccess::Locked ? "[E] Puerta cerrada con llave" : "[E] Usar llave",
					RayHitPoint(origen, direccion, target.distance) };
		}
		return { accion, -1, target.animatedObject, target.distance,
			accion == InteractionAction::Open ? "[E] Abrir" : "[E] Cerrar",
			RayHitPoint(origen, direccion, target.distance) };
	}

	void UpdateInteractionTarget(const InteractionContext& context, bool allowed)
	{
		context.currentTarget = {};
		if (!allowed || !context.fpsInputActive() || context.editorActive() ||
			context.debugPanelsVisible || context.xrSessionRunning()) return;
		context.currentTarget = FindInteractionTarget(context);
	}

	bool CollectSlidingPuzzleKey(const InteractionContext& context, int index)
	{
		if (context.session.IsOnline() || !context.slidingPuzzle || index < 0 ||
			index >= static_cast<int>(context.sceneObjects.size()) || index != context.slidingPuzzle->keyObjectIndex())
			return false;
		glm::vec3 position = context.sceneObjects[index].position;
		if (context.keyInventory) context.physicsScene->DynamicObjectPosition(index, position);
		if (!context.slidingPuzzle->recogerLlave(index)) return false;
		if (context.keyInventory) context.keyInventory->CollectKey(position);
		if (context.onConfirmedTutorialEvent) context.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleKey);
		return true;
	}

	// Accion "interactuar" (tecla E). Prioridad:
	//   1) Si se mira un objeto agarrable (dinamico) al alcance, se agarra.
	//   2) Si no, se intenta con la puerta que se tiene delante.
	void Interact(const InteractionContext& context)
	{
		auto& sceneObjects = context.sceneObjects;
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;
		auto& networkDoors = context.networkDoors;

		const InteractionTarget objetivo = context.currentTarget;
		// Objeto compartido de prueba (solo con red): si se apunta a el, pedirlo/soltarlo tiene prioridad.
		if (networkGame.IsActive())
		{
			glm::vec3 origenRed, direccionRed;
			context.lookRay(origenRed, direccionRed);
			if (networkGame.ToggleAnimatedObject(origenRed, direccionRed, context.clockSeconds())) return;
		}
		if (objetivo.accion == InteractionAction::PourChemical) {
			TryPourHeldChemical(context);
			return;
		}
		if (objetivo.accion == InteractionAction::ValidateChemical) {
			if (context.chemicalPuzzle) context.chemicalPuzzle->validarMezcla();
			return;
		}

		if (objetivo.indiceDinamico >= 0 && objetivo.indiceDinamico < static_cast<int>(sceneObjects.size())) {
			const std::string& id = sceneObjects[objetivo.indiceDinamico].id;
			if (context.chemicalPuzzle && context.chemicalPuzzle->usaValidacionEnTelevision() &&
				context.chemicalPuzzle->esTarjetaVerde(objetivo.indiceDinamico)) {
				if (!networkGame.IsActive() &&
					context.chemicalPuzzle->recogerTarjetaVerde(objetivo.indiceDinamico) &&
					context.onConfirmedTutorialEvent)
					context.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleKey);
				return;
			}
			if (game::puzzle::IsKey(id)) {
				CollectSlidingPuzzleKey(context, objetivo.indiceDinamico);
				return;
			}
			if (id.rfind("obj_pieza", 0) == 0) {
				if (context.slidingPuzzle && context.slidingPuzzle->intentarMoverObjeto(objetivo.indiceDinamico, !networkGame.IsActive()) && context.onConfirmedTutorialEvent)
					context.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleMove);
				return;
			}
		}

		if (objetivo.accion == InteractionAction::PickUp)
		{
			if (objetivo.indiceDinamico < 0 || objetivo.indiceDinamico >= static_cast<int>(sceneObjects.size())) return;
			glm::vec3 origen, direccion;
			context.lookRay(origen, direccion);
			const uint32_t id = netgame::HashId(sceneObjects[objetivo.indiceDinamico].id);
			bool agarrado = false;
			if (networkGame.IsActive() && networkGame.IsClient())
			{
				const bool encolada = networkGame.RequestDynamicGrab(id, origen, direccion);
				context.traceGrab("request", id, networkGame.LocalPeerId(), networkGame.DynamicOwner(id),
					origen, direccion, encolada ? "client-kinematic-request-queued" : "client-request-queue-failed");
			}
			else if (networkGame.IsActive() && networkGame.IsHosting())
			{
				const net::PeerId propietario = networkGame.DynamicOwner(id);
				if (propietario == netgame::kSinDueno &&
					physicsScene->HoldDynamicObject(objetivo.indiceDinamico, origen, direccion))
				{
					agarrado = true;
					networkGame.SetDynamicOwner(id, net::kHostPeerId);
				}
				else context.traceGrab("reject", id, networkGame.LocalPeerId(), propietario, origen, direccion,
					propietario == netgame::kSinDueno ? "host-local-physics-rejected-grab" : "host-local-object-owned-by-peer");
			}
			else
			{
				agarrado = physicsScene->HoldDynamicObject(objetivo.indiceDinamico, origen, direccion);
				if (!agarrado) context.traceGrab("reject", id, net::kUnassignedPeerId, netgame::kSinDueno,
					origen, direccion, "offline-local-physics-rejected-grab");
			}
			if (agarrado && sceneObjects[objetivo.indiceDinamico].id == "hiriti")
				context.onHiritiGrabbed();
			if (agarrado)
			{
				if (context.onConfirmedTutorialEvent) context.onConfirmedTutorialEvent(game::tutorial::Event::Grab);
				glm::vec3 position(0.0f);
				physicsScene->DynamicObjectPosition(objetivo.indiceDinamico, position);
				const net::PeerId peer = networkGame.IsActive() ? networkGame.LocalPeerId() : net::kUnassignedPeerId;
				context.traceGrab("local-grab", id, peer, peer, position,
					physics::PhysicsScene::GrabDestination(origen, direccion),
					networkGame.IsHosting() ? "authoritative-host-dynamic" : "offline-dynamic");
			}
		}
		else if ((objetivo.accion == InteractionAction::Open || objetivo.accion == InteractionAction::Close ||
			objetivo.accion == InteractionAction::UseLockedDoor) &&
			objetivo.objetoAnimado != nullptr)
		{
			// Cliente: la puerta la decide el host (se envia la solicitud y se espera su estado).
			size_t indicePuerta = 0;
			if (networkDoors && networkDoors->IndexOf(objetivo.objetoAnimado, indicePuerta) && networkGame.InterceptDoor(indicePuerta)) return;
			auto& door = *objetivo.objetoAnimado;
			if (!glb::ActiveAnimation(door)) return;
			const bool opening = door.estado == glb::DoorState::Closed || door.estado == glb::DoorState::Closing;
			if (opening && UsesDoorLock(context)) {
				const auto access = context.keyInventory->TryOpen(door.id, glb::InteractionPoint(door));
				if (access != inventory::DoorAccess::Normal && context.onDoorHitPoint)
					context.onDoorHitPoint(objetivo.impacto ? *objetivo.impacto : glb::InteractionPoint(door));
				if (access != inventory::DoorAccess::Normal && context.onDoorLockFeedback)
					context.onDoorLockFeedback(access == inventory::DoorAccess::Locked ?
						inventory::EventType::DoorDenied : inventory::EventType::DoorUnlocked);
				if (access == inventory::DoorAccess::Locked) return;
			}
			glb::ToggleDoor(door);
			if (opening && context.onConfirmedTutorialEvent)
				context.onConfirmedTutorialEvent(game::tutorial::Event::OpenDoor);
		}
	}

	void HandleInteractInput(const InteractionContext& context)
	{
		if (!PlayerHasGrab(context) || context.currentTarget.accion == InteractionAction::ValidateChemical) {
			Interact(context);
			return;
		}
		StartThrowCharge(context);
	}

	bool HandleChemicalInteractInput(const InteractionContext& context)
	{
		const InteractionAction action = context.currentTarget.accion;
		if (action != InteractionAction::PourChemical && action != InteractionAction::ValidateChemical)
			return false;
		CancelThrowCharge(context);
		Interact(context);
		return true;
	}

	// Cada fotograma de juego: la "mano" sigue a la mirada. Solo si se puede jugar (sin pausa, sin
	// paneles F1 y con foco); si no, el objeto se queda donde estaba.
	void UpdatePlayerGrab(const InteractionContext& context, bool canPlay)
	{
		if (!canPlay) return;
		glm::vec3 origen, direccion;
		context.lookRay(origen, direccion);
		context.physicsScene->UpdateGrab(origen, direccion);
	}

	void StartThrowCharge(const InteractionContext& context)
	{
		if (!PlayerHasGrab(context)) return;
		if (TryPourHeldChemical(context)) return;
		if (TryValidateHeldObjectAtGlassware(context)) return;
		context.throwChargeActive = true;
		context.throwChargeSeconds = 0.0f;
	}

	void CancelThrowCharge(const InteractionContext& context)
	{
		context.throwChargeActive = false;
		context.throwChargeSeconds = 0.0f;
	}

	void ThrowChargedObject(const InteractionContext& context)
	{
		auto& sceneObjects = context.sceneObjects;
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;

		if (!context.throwChargeActive) return;
		const float carga = ThrowChargeFraction(context.throwChargeSeconds);
		CancelThrowCharge(context);
		if (!PlayerHasGrab(context)) return;

		glm::vec3 origen, direccion;
		context.lookRay(origen, direccion);
		const float rapidez = ThrowSpeed(carga);
		const glm::vec3 speed = glm::normalize(direccion) * rapidez;
		if (networkGame.IsActive() && networkGame.IsClient())
		{
			const uint32_t id = networkGame.DynamicObjectOfPeer(networkGame.LocalPeerId());
			const auto it = std::find_if(sceneObjects.begin(), sceneObjects.end(), [id](const SceneObject& objeto)
				{ return id != 0 && netgame::HashId(objeto.id) == id; });
			if (id != 0)
			{
				const bool encolada = networkGame.RequestDynamicRelease(id, speed);
				context.traceGrab(encolada ? "release-request" : "release-rejected", id, networkGame.LocalPeerId(),
					networkGame.DynamicOwner(id), glm::vec3(0.0f), speed,
					encolada ? "client-release-request-queued" : "client-release-request-queue-failed");
				if (encolada && it != sceneObjects.end() && it->id == "hiriti")
					context.onHiritiThrown(carga);
			}
		}
		else if (physicsScene->HasGrab())
		{
			const int indice = physicsScene->GrabbedObject();
			const uint32_t id = indice >= 0 && indice < static_cast<int>(sceneObjects.size())
				? netgame::HashId(sceneObjects[indice].id) : 0;
			if (physicsScene->ThrowGrab(speed))
			{
				if (context.onConfirmedTutorialEvent) context.onConfirmedTutorialEvent(game::tutorial::Event::Throw);
				if (networkGame.IsActive() && networkGame.IsHosting() && id != 0)
					networkGame.SetDynamicOwner(id, netgame::kSinDueno);
				if (indice >= 0 && indice < static_cast<int>(sceneObjects.size()) && sceneObjects[indice].id == "hiriti")
					context.onHiritiThrown(carga);
				glm::vec3 position(0.0f);
				if (indice >= 0) physicsScene->DynamicObjectPosition(indice, position);
				context.traceGrab("released", id, networkGame.IsActive() ? networkGame.LocalPeerId() : net::kUnassignedPeerId,
					netgame::kSinDueno, position, speed, "local-launch-applied-throw-velocity");
			}
		}
	}

	void UpdateThrowCharge(const InteractionContext& context, float delta,
		const std::function<bool()>& throwButtonHeld)
	{
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;

		if (!context.throwChargeActive) return;
		const uint32_t objetoPropio = networkGame.IsActive() && networkGame.IsClient()
			? networkGame.DynamicObjectOfPeer(networkGame.LocalPeerId()) : 0;
		if (!context.fpsInputActive() || !netgame::CanChargeThrow(physicsScene->HasGrab(),
			networkGame.IsClient() ? net::Role::Client : net::Role::Offline, objetoPropio))
		{
			CancelThrowCharge(context);
			return;
		}
		if (throwButtonHeld())
			context.throwChargeSeconds = AdvanceThrowCharge(context.throwChargeSeconds, delta);
	}
}
