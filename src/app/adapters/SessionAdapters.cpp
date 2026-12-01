#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/VrState.h"
#include "src/app/adapters/SessionAdapters.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/SceneAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/app/adapters/GrabTrace.h"

// State used only by this file.
namespace
{
	netgame::session::SessionRuntimeState networkSessionState;  // estado propio de src/networking/session
}

// Contexto prestado a src/networking/session: el estado sigue siendo de src/app.

const netgame::session::SessionContext& sessionBindings()
{
	static const netgame::session::SessionContext contexto{
		sceneObjects, physicsScene, physicsWorld, networkGame, animatedObjects, networkDoors, networkSessionState,
		openXrManager, lastVrHead, hasVrHead,
		[] { return glm::vec3(static_cast<float>(opvN.x), static_cast<float>(opvN.y), static_cast<float>(opvN.z)); },
		[] { return glm::vec3(static_cast<float>(n[0] - opvN.x), static_cast<float>(n[1] - opvN.y), static_cast<float>(n[2] - opvN.z)); },
		[] { return physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : feetPositionFromCamera(); },
		[] { return sceneSerializer.IsLoaded() ? sceneSerializer.Ruta().stem().string() : std::string(); },
		[](std::string& error, bool physicsAuthority) { return rebuildPhysicsAfterEditing(error, physicsAuthority); },
		[] { return fpsInputActive(); },
		[](glm::vec3& origen, glm::vec3& direccion) { gazeOriginAndDirection(origen, direccion); },
		[] { return grabTraceEnabled(); },
		[](const char* evento, uint32_t id, net::PeerId peer, net::PeerId propietario,
			const glm::vec3& position, const glm::vec3& punto, const char* detalle)
			{ traceGrab(evento, id, peer, propietario, position, punto, detalle); },
		[]
		{
			hiritiAnimator.DiscoverByInteraction();
			hiritiAnimator.MarkGrabbed();
			triggerHirityDialogue("interaction.grab");
		},
		[](float carga) { hiritiAnimator.MarkThrownByPlayer(carga); triggerHirityDialogue("interaction.throw"); }
	};
	return contexto;
}

bool captureNetworkSceneState(std::vector<netgame::SceneObjectState>& salida)
{
	return netgame::session::CaptureSceneState(sessionBindings(), salida);
}

void startNetwork(const netgame::NetworkConfig& cfg)
{
	netgame::session::StartSession(sessionBindings(), cfg);
}

void stopNetwork()
{
	netgame::session::StopSession(sessionBindings());
}

// Una vez por fotograma, en el hilo de juego. Offline: no hace nada (coste cero).
void updateNetwork(double ahora, bool jugando)
{
	netgame::session::UpdateSession(sessionBindings(), ahora, jugando);
}
