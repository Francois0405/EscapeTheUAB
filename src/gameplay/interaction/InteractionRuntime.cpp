#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/gameplay/story/Notes.h"
#include "src/gameplay/interaction/InteractionQueries.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <string_view>

namespace game::interaction
{
	namespace
	{
		bool SlidingPieceNumber(std::string_view id, uint8_t& piece)
		{
			constexpr std::string_view prefix = "obj_pieza";
			if (!id.starts_with(prefix) || id.size() <= prefix.size() || id.size() > prefix.size() + 2) return false;
			unsigned value = 0;
			const auto result = std::from_chars(id.data() + prefix.size(), id.data() + id.size(), value);
			if (result.ec != std::errc{} || result.ptr != id.data() + id.size() || value < 1 || value > 15) return false;
			piece = static_cast<uint8_t>(value);
			return true;
		}

		netgame::SlidingPuzzleState NetworkPuzzleState(const SlidingPuzzleObj::State& source)
		{
			netgame::SlidingPuzzleState result;
			result.tiles = source.tiles;
			result.flags = source.flags;
			return result;
		}

		SlidingPuzzleObj::State LocalPuzzleState(const netgame::SlidingPuzzleState& source)
		{
			SlidingPuzzleObj::State result;
			result.tiles = source.tiles;
			result.flags = source.flags;
			return result;
		}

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
			return context.keyInventory != nullptr;
		}

		InteractionTarget DoorInteractionTarget(const InteractionContext& context, const WorldTarget& target,
			const glm::vec3& origin, const glm::vec3& direction)
		{
			if (target.kind != WorldTargetKind::AnimatedObject || target.animatedObject == nullptr) return {};
			glb::AnimatedObject& door = *target.animatedObject;
			const InteractionAction action =
				(door.estado == glb::DoorState::Closed || door.estado == glb::DoorState::Closing)
				? InteractionAction::Open : InteractionAction::Close;
			const auto hitPoint = RayHitPoint(origin, direction, target.distance);
			if (action == InteractionAction::Open && UsesDoorLock(context)) {
				const auto access = context.keyInventory->Access(door.id);
				if (access != inventory::DoorAccess::Normal)
					return { InteractionAction::UseLockedDoor, -1, &door, target.distance,
						access != inventory::DoorAccess::Locked ? "[E] Usar llave" :
							door.id == inventory::kKeycardDoorId ? "[E] Puerta cerrada: falta la tarjeta verde" :
							"[E] Puerta cerrada con llave",
						hitPoint };
			}
			return { action, -1, &door, target.distance,
				action == InteractionAction::Open ? "[E] Abrir" : "[E] Cerrar", hitPoint };
		}

		int HeldObjectIndex(const InteractionContext& context)
		{
			const int localIndex = context.physicsScene && context.physicsScene->HasGrab()
				? context.physicsScene->GrabbedObject() : -1;
			const uint32_t ownedId = context.session.IsClient()
				? context.session.DynamicObjectOfPeer(context.session.LocalPeerId()) : 0;
			return ResolveHeldObjectIndex(context.sceneObjects, localIndex, ownedId);
		}

