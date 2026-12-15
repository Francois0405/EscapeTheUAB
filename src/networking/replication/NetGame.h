// NetJuego.h
// -----------------------------------------------------------------------------
// Pegamento entre el juego y la capa de red (Network/): ciclo de vida, diagnostico, jugadores remotos,
// puertas con el host como autoridad y el objeto compartido de prueba.
//
// REGLAS
//   * Modo Offline (por defecto): Iniciar() no crea servicio, ni hilo, ni transporte; ENet no se toca nunca.
//   * TODOS los metodos publicos se llaman desde el HILO DE JUEGO. El unico hilo extra de este modulo es el de
//     arranque (resolver DNS / abrir el socket puede tardar y no debe bloquear el render); la red real corre en
//     el hilo de NetService. Los mensajes de red se APLICAN aqui, en Actualizar(), nunca desde otro hilo.
//   * No incluye OpenGL, Bullet ni OpenXR.
// -----------------------------------------------------------------------------
#pragma once

#include "src/networking/replication/NetGameLogic.h"
#include "networking/transport/NetService.h"

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <thread>

namespace netgame
{
	enum class NetworkPhase { Offline, Starting, Active, Error };

	struct NetworkDiagnostics
	{
		NetworkPhase fase = NetworkPhase::Offline;
		std::string modo = "Offline";
		std::string estado = "Sin red";
		std::string mensaje;
		std::string escena;
		std::string endpoint;
		uint16_t puerto = kPuertoPorDefecto;
		net::PeerId peerLocal = net::kUnassignedPeerId;
		size_t remotos = 0;
		size_t eventosDescartados = 0;   // cola de eventos llena
		size_t eventosIgnorados = 0;     // invalidos / fuera de turno / rechazados por el host
		size_t puertasEnRed = 0;
	};

	class NetworkGame
	{
	public:
		using Fabrica = std::function<std::unique_ptr<net::ITransport>(const NetworkConfig&)>;
		// 'fabrica' = nullptr usa ENet (si esta compilado). Los tests inyectan un transporte en memoria.
		explicit NetworkGame(Fabrica fabrica = nullptr);
		~NetworkGame();
		NetworkGame(const NetworkGame&) = delete;
		NetworkGame& operator=(const NetworkGame&) = delete;

		// Offline: devuelve true sin hacer nada. 'puertas' debe sobrevivir a la sesion (o llamar a Detener antes).
		// 'posObjetoCompartido' solo lo usa el host: donde nace el objeto de prueba.
		bool Start(const NetworkConfig& cfg, const std::string& escenaId, ISceneDoors* puertas, const glm::vec3& posObjetoCompartido);
		void Stop();
		// Visible, logged failure raised by the caller before the transport starts (invalid scene, etc.).
		void ReportStartFailure(const std::string& message) { FailSession(message); }
		void ChangedDoors();   // tras recargar la escena: reconstruye la tabla de IDs

