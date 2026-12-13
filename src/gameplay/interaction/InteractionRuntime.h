#pragma once

// Interaccion del jugador local: objetivo mirado, accion "interactuar", seguimiento del agarre y
// carga/lanzamiento. src/app es el dueno de todo el estado y lo presta mediante este contexto;
// aqui no se puede incluir las cabeceras de estado de la aplicacion.
// La API publica va en ingles; src/app enlaza cada miembro con su global en interactionBindings().
#include "src/animation/GlbAnimatedObjects.h"
#include "src/gameplay/interaction/ThrowCharge.h"
#include "src/gameplay/interaction/Tutorial.h"
#include "src/gameplay/inventory/KeyInventory.h"
#include "src/gameplay/slidingPuzzle/slidingPuzzleObj.h"
#include "src/gameplay/chemicalPuzzle/chemicalPuzzleObj.h"
#include "src/networking/replication/NetAdapters.h"
#include "src/networking/replication/NetGame.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/scene/SceneLoader.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

namespace game::interaction
{
	// El valor numerico aparece en los registros de diagnostico de agarre: no reordenar.
	enum class InteractionAction { None, PickUp, Open, Close, PourChemical, ValidateChemical, UseLockedDoor };

	struct InteractionTarget
	{
		InteractionAction accion = InteractionAction::None;
		int indiceDinamico = -1;
		glb::AnimatedObject* objetoAnimado = nullptr;
		float distancia = std::numeric_limits<float>::infinity();
		std::string texto;
		// Door only: where the ray that identified the leaf hit it, taken from that same query. Later gaze changes
		// (the player turns before pressing E) cannot move it.
		std::optional<glm::vec3> impacto;
	};

	struct InteractionContext
	{
		// Estado prestado
		const std::vector<SceneObject>& sceneObjects;
		// Slid2ing
		SlidingPuzzleObj* slidingPuzzle = nullptr;
		ChemicalPuzzleObj* chemicalPuzzle = nullptr;
		// Referencias al unique_ptr: la carga de habitacion sustituye la escena fisica y las puertas.
		std::unique_ptr<physics::PhysicsScene>& physicsScene;
		const physics::PhysicsWorld& physicsWorld;
		netgame::NetworkGame& session;
		glb::AnimatedScene& animatedObjects;
		std::unique_ptr<netgame::GlbDoors>& networkDoors;
		InteractionTarget& currentTarget;
		bool& throwChargeActive;
		float& throwChargeSeconds;
		const bool& debugPanelsVisible;

		// Servicios que siguen en src/app (estado de entrada, camara, reloj, diagnostico y Hirity)
		std::function<bool()> fpsInputActive;
		std::function<bool()> editorActive;
		std::function<bool()> xrSessionRunning;
		std::function<void(glm::vec3& origin, glm::vec3& direction)> lookRay;
		std::function<double()> clockSeconds;
		std::function<void(const char* event, uint32_t id, net::PeerId peer, net::PeerId owner,
			const glm::vec3& position, const glm::vec3& point, const char* detail)> traceGrab;
		std::function<void()> onHiritiGrabbed;
		std::function<void(float charge)> onHiritiThrown;
		std::function<void(game::tutorial::Event)> onConfirmedTutorialEvent;
		// Only the desktop application supplies the local inventory.
		game::inventory::KeyInventory* keyInventory = nullptr;
		std::function<void(game::inventory::EventType)> onDoorLockFeedback = {};
		// World point where the gaze ray hit the door, reported right before onDoorLockFeedback so the label can
		// be anchored to the leaf the player is looking at (always in front of the camera).
		std::function<void(const glm::vec3&)> onDoorHitPoint = {};
	};

	bool PlayerHasGrab(const InteractionContext& context);
	InteractionTarget FindInteractionTarget(const InteractionContext& context);
	void UpdateInteractionTarget(const InteractionContext& context, bool allowed);
	bool CollectSlidingPuzzleKey(const InteractionContext& context, int index);
	// Quien la llame debe comprobar antes la pausa, el foco y el teclado de ImGui.
	void Interact(const InteractionContext& context);
	void HandleInteractInput(const InteractionContext& context);
	bool HandleChemicalInteractInput(const InteractionContext& context);
	void UpdatePlayerGrab(const InteractionContext& context, bool canPlay);
	void StartThrowCharge(const InteractionContext& context);
	void CancelThrowCharge(const InteractionContext& context);
	void ThrowChargedObject(const InteractionContext& context);
	// throwButtonHeld solo se consulta si la carga sigue siendo valida.
	void UpdateThrowCharge(const InteractionContext& context, float delta,
		const std::function<bool()>& throwButtonHeld);
}
