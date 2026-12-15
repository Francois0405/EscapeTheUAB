#pragma once

// Interaccion del jugador local: objetivo mirado, accion "interactuar", seguimiento del agarre y
// carga/lanzamiento. src/app es el dueno de todo el estado y lo presta mediante este contexto;
// aqui no se puede incluir las cabeceras de estado de la aplicacion.
// La API publica va en ingles; src/app enlaza cada miembro con su global en interactionBindings().
#include "src/animation/GlbAnimatedObjects.h"
#include "src/gameplay/interaction/ThrowCharge.h"
#include "src/gameplay/interaction/Tutorial.h"
#include "src/gameplay/broomPuzzle/BroomPuzzleObj.h"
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
	enum class InteractionAction { None, PickUp, Open, Close, PourChemical, ValidateChemical, DropBroom, EnterCode, UseLockedDoor, ReadNote, UseWaterAtServers };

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
		// Puzzle 3 (escoba y mancha). Va al final para no alterar los inicializadores posicionales existentes.
		BroomPuzzleObj* broomPuzzle = nullptr;
		// Abre el teclado numerico del dispositivo del puzle 3 (la app lo dibuja y bloquea el juego).
		std::function<void()> onOpenCodeEntry;
		// Only the desktop application supplies the local inventory.
		game::inventory::KeyInventory* keyInventory = nullptr;
		std::function<void(game::inventory::EventType)> onDoorLockFeedback = {};
		// World point where the gaze ray hit the door, reported right before onDoorLockFeedback so the label can
		// be anchored to the leaf the player is looking at (always in front of the camera).
		std::function<void(const glm::vec3&)> onDoorHitPoint = {};
		// Local pickup cue for the chemical puzzle: false = bottle, true = glassware.
		std::function<void(bool glassware)> onChemicalPuzzlePickup = {};
		// A paper of the last escapee was read (index into game::story::kNotes). Local to this player.
		std::function<void(int note)> onReadNote = {};
		// A validated gameplay escape was activated from a scene interaction.
		std::function<void()> onValidatedEscape = {};
	};

	bool PlayerHasGrab(const InteractionContext& context);
	// Resolves the locally held object or the host-assigned object on a client. Returns -1 for invalid/ambiguous IDs.
	int ResolveHeldObjectIndex(const std::vector<SceneObject>& objects, int localIndex, uint32_t remoteOwnedObjectId);
	InteractionTarget FindInteractionTarget(const InteractionContext& context);
	void UpdateInteractionTarget(const InteractionContext& context, bool allowed);
	bool CollectSlidingPuzzleKey(const InteractionContext& context, int index);
	// Quien la llame debe comprobar antes la pausa, el foco y el teclado de ImGui.
	void Interact(const InteractionContext& context);
	// The host checks a client's real ownership, pose and unobstructed ray before accepting escape.
	// V7.5 (host o partida local): si alguien tiene en la mano el vaso de la caja abierta, se guarda como objeto de
	// mision (cuerpo oculto, mano libre). Devuelve true el fotograma en que se guarda.
	bool UpdateWaterStorage(const InteractionContext& context);
	bool ValidateRemoteWaterEscape(const InteractionContext& context,
		const netgame::NetworkGame::WaterEscapeRequest& request);
	void HandleInteractInput(const InteractionContext& context);
	bool HandleChemicalInteractInput(const InteractionContext& context);
	void UpdatePlayerGrab(const InteractionContext& context, bool canPlay);
	// Applies host-authoritative sliding-puzzle snapshots/requests after the network pump.
	void UpdateSlidingPuzzleNetwork(const InteractionContext& context);
	// Gamepad Square: interact/pick up, or drop a held object without throwing it (R2 charges a throw).
	void HandleGamepadInteractInput(const InteractionContext& context);
	// Con la escoba en la mano, pasarla sobre la mancha la va aclarando. Devuelve true el fotograma en que
	// la mancha queda limpia.
	bool UpdateBroomCleaning(const InteractionContext& context, float delta);

	// Que parte del puzle 3 corre en cada rol. Offline y host avanzan el gameplay; solo el host toca la red;
	// el cliente aplica snapshots y nunca avanza el progreso por su cuenta.
	struct BroomUpdateInputs
	{
		bool online = false, host = false, client = false;
		bool localInputActive = false;   // el jugador local puede actuar (sin menu, con foco y tracking)
		bool sharedRunActive = false;    // el host sigue simulando una sesion activa aunque su menu este abierto
		bool gameplayReady = false, runFinished = false;
		float delta = 0.0f;              // delta de reloj de la partida
	};
	struct BroomUpdatePlan
	{
		bool applyReplicatedState = false;
		bool updateGameplay = false;
		bool processNetwork = false;     // solicitudes de codigo, propietario remoto y publicacion de estado
		bool localInputActive = false;
		float cleanDelta = 0.0f;
	};
	BroomUpdatePlan PlanBroomUpdate(const BroomUpdateInputs& in);
	void StartThrowCharge(const InteractionContext& context);
	void CancelThrowCharge(const InteractionContext& context);
	void ThrowChargedObject(const InteractionContext& context);
	// throwButtonHeld solo se consulta si la carga sigue siendo valida.
	void UpdateThrowCharge(const InteractionContext& context, float delta,
		const std::function<bool()>& throwButtonHeld);
}