		// Una vez por fotograma. 'poseLocal' = pose del jugador local (nullptr si no hay): solo se LEE.
		void Update(double ahora, const net::PoseEntry* poseLocal);
		// Host clock is broadcast reliably for shared infection/timer progression.
		void PublishRunClock(uint32_t elapsedMs, bool running, bool finished, uint8_t outcome);
		bool TakeRunClock(netgame::RunClockState& state);
		bool PublishSessionPhase(SessionPhase phase);
		bool TakeSessionPhase(SessionPhase& phase);
		SessionPhase CurrentSessionPhase() const { return sessionPhase_; }
		bool HasSessionPhase() const { return hasSessionPhase_; }
		bool JoinedWhileWaiting() const { return clientSawWaitingPhase_; }
		bool HasAuthoritativeRunClock() const { return hasRunClockSnapshot_; }
		bool AuthoritativeRunRunning() const { return authoritativeRunRunning_; }
		bool MayControlWorld() const
		{
			// Initial peers may control only the existing local phone intro while the
			// host has frozen the authoritative run clock. Late joiners never receive
			// this allowance because they did not observe the Waiting snapshot.
			if (IsClient() && hasSessionPhase_ && sessionPhase_ == SessionPhase::Intro && clientSawWaitingPhase_)
				return true;
			return ClientMayControlWorld(IsClient(), hasRunClockSnapshot_, authoritativeRunRunning_);
		}
		// Puzzle 3: el host publica snapshots reemplazables; las solicitudes de código son validadas por el juego host.
		bool PublishBroomPuzzleState(const BroomPuzzleState& state);
		bool TakeBroomPuzzleState(BroomPuzzleState& state);
		bool RequestBroomPuzzleCode(const std::string& code);
		struct BroomPuzzleCodeRequest { net::PeerId peer = net::kUnassignedPeerId; std::string code; };
		void TakeBroomPuzzleCodeRequests(std::vector<BroomPuzzleCodeRequest>& requests);
		bool RequestWaterEscape(const glm::vec3& origin, const glm::vec3& direction);
		struct WaterEscapeRequest { net::PeerId peer = net::kUnassignedPeerId; glm::vec3 origin{0.0f}, direction{0.0f}; };
		void TakeWaterEscapeRequests(std::vector<WaterEscapeRequest>& requests);
		// One-shot V9/puzzle story cues: never reconstructed from a snapshot or replayed on late join.
		bool PublishBroomPuzzleNarrative(uint8_t eventId);
		void TakeBroomPuzzleNarrative(std::vector<uint8_t>& events);
		bool PublishHirityPresentation(const HirityPresentationState& state);
		bool TakeHirityPresentation(HirityPresentationState& state);
		bool RequestHirityDialogue(const std::string& id);
		void TakeHirityDialogueRequests(std::vector<std::string>& ids);
		bool PublishHirityDialogue(const std::string& id);
		void TakeHirityDialogues(std::vector<std::string>& ids);
		bool PublishPuzzleSanityPulse(uint8_t puzzleId);
		void TakePuzzleSanityPulses(std::vector<uint8_t>& puzzleIds);
		// Puzzle 1: the host owns board/key state; clients only request a legal adjacent slide or key pickup.
		bool PublishSlidingPuzzleState(const SlidingPuzzleState& state);
		bool TakeSlidingPuzzleState(SlidingPuzzleState& state);
		bool RequestSlidingPuzzleMove(uint8_t pieceOrKey);
		struct SlidingPuzzleMoveRequest { net::PeerId peer = net::kUnassignedPeerId; uint8_t pieceOrKey = 0; };
		void TakeSlidingPuzzleMoveRequests(std::vector<SlidingPuzzleMoveRequest>& requests);
		// Puzzle 2: authoritative mixture and reward snapshot; clients only submit bounded actions.
		bool PublishChemicalPuzzleState(const ChemicalPuzzleState& state);
		bool TakeChemicalPuzzleState(ChemicalPuzzleState& state);
		bool RequestChemicalPuzzleAction(uint8_t action, uint8_t ingredient = 0);
		struct ChemicalPuzzleActionRequest { net::PeerId peer = net::kUnassignedPeerId; uint8_t action = 0, ingredient = 0; };
		void TakeChemicalPuzzleActionRequests(std::vector<ChemicalPuzzleActionRequest>& requests);
		// Registro de estado de escena: se llama al iniciar red y al confirmar una edicion del host.
		bool SetSceneState(const std::vector<SceneObjectState>& estado, bool difundir);
		void TakeSceneStates(std::vector<SceneObjectState>& salida);
		void SendPhysicsStates(const std::vector<net::DynamicStateEntry>& estados);
		std::map<uint32_t, net::DynamicStateEntry> EstadosFisicosRemotos() const;
		void TakeReliablePhysicsStates(std::vector<net::DynamicStateEntry>& salida);
		bool PublishFinalPhysicsState(const net::DynamicStateEntry& estado, net::PeerId soloPara = net::kUnassignedPeerId);
		void TakePhysicsRequests(std::vector<DynamicObjectRequest>& salida);
		bool RequestDynamicGrab(uint32_t id, const glm::vec3& origen, const glm::vec3& direccion, double nowSeconds);
		// Temporary owner-side presentation prediction while the host validates a grab request.
		uint32_t PendingDynamicGrab(double nowSeconds);
		bool RequestDynamicRelease(uint32_t id, const glm::vec3& speed);
		void SetDynamicOwner(uint32_t id, net::PeerId propietario);
		net::PeerId DynamicOwner(uint32_t id) const;
		std::map<uint32_t, net::PeerId> PropietariosDinamicos() const { return propietariosDinamicos_; }
		uint32_t DynamicObjectOfPeer(net::PeerId peer) const;
		bool PoseOfPeer(net::PeerId peer, net::PoseEntry& salida) const;

		bool IsActive() const { return fase_ == NetworkPhase::Active; }
		bool IsConnecting() const { return fase_ == NetworkPhase::Starting; }
		bool IsOnline() const { return fase_ == NetworkPhase::Active || fase_ == NetworkPhase::Starting; }
		bool IsHosting() const { return fase_ != NetworkPhase::Offline && cfg_.rol == net::Role::Host; }
		bool IsClient() const { return fase_ != NetworkPhase::Offline && cfg_.rol == net::Role::Client; }
		net::PeerId LocalPeerId() const { return servicio_ ? servicio_->LocalPeer() : net::kUnassignedPeerId; }
		NetworkDiagnostics GetDiagnosticInfo() const;
		static bool IsEnetAvailable();   // construye (sin inicializar) un transporte ENet de prueba

		// ---- puertas ----
		// true = la red se ocupa (cliente: solicitud enviada al host, NO se toca la puerta localmente);
		// false = el llamante debe alternarla (offline o host; el host la difunde solo).
		bool InterceptDoor(size_t indicePuerta);

		// ---- objeto compartido de prueba ----
		const SharedObjectView& Objeto() const { return vista_; }
		glm::vec3 ObjectVisualPosition() const;
		bool OwnsObject() const { return vista_.conocido && vista_.dueno != kSinDueno && vista_.dueno == LocalPeerId(); }
		// Pide/suelta el objeto si el rayo lo apunta al alcance (o si ya es mio, lo suelta). true si lo gestiono.
		bool ToggleAnimatedObject(const glm::vec3& origen, const glm::vec3& direccion, double ahora);
		void UpdateCarry(const glm::vec3& origen, const glm::vec3& direccion, double ahora);