		bool HeldObjectAimedAtGlassware(const InteractionContext& context, int heldIndex, int& glasswareIndex)
		{
			if (!context.chemicalPuzzle || !context.physicsScene || heldIndex < 0) return false;

			glm::vec3 origin, direction;
			context.lookRay(origin, direction);
			const physics::IdCuerpo body = context.physicsWorld.BodyAtRayEnd(origin, direction,
				std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION),
				nullptr, context.physicsScene->BodyOfObject(heldIndex));
			glasswareIndex = context.physicsScene->IndexObjectOfBody(body);
			return context.chemicalPuzzle->esVasoPrincipal(glasswareIndex);
		}

		bool HeldChemicalAimedAtGlassware(const InteractionContext& context,
			int& bottleIndex, int& glasswareIndex, int& chemicalIndex)
		{
			if (!context.chemicalPuzzle) return false;
			bottleIndex = HeldObjectIndex(context);
			if (bottleIndex < 0) return false;
			chemicalIndex = context.chemicalPuzzle->indiceQuimicoDeObjeto(bottleIndex);
			return chemicalIndex >= 0 && HeldObjectAimedAtGlassware(context, bottleIndex, glasswareIndex);
		}

		bool HeldMixedVesselAimedAtTelevision(const InteractionContext& context, int& televisionIndex)
		{
			if (!context.chemicalPuzzle ||
				!context.chemicalPuzzle->usaValidacionEnTelevision() ||
				!context.physicsScene) return false;

			const int heldIndex = HeldObjectIndex(context);
			if (!context.chemicalPuzzle->esVasoPrincipal(heldIndex)) return false;

			glm::vec3 origin, direction;
			context.lookRay(origin, direction);
			const physics::IdCuerpo body = context.physicsWorld.BodyAtRayEnd(origin, direction,
				std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION),
				nullptr, context.physicsScene->BodyOfObject(heldIndex));
			televisionIndex = context.physicsScene->IndexObjectOfBody(body);
			return context.chemicalPuzzle->esTelevision(televisionIndex);
		}

		bool IsServerRack(std::string_view id)
		{
			return id == "obj_servers" || id.starts_with("obj_servers_");
		}

		bool WaterProgressReady(const InteractionContext& context)
		{
			return context.slidingPuzzle && context.slidingPuzzle->estaResuelto() &&
				context.chemicalPuzzle && context.chemicalPuzzle->tarjetaVerdeRecogida() &&
				context.broomPuzzle && context.broomPuzzle->codigoResuelto();
		}

		// V7.5: el vaso se usa en la mano (como antes) o, ya guardado como objeto de mision, desde la zona de los
		// servidores sin llevarlo en la mano. En ambos casos hace falta un rack valido al alcance y a la vista.
		bool WaterServerHit(const InteractionContext& context, int heldIndex,
			const glm::vec3& origin, const glm::vec3& direction, int& serverIndex)
		{
			if (!context.physicsScene) return false;
			const bool heldWater = heldIndex >= 0 && heldIndex < static_cast<int>(context.sceneObjects.size()) &&
				context.sceneObjects[static_cast<std::size_t>(heldIndex)].id == "obj_water";
			const bool storedWater = heldIndex < 0 && context.broomPuzzle && context.broomPuzzle->vasoGuardado();
			if (!heldWater && !storedWater) return false;
			const physics::IdCuerpo body = context.physicsWorld.BodyAtRayEnd(origin, direction,
				std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION),
				nullptr, heldWater ? context.physicsScene->BodyOfObject(heldIndex) : physics::CuerpoInvalido);
			serverIndex = context.physicsScene->IndexObjectOfBody(body);
			return serverIndex >= 0 && serverIndex < static_cast<int>(context.sceneObjects.size()) &&
				IsServerRack(context.sceneObjects[static_cast<std::size_t>(serverIndex)].id);
		}

		bool HeldWaterAimedAtServers(const InteractionContext& context, int& serverIndex)
		{
			if (!context.onValidatedEscape || !WaterProgressReady(context)) return false;
			const int heldIndex = HeldObjectIndex(context);
			glm::vec3 origin, direction;
			context.lookRay(origin, direction);
			return WaterServerHit(context, heldIndex, origin, direction, serverIndex);
		}

		std::string ChemicalPourPrompt(const ChemicalPuzzleObj& puzzle, int chemicalIndex)
		{
			const auto& amounts = puzzle.puzzle().getActuales();
			std::string mix;
			for (int i = 0; i < ChemicalPuzzle::NUM_QUIMICOS; ++i) {
				const int doses = amounts[static_cast<std::size_t>(i)];
				if (doses <= 0) continue;
				mix += (mix.empty() ? " " : ", ") + std::string(ChemicalPuzzle::kNombres[i]) + " " + std::to_string(doses);
			}
			// Before the first dose, say where the recipe comes from and how it is checked.
			return std::string("[E] Verter ") + ChemicalPuzzle::kNombres[chemicalIndex] + " | Mezcla:" + (mix.empty()
				? std::string(" vacía") + (puzzle.usaValidacionEnTelevision() ? " (Comprueba la mezcla en el escáner)" : "")
				: mix);
		}

		std::string ChemicalValidationPrompt(const ChemicalPuzzleObj& puzzle)
		{
			switch (puzzle.resultadoValidacion()) {
			case ChemicalPuzzleObj::ResultadoValidacion::Correcto:
				return "Solución correcta";
			case ChemicalPuzzleObj::ResultadoValidacion::Incorrecto:
				return "Solución incorrecta. Mezcla reiniciada.";
			case ChemicalPuzzleObj::ResultadoValidacion::Ninguno:
				return "[E] Comprobar mezcla";
			}
			return "[E] Comprobar mezcla";
		}

		bool HeldBroom(const InteractionContext& context)
		{
			if (!context.broomPuzzle) return false;
			if (context.session.IsClient())
				return context.session.DynamicObjectOfPeer(context.session.LocalPeerId()) == netgame::HashId("obj_escoba");
			return context.broomPuzzle->escobaSujeta();
		}

		// Notes are flat papers without a collider: aim near their centre, with nothing solid in between.
		int AimedNote(const InteractionContext& context, const glm::vec3& origin, const glm::vec3& direction, float& distance)
		{
			if (!context.onReadNote) return -1;
			for (const auto& object : context.sceneObjects) {
				const int note = game::story::NoteIndex(object.id);
				if (note < 0) continue;
				const glm::vec3 to = object.position - origin;
				const float length = glm::length(to), along = glm::dot(to, glm::normalize(direction));
				if (length < 0.2f || length > 2.2f || along <= 0.0f ||
					glm::length(to - glm::normalize(direction) * along) > 0.22f) continue;
				float hit = 0.0f;
				if (context.physicsWorld.BodyAtRayEnd(origin, to / length, length - 0.18f, &hit) != physics::CuerpoInvalido) continue;
				distance = length;
				return note;
			}
			return -1;
		}

		bool TryPourHeldChemical(const InteractionContext& context)
		{
			int bottleIndex = -1, glasswareIndex = -1, chemicalIndex = -1;
			if (!HeldChemicalAimedAtGlassware(context, bottleIndex, glasswareIndex, chemicalIndex)) return false;
			if (context.session.IsClient())
				return context.session.RequestChemicalPuzzleAction(1, static_cast<uint8_t>(chemicalIndex));
			return context.chemicalPuzzle->verterDesdeFrascoObjeto(bottleIndex);
		}

		bool TryValidateHeldObjectAtGlassware(const InteractionContext& context)
		{
			if (!context.chemicalPuzzle || !context.physicsScene)
				return false;
			if (context.chemicalPuzzle->usaValidacionEnTelevision()) return false;
			const int heldIndex = HeldObjectIndex(context);
			if (heldIndex < 0) return false;
			if (context.chemicalPuzzle->indiceQuimicoDeObjeto(heldIndex) >= 0)
				return false;
			int glasswareIndex = -1;
			if (!HeldObjectAimedAtGlassware(context, heldIndex, glasswareIndex))
				return false;
			if (context.session.IsClient())
				return context.session.RequestChemicalPuzzleAction(2);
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

	int ResolveHeldObjectIndex(const std::vector<SceneObject>& objects, int localIndex, uint32_t remoteOwnedObjectId)
	{
		if (localIndex >= 0)
			return localIndex < static_cast<int>(objects.size()) ? localIndex : -1;
		if (remoteOwnedObjectId == 0) return -1;
		int result = -1;
		for (std::size_t i = 0; i < objects.size(); ++i)
		{
			if (netgame::HashId(objects[i].id) != remoteOwnedObjectId) continue;
			if (result >= 0) return -1;
			result = static_cast<int>(i);
		}
		return result;
	}

	bool ValidateRemoteWaterEscape(const InteractionContext& context,
		const netgame::NetworkGame::WaterEscapeRequest& request)
	{
		if (!context.session.IsHosting() || !context.onValidatedEscape || !context.physicsScene ||
			!context.slidingPuzzle || !context.chemicalPuzzle || !context.broomPuzzle ||
			!WaterProgressReady(context) || request.peer == net::kUnassignedPeerId) return false;
		// Con el vaso en la mano del peer, o guardado como objeto de mision (equipo): el host decide.
		const bool heldByPeer = context.session.DynamicOwner(netgame::HashId("obj_water")) == request.peer;
		if (!heldByPeer && !context.broomPuzzle->vasoGuardado()) return false;
		net::PoseEntry pose;
		const int heldIndex = heldByPeer ? ResolveHeldObjectIndex(context.sceneObjects, -1, netgame::HashId("obj_water")) : -1;
		if (heldByPeer && heldIndex < 0) return false;
		if (!context.session.PoseOfPeer(request.peer, pose)) return false;
		const glm::vec3 head = netgame::PositionOfPose(pose.head);
		const glm::vec3 headToHand = request.origin - head;
		const float handDistance = glm::length(headToHand);
		if (!std::isfinite(handDistance) || handDistance > 1.25f) return false;
		if (handDistance > 0.05f && context.physicsWorld.BodyAtRayEnd(head,
			headToHand / handDistance, handDistance, nullptr,
			heldIndex >= 0 ? context.physicsScene->BodyOfObject(heldIndex) : physics::CuerpoInvalido) != physics::CuerpoInvalido) return false;
		int serverIndex = -1;
		if (!WaterServerHit(context, heldIndex, request.origin, request.direction, serverIndex)) return false;
		context.onValidatedEscape();
		return true;
	}

	InteractionTarget FindInteractionTarget(const InteractionContext& context)
	{
		if (PlayerHasGrab(context))
		{
			if (HeldBroom(context)) {
				// Con la escoba en la mano se puede introducir el codigo sin soltarla.
				if (context.broomPuzzle->cajaFuerteAbierta()) {
					glm::vec3 rayOrigin, rayDirection;
					context.lookRay(rayOrigin, rayDirection);
					const WorldTarget aimed = FindWorldTarget(context.sceneObjects, *context.physicsScene,
						context.physicsWorld, context.animatedObjects, rayOrigin, rayDirection);
					if (aimed.kind == WorldTargetKind::SceneObject && context.broomPuzzle->esCajaFuerte(aimed.objectIndex))
						return { InteractionAction::EnterCode, aimed.objectIndex, nullptr, aimed.distance,
							"[E] Introducir codigo" };
				}
				return { InteractionAction::DropBroom, context.broomPuzzle->broomObjectIndex(), nullptr, 0.0f,
					"[E] Soltar escoba" };
			}
			const int heldIndex = HeldObjectIndex(context);
			if (heldIndex >= 0 && heldIndex < static_cast<int>(context.sceneObjects.size()) &&
				context.sceneObjects[static_cast<std::size_t>(heldIndex)].id == "obj_water") {
				glm::vec3 rayOrigin, rayDirection;
				context.lookRay(rayOrigin, rayDirection);
				const WorldTarget aimed = FindWorldTarget(context.sceneObjects, *context.physicsScene,
					context.physicsWorld, context.animatedObjects, rayOrigin, rayDirection,
					context.physicsScene->BodyOfObject(heldIndex));
				if (aimed.kind == WorldTargetKind::AnimatedObject)
					return DoorInteractionTarget(context, aimed, rayOrigin, rayDirection);
			}
			int televisionIndex = -1;
			if (HeldMixedVesselAimedAtTelevision(context, televisionIndex))
				return { InteractionAction::ValidateChemical, televisionIndex, nullptr, 0.0f,
					ChemicalValidationPrompt(*context.chemicalPuzzle) };

			int serverIndex = -1;
			if (HeldWaterAimedAtServers(context, serverIndex))
				return { InteractionAction::UseWaterAtServers, serverIndex, nullptr, 0.0f,
					"[E] Usar el vaso de agua en los servidores" };

			int bottleIndex = -1, glasswareIndex = -1, chemicalIndex = -1;
			if (HeldChemicalAimedAtGlassware(context, bottleIndex, glasswareIndex, chemicalIndex))
				return { InteractionAction::PourChemical, glasswareIndex, nullptr, 0.0f,
					ChemicalPourPrompt(*context.chemicalPuzzle, chemicalIndex) };
			if (context.chemicalPuzzle && !context.chemicalPuzzle->usaValidacionEnTelevision() &&
				HeldObjectAimedAtGlassware(context, heldIndex, glasswareIndex) &&
				context.chemicalPuzzle->indiceQuimicoDeObjeto(heldIndex) < 0)
				return { InteractionAction::ValidateChemical, glasswareIndex, nullptr, 0.0f,
					ChemicalValidationPrompt(*context.chemicalPuzzle) };
			return {};
		}
		glm::vec3 origen, direccion;
		context.lookRay(origen, direccion);
		const WorldTarget target = FindWorldTarget(context.sceneObjects, *context.physicsScene,
			context.physicsWorld, context.animatedObjects, origen, direccion);
		// V7.5: vaso guardado como objeto de mision -> se recupera y usa apuntando a un rack desde la zona de servidores.
		if (context.broomPuzzle && context.broomPuzzle->vasoGuardado() && context.onValidatedEscape &&
			WaterProgressReady(context)) {
			int storedServer = -1;
			if (WaterServerHit(context, -1, origen, direccion, storedServer))
				return { InteractionAction::UseWaterAtServers, storedServer, nullptr, 0.0f,
					"[E] Sacar el vaso de agua y usarlo en los servidores" };
		}
		float noteDistance = 0.0f;
		const int note = AimedNote(context, origen, direccion, noteDistance);
		if (note >= 0 && !((target.kind == WorldTargetKind::DynamicObject || target.kind == WorldTargetKind::AnimatedObject) &&
			target.distance < noteDistance))
			return { InteractionAction::ReadNote, note, nullptr, noteDistance, "[E] Leer nota" };
		if (target.kind == WorldTargetKind::SceneObject) {
			const int index = target.objectIndex;
			// La caja fuerte solo ofrece interaccion cuando el codigo ya es legible.
			if (context.broomPuzzle && context.broomPuzzle->esCajaFuerte(index) &&
				context.broomPuzzle->cajaFuerteAbierta())
				return { InteractionAction::EnterCode, index, nullptr, target.distance, "[E] Introducir codigo" };
			if (context.chemicalPuzzle &&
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
			if (game::puzzle::IsHiddenPiece(id)) {
				// Nunca se agarra: o se recoge, o ya no esta.
				if (!context.slidingPuzzle || !context.slidingPuzzle->piezaEscondidaPendiente(target.objectIndex)) return {};
				return { InteractionAction::PickUp, target.objectIndex, nullptr, target.distance, "[E] Recoger pieza escondida" };
			}
			std::string prompt = "[E] Coger";
			if (context.chemicalPuzzle && context.chemicalPuzzle->usaValidacionEnTelevision() &&
				context.chemicalPuzzle->esTarjetaVerde(target.objectIndex)) prompt = "[E] Guardar tarjeta";
			else if (game::puzzle::IsKey(id) || game::puzzle::IsBroomKey(id)) prompt = "[E] Recoger llave";
			else if (context.broomPuzzle && context.broomPuzzle->esEscoba(target.objectIndex)) prompt = "[E] Coger escoba";
			else if (id.rfind("obj_pieza", 0) == 0) {
				if (context.slidingPuzzle && !context.slidingPuzzle->todasLasPiezasEncontradas())
					prompt = "Encuentra las piezas escondidas (" + std::to_string(context.slidingPuzzle->piezasEncontradas()) +
						"/" + std::to_string(context.slidingPuzzle->piezasEscondidas()) + ")";
				else
					prompt = context.slidingPuzzle && context.slidingPuzzle->puedeMoverObjeto(target.objectIndex)
						? "[E] Mover pieza" : "Solo piezas junto al hueco";
			}
			return { InteractionAction::PickUp, target.objectIndex, nullptr, target.distance, prompt };
		}
		if (target.kind != WorldTargetKind::AnimatedObject || target.animatedObject == nullptr) return {};

		return DoorInteractionTarget(context, target, origen, direccion);
	}

	void UpdateInteractionTarget(const InteractionContext& context, bool allowed)
	{
		context.currentTarget = {};
		if (!allowed || !context.fpsInputActive() || context.editorActive() ||
			context.debugPanelsVisible || context.xrSessionRunning()) return;
		context.currentTarget = FindInteractionTarget(context);
	}

	static void ReleaseHeldObject(const InteractionContext& context, float carga, float rapidez, bool countsAsThrow);

	bool CollectSlidingPuzzleKey(const InteractionContext& context, int index)
	{
		if (context.session.IsClient() || !context.slidingPuzzle || index < 0 ||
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
		if (objetivo.accion == InteractionAction::ReadNote) {
			if (context.onReadNote) context.onReadNote(objetivo.indiceDinamico);
			return;
		}
		// Objeto compartido de prueba (solo con red): si se apunta a el, pedirlo/soltarlo tiene prioridad.
		if (networkGame.IsActive())
		{
			glm::vec3 origenRed, direccionRed;
			context.lookRay(origenRed, direccionRed);
			if (networkGame.ToggleAnimatedObject(origenRed, direccionRed, context.clockSeconds())) return;
		}
		if (objetivo.accion == InteractionAction::EnterCode) {
			if (context.onOpenCodeEntry && context.broomPuzzle && context.broomPuzzle->cajaFuerteAbierta())
				context.onOpenCodeEntry();
			return;
		}
		if (objetivo.accion == InteractionAction::PourChemical) {
			TryPourHeldChemical(context);
			return;
		}
		if (objetivo.accion == InteractionAction::ValidateChemical) {
			if (networkGame.IsClient()) networkGame.RequestChemicalPuzzleAction(2);
			else if (context.chemicalPuzzle) context.chemicalPuzzle->validarMezcla();
			return;
		}
		if (objetivo.accion == InteractionAction::UseWaterAtServers) {
			int serverIndex = -1;
			if (HeldWaterAimedAtServers(context, serverIndex) &&
				serverIndex == objetivo.indiceDinamico) {
				CancelThrowCharge(context);
				if (context.session.IsClient()) {
					glm::vec3 origin, direction;
					context.lookRay(origin, direction);
					context.session.RequestWaterEscape(origin, direction);
				} else if (context.onValidatedEscape) context.onValidatedEscape();
			}
			return;
		}
		if (objetivo.accion == InteractionAction::DropBroom) {
			if (!PlayerHasGrab(context)) return;
			ReleaseHeldObject(context, 0.0f, 0.0f, false);
			return;
		}

		if (objetivo.indiceDinamico >= 0 && objetivo.indiceDinamico < static_cast<int>(sceneObjects.size())) {
			const std::string& id = sceneObjects[objetivo.indiceDinamico].id;
			if (context.chemicalPuzzle && context.chemicalPuzzle->usaValidacionEnTelevision() &&
				context.chemicalPuzzle->esTarjetaVerde(objetivo.indiceDinamico)) {
				if (networkGame.IsClient()) {
					networkGame.RequestChemicalPuzzleAction(3);
				} else if (!networkGame.IsActive() &&
					context.chemicalPuzzle->recogerTarjetaVerde(objetivo.indiceDinamico) &&
					context.onConfirmedTutorialEvent)
					context.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleKey);
				return;
			}
			if (game::puzzle::IsBroomKey(id)) {
				if ((!networkGame.IsActive() || networkGame.IsHosting()) && context.broomPuzzle &&
					context.broomPuzzle->recogerLlave(objetivo.indiceDinamico) && context.onConfirmedTutorialEvent)
					context.onConfirmedTutorialEvent(game::tutorial::Event::PuzzleKey);
				return;
			}
			if (game::puzzle::IsKey(id)) {
				if (context.slidingPuzzle && networkGame.IsClient()) {
					networkGame.RequestSlidingPuzzleMove(0);
				} else if (!networkGame.IsActive() || networkGame.IsHosting()) {
					CollectSlidingPuzzleKey(context, objetivo.indiceDinamico);
				}
				return;
			}
			if (game::puzzle::IsHiddenPiece(id)) {
				if (networkGame.IsClient()) {
					networkGame.RequestSlidingPuzzleMove(id == game::puzzle::kHiddenPiece6Id
						? netgame::kSlidingRequestHiddenPiece6 : netgame::kSlidingRequestHiddenPiece14);
				} else if (context.slidingPuzzle) {
					context.slidingPuzzle->recogerPiezaEscondida(objetivo.indiceDinamico);
				}
				return;
			}
			if (id.rfind("obj_pieza", 0) == 0) {
				uint8_t piece = 0;
				if (!SlidingPieceNumber(id, piece)) return;
				if (networkGame.IsClient()) {
					networkGame.RequestSlidingPuzzleMove(piece);
				} else if (context.slidingPuzzle && context.slidingPuzzle->intentarMoverObjeto(objetivo.indiceDinamico) && context.onConfirmedTutorialEvent)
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
			const auto playChemicalPickupCue = [&] {
				if (!context.chemicalPuzzle || !context.onChemicalPuzzlePickup) return;
				if (context.chemicalPuzzle->indiceQuimicoDeObjeto(objetivo.indiceDinamico) >= 0)
					context.onChemicalPuzzlePickup(false);
				else if (context.chemicalPuzzle->esVasoPrincipal(objetivo.indiceDinamico))
					context.onChemicalPuzzlePickup(true);
			};
			if (networkGame.IsActive() && networkGame.IsClient())
			{
				const bool encolada = networkGame.RequestDynamicGrab(id, origen, direccion, context.clockSeconds());
				context.traceGrab("request", id, networkGame.LocalPeerId(), networkGame.DynamicOwner(id),
					origen, direccion, encolada ? "client-kinematic-request-queued" : "client-request-queue-failed");
				// The host grants the grab later; the local cue answers the key press.
				if (encolada && networkGame.DynamicOwner(id) == netgame::kSinDueno) playChemicalPickupCue();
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
				playChemicalPickupCue();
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
			auto& door = *objetivo.objetoAnimado;
			const bool opening = door.estado == glb::DoorState::Closed || door.estado == glb::DoorState::Closing;
			const bool lockApplies = opening && UsesDoorLock(context);
			// Cliente: la puerta la decide el host (se envia la solicitud y se espera su estado). Una puerta que
			// el estado compartido ya da por bloqueada ni se pide: el aviso es local y el host no se entera.
			size_t indicePuerta = 0;
			if (networkGame.IsClient() && networkDoors && networkDoors->IndexOf(objetivo.objetoAnimado, indicePuerta))
			{
				if (lockApplies) {
					const auto access = context.keyInventory->Access(door.id);
					if (access != inventory::DoorAccess::Normal) {
						if (context.onDoorHitPoint)
							context.onDoorHitPoint(objetivo.impacto ? *objetivo.impacto : glb::InteractionPoint(door));
						if (access == inventory::DoorAccess::Locked) context.keyInventory->TryOpen(door.id, glb::InteractionPoint(door));
						if (context.onDoorLockFeedback)
							context.onDoorLockFeedback(access == inventory::DoorAccess::Locked ?
								inventory::DenialFor(door.id) : inventory::EventType::DoorUnlocked);
						if (access == inventory::DoorAccess::Locked) return;
					}
				}
				if (networkGame.InterceptDoor(indicePuerta)) return;
			}
			if (!glb::ActiveAnimation(door)) return;
			if (lockApplies) {
				const auto access = context.keyInventory->TryOpen(door.id, glb::InteractionPoint(door));
				if (access != inventory::DoorAccess::Normal && context.onDoorHitPoint)
					context.onDoorHitPoint(objetivo.impacto ? *objetivo.impacto : glb::InteractionPoint(door));
				if (access != inventory::DoorAccess::Normal && context.onDoorLockFeedback)
					context.onDoorLockFeedback(access == inventory::DoorAccess::Locked ?
						inventory::DenialFor(door.id) : inventory::EventType::DoorUnlocked);
				if (access == inventory::DoorAccess::Locked) return;
			}
			glb::ToggleDoor(door);
			if (opening && context.onConfirmedTutorialEvent)
				context.onConfirmedTutorialEvent(game::tutorial::Event::OpenDoor);
		}
	}

	void HandleInteractInput(const InteractionContext& context)
	{
		const InteractionAction held = context.currentTarget.accion;
		if (!PlayerHasGrab(context) || held == InteractionAction::ValidateChemical ||
			held == InteractionAction::UseWaterAtServers ||
			held == InteractionAction::DropBroom || held == InteractionAction::Open ||
			held == InteractionAction::Close || held == InteractionAction::UseLockedDoor) {
			Interact(context);
			return;
		}
		StartThrowCharge(context);
	}

	bool HandleChemicalInteractInput(const InteractionContext& context)
	{
		const InteractionAction action = context.currentTarget.accion;
		if (action != InteractionAction::PourChemical && action != InteractionAction::ValidateChemical &&
			action != InteractionAction::UseWaterAtServers)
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

	namespace
	{
		// The sliding-puzzle state is the single shared record of "key collected" and "lab door unlocked". The
		// inventory mirrors it every frame on every peer; the peer that owns the rules (host or offline) also
		// writes the unlock back, because the door itself spends the key through the inventory.
		void SyncInventoryWithPuzzle(const InteractionContext& context, bool announce)
		{
			if (!context.keyInventory || !context.slidingPuzzle) return;
			if (!context.session.IsClient() && context.keyInventory->DoorUnlocked() && context.slidingPuzzle->llaveRecogida())
				context.slidingPuzzle->desbloquearPuerta();
			context.keyInventory->SyncShared(context.slidingPuzzle->llaveRecogida(),
				context.slidingPuzzle->puertaDesbloqueada(), announce);
		}
	}

	void UpdateSlidingPuzzleNetwork(const InteractionContext& context)
	{
		if (context.keyInventory)
			context.keyInventory->SyncKeycard(context.chemicalPuzzle && context.chemicalPuzzle->usaValidacionEnTelevision(),
				context.chemicalPuzzle && context.chemicalPuzzle->tarjetaVerdeRecogida());
		if (!context.slidingPuzzle || !context.physicsScene) return;
		auto& session = context.session;
		// The first snapshot after joining is history, not news: no "key collected" message for a late joiner.
		static bool clientPrimed = false;
		if (!session.IsClient()) clientPrimed = false;
		if (session.IsClient()) {
			netgame::SlidingPuzzleState snapshot;
			const bool received = session.TakeSlidingPuzzleState(snapshot);
			if (received) {
				std::string error;
				if (!context.slidingPuzzle->aplicarEstado(LocalPuzzleState(snapshot), &error, false,
					context.slidingPuzzle->replicaSincronizada))
					std::cerr << "Rejected host sliding-puzzle snapshot: " << error << '\n';
				else context.slidingPuzzle->replicaSincronizada = true;
			}
			SyncInventoryWithPuzzle(context, clientPrimed);
			if (received) clientPrimed = true;
			return;
		}
		SyncInventoryWithPuzzle(context, true);
		if (!session.IsHosting()) return;
		// Host: a client's request to open a locked door is checked against the shared inventory and, if the key
		// is held, spends it exactly once (the unlock then travels with the puzzle state).
		if (context.networkDoors && context.keyInventory)
			context.networkDoors->SetOpenGate([keys = context.keyInventory](const glb::AnimatedObject& door) {
				const auto access = keys->Access(door.id);
				if (access == inventory::DoorAccess::Locked) return false;
				if (access == inventory::DoorAccess::Unlockable) keys->TryOpen(door.id, glb::InteractionPoint(door));
				return true;
			});

		std::vector<netgame::NetworkGame::SlidingPuzzleMoveRequest> requests;
		session.TakeSlidingPuzzleMoveRequests(requests);
		for (const auto& request : requests) {
			net::PoseEntry peerPose;
			if (!session.PoseOfPeer(request.peer, peerPose)) continue;
			int objectIndex = -1;
			bool accepted = false;
			if (request.pieceOrKey == 0) {
				objectIndex = context.slidingPuzzle->keyObjectIndex();
				glm::vec3 keyPosition(0.0f);
				if (objectIndex >= 0 && context.slidingPuzzle->llaveDisponible() &&
					context.physicsScene->DynamicObjectPosition(objectIndex, keyPosition) &&
					glm::distance(netgame::PositionOfPose(peerPose.head), keyPosition) <= 2.5f)
					accepted = context.slidingPuzzle->recogerLlave(objectIndex);
			} else if (request.pieceOrKey >= netgame::kSlidingRequestHiddenPiece6) {
				objectIndex = context.slidingPuzzle->indiceCopia(
					request.pieceOrKey == netgame::kSlidingRequestHiddenPiece6 ? 6 : 14);
				glm::vec3 piecePosition(0.0f);
				if (context.slidingPuzzle->piezaEscondidaPendiente(objectIndex) &&
					context.physicsScene->DynamicObjectPosition(objectIndex, piecePosition) &&
					glm::distance(netgame::PositionOfPose(peerPose.head), piecePosition) <= 2.5f)
					accepted = context.slidingPuzzle->recogerPiezaEscondida(objectIndex);
			} else {
				const std::string wanted = "obj_pieza" + std::to_string(request.pieceOrKey);
				for (std::size_t i = 0; i < context.sceneObjects.size(); ++i)
					if (context.sceneObjects[i].id == wanted) { objectIndex = static_cast<int>(i); break; }
				glm::vec3 piecePosition(0.0f);
				if (objectIndex >= 0 && context.slidingPuzzle->puedeMoverObjeto(objectIndex) &&
					context.physicsScene->DynamicObjectPosition(objectIndex, piecePosition) &&
					glm::distance(netgame::PositionOfPose(peerPose.head), piecePosition) <= 2.5f)
					accepted = context.slidingPuzzle->intentarMoverObjeto(objectIndex, true);
			}
			if (!accepted) {
				std::cerr << "Rejected sliding-puzzle request from peer " << request.peer
					<< " piece/key=" << static_cast<int>(request.pieceOrKey) << " objectIndex=" << objectIndex << '\n';
			}
		}
		SyncInventoryWithPuzzle(context, true);
		session.PublishSlidingPuzzleState(NetworkPuzzleState(context.slidingPuzzle->estado()));
	}

	bool UpdateWaterStorage(const InteractionContext& context)
	{
		if (!context.broomPuzzle || context.session.IsClient() || !context.physicsScene) return false;
		if (!context.broomPuzzle->vasoDisponible()) return false;
		const int water = context.broomPuzzle->waterObjectIndex();
		const bool heldLocally = context.physicsScene->HasGrab() && context.physicsScene->GrabbedObject() == water;
		const bool heldRemotely = context.session.IsHosting() &&
			context.session.DynamicOwner(netgame::HashId("obj_water")) != netgame::kSinDueno;
		if (!heldLocally && !heldRemotely) return false;
		if (!context.broomPuzzle->guardarVaso()) return false;
		if (context.session.IsHosting())
			context.session.SetDynamicOwner(netgame::HashId("obj_water"), netgame::kSinDueno);
		return true;
	}

	bool UpdateBroomCleaning(const InteractionContext& context, float delta)
	{
		if (!context.broomPuzzle || context.session.IsClient()) return false;
		// La escoba de un visitante se limpia aunque el host tenga un menu abierto; solo la local depende de su entrada.
		const bool locallyHeld = context.fpsInputActive() && context.broomPuzzle->escobaSujeta();
		const bool remotelyHeld = context.session.IsHosting() &&
			context.session.DynamicOwner(netgame::HashId("obj_escoba")) != netgame::kSinDueno;
		if (!locallyHeld && !remotelyHeld) return false;
		return context.broomPuzzle->barrer(delta, true);
	}

	BroomUpdatePlan PlanBroomUpdate(const BroomUpdateInputs& in)
	{
		BroomUpdatePlan plan;
		if (in.online && in.client) {
			plan.applyReplicatedState = true;
			return plan;
		}
		plan.updateGameplay = true;
		plan.processNetwork = in.online && in.host;
		plan.localInputActive = in.localInputActive;
		const bool simulating = in.gameplayReady && !in.runFinished && std::isfinite(in.delta) && in.delta > 0.0f &&
			(in.localInputActive || (plan.processNetwork && in.sharedRunActive));
		plan.cleanDelta = simulating ? in.delta : 0.0f;
		return plan;
	}

	void StartThrowCharge(const InteractionContext& context)
	{
		if (!PlayerHasGrab(context)) return;
		if (context.currentTarget.accion == InteractionAction::UseWaterAtServers) {
			Interact(context);
			return;
		}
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

	// Shared release path: a charged throw and a plain drop only differ in speed and in the tutorial event.
	static void ReleaseHeldObject(const InteractionContext& context, float carga, float rapidez, bool countsAsThrow)
	{
		auto& sceneObjects = context.sceneObjects;
		auto& physicsScene = context.physicsScene;
		auto& networkGame = context.session;

		glm::vec3 origen, direccion;
		context.lookRay(origen, direccion);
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
				if (countsAsThrow && context.onConfirmedTutorialEvent) context.onConfirmedTutorialEvent(game::tutorial::Event::Throw);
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

	void ThrowChargedObject(const InteractionContext& context)
	{
		if (!context.throwChargeActive) return;
		const float carga = ThrowChargeFraction(context.throwChargeSeconds);
		CancelThrowCharge(context);
		if (!PlayerHasGrab(context)) return;
		ReleaseHeldObject(context, carga, ThrowSpeed(carga), true);
	}

	// Gamepad Square interacts with eligible targets while holding an object; otherwise it drops it.
	void HandleGamepadInteractInput(const InteractionContext& context)
	{
		if (!PlayerHasGrab(context) || context.currentTarget.accion == InteractionAction::ValidateChemical ||
			context.currentTarget.accion == InteractionAction::UseWaterAtServers ||
			context.currentTarget.accion == InteractionAction::Open ||
			context.currentTarget.accion == InteractionAction::Close ||
			context.currentTarget.accion == InteractionAction::UseLockedDoor) {
			Interact(context);
			return;
		}
		if (TryPourHeldChemical(context) || TryValidateHeldObjectAtGlassware(context)) return;
		CancelThrowCharge(context);
		ReleaseHeldObject(context, 0.0f, 0.0f, false);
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