		// ---- jugadores remotos (ya interpolados; NUNCA incluye al jugador local) ----
		std::vector<net::PoseEntry> RemotePlayersToDraw(double ahora) const;

	private:
		void ProcessRequests(const net::NetEvent& e, double ahora, const std::map<net::PeerId, net::PoseEntry>& poses);
		void ProcessHost(const net::NetEvent& e, double ahora, const std::map<net::PeerId, net::PoseEntry>& poses);
		void ProcessClient(const net::NetEvent& e);
		void BroadcastFromHost(double ahora);
		void ResetRemoteState();
		void FailSession(const std::string& msg);
		bool Enqueue(const OutputEvent& e, net::PeerId soloPara = net::kUnassignedPeerId);
		bool HeadPose(net::PeerId p, const std::map<net::PeerId, net::PoseEntry>& poses, glm::vec3& out) const;

		Fabrica fabrica_;
		NetworkConfig cfg_;
		NetworkPhase fase_ = NetworkPhase::Offline;
		std::string escena_, mensaje_;
		std::unique_ptr<net::NetService> servicio_;
		std::thread arranque_;
		std::atomic<bool> arrancando_{ false }, arranqueOk_{ false }, sinTransporte_{ false };
		bool pendienteDetener_ = false;

		ISceneDoors* puertas_ = nullptr;
		DoorSync sincroPuertas_;
		OwnershipArbiter arbitro_;
		SharedObjectView vista_;
		glm::vec3 posVisual_{ 0 };
		glm::vec3 posObjetoInicial_{ 0 };
		RemoteInterpolator interp_;

		net::PoseEntry poseLocal_; bool hayPoseLocal_ = false;
		double ultimaSubida_ = -1e9, ultimoAhora_ = 0, ultimoAcarreo_ = -1e9;
		double ultimoReloj_ = -1e9;
		std::vector<uint8_t> relojAutoritativo_;
		std::optional<netgame::RunClockState> relojRecibido_;
		bool hasRunClockSnapshot_ = false;
		bool authoritativeRunRunning_ = false;
		SessionPhase sessionPhase_ = SessionPhase::Waiting;
		bool hasSessionPhase_ = false, sessionPhaseReceivedPending_ = false, clientSawWaitingPhase_ = false;
		std::optional<BroomPuzzleState> broomPuzzleAuthoritative_, broomPuzzleReceived_;
		bool broomPuzzleReceivedPending_ = false;
		bool broomPuzzleNeedsPublish_ = false;
		std::vector<BroomPuzzleCodeRequest> broomPuzzleCodeRequests_;
		std::vector<WaterEscapeRequest> waterEscapeRequests_;
		std::vector<uint8_t> broomPuzzleNarrativeEvents_;
		std::optional<HirityPresentationState> hirityPresentationAuthoritative_, hirityPresentationReceived_;
		bool hirityPresentationReceivedPending_ = false;
		std::vector<std::string> hirityDialogueRequests_, hirityDialoguesReceived_;
		std::vector<uint8_t> puzzleSanityPulsesReceived_;
		uint32_t pendingLocalGrabId_ = 0;
		double pendingLocalGrabExpiresAt_ = 0.0;
		std::optional<SlidingPuzzleState> slidingPuzzleAuthoritative_, slidingPuzzleReceived_;
		bool slidingPuzzleReceivedPending_ = false, slidingPuzzleNeedsPublish_ = false;
		std::vector<SlidingPuzzleMoveRequest> slidingPuzzleMoveRequests_;
		std::optional<ChemicalPuzzleState> chemicalPuzzleAuthoritative_, chemicalPuzzleReceived_;
		bool chemicalPuzzleReceivedPending_ = false, chemicalPuzzleNeedsPublish_ = false;
		std::vector<ChemicalPuzzleActionRequest> chemicalPuzzleActionRequests_;
		std::map<net::PeerId, double> chemicalPuzzleRequestTimes_;
		std::map<std::string, double> hirityDialogueRequestTimes_;
		glm::vec3 ultimoPosAcarreo_{ 0 }, destinoAcarreo_{ 0 };
		std::vector<net::StateEntry> recuperacionEnviada_;
		std::vector<SceneObjectState> estadoEscena_;
		std::vector<SceneObjectState> estadosRecibidos_;
		std::map<uint32_t, net::DynamicStateEntry> estadosFisicosHost_;
		std::vector<net::DynamicStateEntry> estadosFisicosFiables_;
		std::vector<DynamicObjectRequest> solicitudesFisicas_;
		std::map<uint32_t, net::PeerId> propietariosDinamicos_;
		bool recuperacionSucia_ = true;
		net::ConnectionState estadoConexion_ = net::ConnectionState::Idle;
		size_t ignorados_ = 0;
		std::string errorPuertas_;
	};
}
