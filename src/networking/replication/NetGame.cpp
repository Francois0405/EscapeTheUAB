#include "src/networking/replication/NetGame.h"
#include "networking/transport/ENetTransport.h"

#include <cstdio>

namespace netgame
{
	namespace
	{
		std::unique_ptr<net::ITransport> FabricaENet(const NetworkConfig& c)
		{
			net::ENetOptions o;
			o.isHost = c.rol == net::Role::Host;
			o.address = c.host; o.port = c.puerto; o.maxClients = 4;
			return net::CreateENetTransport(o);   // nullptr si ENet no esta compilado
		}

		const char* TextoRechazo(net::RejectReason r)
		{
			switch (r)
			{
			case net::RejectReason::BadVersion: return "version de protocolo distinta";
			case net::RejectReason::SceneMismatch: return "el host usa otra escena";
			case net::RejectReason::ServerFull: return "el host esta lleno";
			default: return "peticion invalida";
			}
		}
	}

	NetworkGame::NetworkGame(Fabrica f) : fabrica_(f ? std::move(f) : Fabrica(FabricaENet)) {}
	NetworkGame::~NetworkGame()
	{
		if (arranque_.joinable()) arranque_.join();
		if (servicio_) servicio_->Stop();
	}

	bool NetworkGame::IsEnetAvailable()
	{
		net::ENetOptions o;
		return net::CreateENetTransport(o) != nullptr;   // solo construye; enet_initialize ocurre en Start()
	}

	bool NetworkGame::Start(const NetworkConfig& cfg, const std::string& escenaId, ISceneDoors* puertas, const glm::vec3& posObjeto)
	{
		if (cfg.rol == net::Role::Offline) return true;          // OFFLINE: ni servicio, ni hilo, ni ENet
		if (fase_ == NetworkPhase::Starting || fase_ == NetworkPhase::Active) return false;
		if (arranque_.joinable()) arranque_.join();
		if (servicio_) { servicio_->Stop(); servicio_.reset(); }
		if (escenaId.empty() || escenaId.size() > net::kMaxSceneIdLength) { FailSession("Identificador de escena no valido para la red"); return false; }
		if (cfg.rol == net::Role::Client)
		{
			std::string h = cfg.host, error; uint16_t p = cfg.puerto;
			if (!ParseEndpoint(h + ":" + std::to_string(p), h, p, error)) { FailSession(error); return false; }
		}

		cfg_ = cfg; escena_ = escenaId; puertas_ = puertas; mensaje_.clear();
		cfg_.nombre = cfg.nombre.substr(0, net::kMaxNameLength);
		ResetRemoteState();
		sessionPhase_ = SessionPhase::Waiting;
		hasSessionPhase_ = cfg_.rol == net::Role::Host;
		clientSawWaitingPhase_ = sessionPhaseReceivedPending_ = false;
		errorPuertas_.clear();
		if (puertas_ && !sincroPuertas_.RebuildScene(*puertas_, errorPuertas_)) std::fprintf(stderr, "Red: %s\n", errorPuertas_.c_str());
		if (cfg_.rol == net::Role::Host)
		{
			posObjetoInicial_ = IsValidCoordinate(posObjeto) ? posObjeto : glm::vec3(0.0f);
			arbitro_ = OwnershipArbiter{};
			if (cfg_.cuboPrueba) {
				arbitro_.DefineAnimation(kObjetoPrueba, posObjetoInicial_);
				vista_.conocido = true; vista_.dueno = kSinDueno; vista_.pos = posVisual_ = posObjetoInicial_;
			}
		}

		net::SessionConfig sc;
		sc.role = cfg_.rol; sc.playerName = cfg_.nombre; sc.sceneId = escena_;
		sc.maxPeers = 4; sc.poseRateHz = 25.0;   // poses y dinámica a 25 Hz en canales independientes
		const NetworkConfig c = cfg_; const Fabrica fab = fabrica_;
		sinTransporte_ = false; arranqueOk_ = false;
		servicio_ = std::make_unique<net::NetService>(sc, [this, c, fab]() -> std::unique_ptr<net::ITransport>
		{
			auto t = fab(c);
			if (!t) sinTransporte_ = true;
			return t;
		});
		fase_ = NetworkPhase::Starting; pendienteDetener_ = false; arrancando_ = true;
		// Start() puede resolver DNS / abrir sockets: fuera del hilo de render.
		arranque_ = std::thread([this] { arranqueOk_.store(servicio_->Start()); arrancando_.store(false, std::memory_order_release); });
		return true;
	}

	void NetworkGame::ResetRemoteState()
	{
		pendingLocalGrabId_ = 0;
		pendingLocalGrabExpiresAt_ = 0.0;
		interp_.ClearState(); vista_.Reset(); hayPoseLocal_ = false; ignorados_ = 0;
		recuperacionEnviada_.clear(); estadosRecibidos_.clear(); recuperacionSucia_ = true; ultimaSubida_ = -1e9; ultimoAcarreo_ = -1e9;
		estadosFisicosHost_.clear(); estadosFisicosFiables_.clear(); solicitudesFisicas_.clear(); propietariosDinamicos_.clear();
		estadoConexion_ = net::ConnectionState::Idle;
		relojRecibido_.reset(); hasRunClockSnapshot_ = authoritativeRunRunning_ = false; relojAutoritativo_.clear(); ultimoReloj_ = -1e9;
		sessionPhase_ = SessionPhase::Waiting; hasSessionPhase_ = sessionPhaseReceivedPending_ = clientSawWaitingPhase_ = false;
		broomPuzzleAuthoritative_.reset(); broomPuzzleReceived_.reset(); broomPuzzleReceivedPending_ = false;
		broomPuzzleNeedsPublish_ = false; broomPuzzleCodeRequests_.clear(); waterEscapeRequests_.clear(); broomPuzzleNarrativeEvents_.clear();
		hirityPresentationAuthoritative_.reset(); hirityPresentationReceived_.reset(); hirityPresentationReceivedPending_ = false;
		hirityDialogueRequests_.clear(); hirityDialoguesReceived_.clear();
		hirityDialogueRequestTimes_.clear();
		puzzleSanityPulsesReceived_.clear();
		slidingPuzzleAuthoritative_.reset(); slidingPuzzleReceived_.reset();
		slidingPuzzleReceivedPending_ = slidingPuzzleNeedsPublish_ = false;
		slidingPuzzleMoveRequests_.clear();
		chemicalPuzzleAuthoritative_.reset(); chemicalPuzzleReceived_.reset();
		chemicalPuzzleReceivedPending_ = chemicalPuzzleNeedsPublish_ = false;
		chemicalPuzzleActionRequests_.clear(); chemicalPuzzleRequestTimes_.clear();
	}

	void NetworkGame::PublishRunClock(uint32_t elapsedMs, bool running, bool finished, uint8_t outcome)
	{
		if (cfg_.rol != net::Role::Host) return;
		auto payload = EncodeRunClockState(elapsedMs, running, finished, outcome);
		if (!payload.empty()) relojAutoritativo_ = std::move(payload);
	}

	bool NetworkGame::TakeRunClock(RunClockState& state)
	{
		if (!relojRecibido_) return false;
		state = *relojRecibido_; relojRecibido_.reset(); return true;
	}

	bool NetworkGame::PublishSessionPhase(SessionPhase phase)
	{
		if (cfg_.rol != net::Role::Host || !IsActive() || !IsValidSessionPhase(phase)) return false;
		const bool allowed =
			(sessionPhase_ == SessionPhase::Waiting && phase == SessionPhase::Intro) ||
			(sessionPhase_ == SessionPhase::Intro && (phase == SessionPhase::Active || phase == SessionPhase::Finished)) ||
			(sessionPhase_ == SessionPhase::Active && phase == SessionPhase::Finished) ||
			(sessionPhase_ == SessionPhase::Finished && phase == SessionPhase::Waiting);
		if (!allowed) return phase == sessionPhase_;
		const auto payload = EncodeSessionPhase(phase);
		if (payload.empty() || !Enqueue({kEvFaseSesion, 0, payload})) return false;
		sessionPhase_ = phase;
		hasSessionPhase_ = true;
		return true;
	}

	bool NetworkGame::TakeSessionPhase(SessionPhase& phase)
	{
		if (!sessionPhaseReceivedPending_) return false;
		phase = sessionPhase_;
		sessionPhaseReceivedPending_ = false;
		return true;
	}

	bool NetworkGame::PublishBroomPuzzleState(const BroomPuzzleState& state)
	{
		if (cfg_.rol != net::Role::Host || !IsValidBroomPuzzleState(state)) return false;
		const bool changed = !broomPuzzleAuthoritative_ || broomPuzzleAuthoritative_->flags != state.flags ||
			broomPuzzleAuthoritative_->failedAttempts != state.failedAttempts ||
			std::abs(int(broomPuzzleAuthoritative_->cleanPermille) - int(state.cleanPermille)) >= 10;
		broomPuzzleAuthoritative_ = state;
		broomPuzzleNeedsPublish_ = broomPuzzleNeedsPublish_ || changed;
		if (!broomPuzzleNeedsPublish_ || !IsActive()) return true;
		if (!servicio_ || !servicio_->QueueEvent(kEvPuzle3Estado, 0, EncodeBroomPuzzleState(state))) return false;
		broomPuzzleNeedsPublish_ = false;
		return true;
	}

	bool NetworkGame::TakeBroomPuzzleState(BroomPuzzleState& state)
	{
		if (!broomPuzzleReceived_ || !broomPuzzleReceivedPending_) return false;
		state = *broomPuzzleReceived_; broomPuzzleReceivedPending_ = false; return true;
	}

	bool NetworkGame::RequestBroomPuzzleCode(const std::string& code)
	{
		if (!IsClient() || code.size() != 4 || !broomPuzzleReceived_ || (broomPuzzleReceived_->flags & 0x02u) == 0) return false;
		std::vector<uint8_t> payload(code.begin(), code.end());
		if (!IsValidBroomPuzzleCode(payload)) return false;
		return Enqueue({ kEvPuzle3EnviarCodigo, 0, std::move(payload) });
	}

	void NetworkGame::TakeBroomPuzzleCodeRequests(std::vector<BroomPuzzleCodeRequest>& requests)
	{
		requests.clear(); requests.swap(broomPuzzleCodeRequests_);
	}

	bool NetworkGame::RequestWaterEscape(const glm::vec3& origin, const glm::vec3& direction)
	{
		// V7.5: el vaso puede estar guardado como objeto de mision; el host valida pertenencia/estado, no el cliente.
		if (!IsClient() || !MayControlWorld()) return false;
		auto payload = EncodeInteractionRay(origin, direction);
		return !payload.empty() && Enqueue({ kEvWaterEscapeRequest, HashId("obj_water"), std::move(payload) });
	}

	void NetworkGame::TakeWaterEscapeRequests(std::vector<WaterEscapeRequest>& requests)
	{
		requests.clear(); requests.swap(waterEscapeRequests_);
	}

	bool NetworkGame::PublishBroomPuzzleNarrative(uint8_t eventId)
	{
		if (cfg_.rol != net::Role::Host || (eventId != 1 && eventId != 2) || !IsActive()) return false;
		return servicio_ && servicio_->QueueEvent(kEvPuzle3Narrativa, 0, { eventId });
	}

	void NetworkGame::TakeBroomPuzzleNarrative(std::vector<uint8_t>& events)
	{
		events.clear(); events.swap(broomPuzzleNarrativeEvents_);
	}

	bool NetworkGame::PublishHirityPresentation(const HirityPresentationState& state)
	{
		if (cfg_.rol != net::Role::Host || !IsValidHirityPresentationState(state)) return false;
		const auto previous = hirityPresentationAuthoritative_;
		if (previous && previous->flags == state.flags && previous->faceVariant == state.faceVariant &&
			previous->gazeTargetPeer == state.gazeTargetPeer) return true;
		hirityPresentationAuthoritative_ = state;
		if (!IsActive()) return true;
		const auto payload = EncodeHirityPresentationState(state);
		return servicio_ && servicio_->QueueEvent(kEvHirityEstado, 0, payload);
	}

	bool NetworkGame::TakeHirityPresentation(HirityPresentationState& state)
	{
		if (!hirityPresentationReceived_ || !hirityPresentationReceivedPending_) return false;
		state = *hirityPresentationReceived_; hirityPresentationReceivedPending_ = false; return true;
	}

	bool NetworkGame::RequestHirityDialogue(const std::string& id)
	{
		if (!IsClient()) return false;
		std::vector<uint8_t> payload(id.begin(), id.end());
		if (!IsValidHirityDialogueId(payload)) return false;
		const auto previous = hirityDialogueRequestTimes_.find(id);
		if (previous != hirityDialogueRequestTimes_.end() && ultimoAhora_ - previous->second < 2.0) return false;
		hirityDialogueRequestTimes_[id] = ultimoAhora_;
		return Enqueue({ kEvHirityDialogoSolicitar, 0, std::move(payload) });
	}

	void NetworkGame::TakeHirityDialogueRequests(std::vector<std::string>& ids)
	{
		ids.clear(); ids.swap(hirityDialogueRequests_);
	}

	bool NetworkGame::PublishHirityDialogue(const std::string& id)
	{
		if (cfg_.rol != net::Role::Host || !IsActive()) return false;
		std::vector<uint8_t> payload(id.begin(), id.end());
		return IsValidHirityDialogueId(payload) && servicio_ && servicio_->QueueEvent(kEvHirityDialogo, 0, payload);
	}

	void NetworkGame::TakeHirityDialogues(std::vector<std::string>& ids)
	{
		ids.clear(); ids.swap(hirityDialoguesReceived_);
	}

	bool NetworkGame::PublishPuzzleSanityPulse(uint8_t puzzleId)
	{
		if (cfg_.rol != net::Role::Host || puzzleId == 0 || puzzleId >= 4) return false;
		return !IsActive() || (servicio_ && servicio_->QueueEvent(kEvPulsoCorduraPuzle, 0, { puzzleId }));
	}

	void NetworkGame::TakePuzzleSanityPulses(std::vector<uint8_t>& puzzleIds)
	{
		puzzleIds.clear(); puzzleIds.swap(puzzleSanityPulsesReceived_);
	}

	bool NetworkGame::PublishSlidingPuzzleState(const SlidingPuzzleState& state)
	{
		if (cfg_.rol != net::Role::Host || !IsValidSlidingPuzzleState(state)) return false;
		const bool changed = !slidingPuzzleAuthoritative_ || slidingPuzzleAuthoritative_->tiles != state.tiles ||
			slidingPuzzleAuthoritative_->flags != state.flags;
		slidingPuzzleAuthoritative_ = state;
		slidingPuzzleNeedsPublish_ = slidingPuzzleNeedsPublish_ || changed;
		if (!slidingPuzzleNeedsPublish_ || !IsActive()) return true;
		const auto payload = EncodeSlidingPuzzleState(state);
		if (payload.empty() || !servicio_ || !servicio_->QueueEvent(kEvPuzle1Estado, 0, payload)) return false;
		slidingPuzzleNeedsPublish_ = false;
		return true;
	}

	bool NetworkGame::TakeSlidingPuzzleState(SlidingPuzzleState& state)
	{
		if (!slidingPuzzleReceived_ || !slidingPuzzleReceivedPending_) return false;
		state = *slidingPuzzleReceived_;
		slidingPuzzleReceivedPending_ = false;
		return true;
	}

	bool NetworkGame::RequestSlidingPuzzleMove(uint8_t pieceOrKey)
	{
		if (!IsClient() || pieceOrKey > kSlidingRequestHiddenPiece14) return false;
		if (pieceOrKey != 0 && pieceOrKey <= 15 && slidingPuzzleReceived_) {
			const auto it = std::find(slidingPuzzleReceived_->tiles.begin(), slidingPuzzleReceived_->tiles.end(), pieceOrKey);
			if (it == slidingPuzzleReceived_->tiles.end()) return false;
			const int index = static_cast<int>(it - slidingPuzzleReceived_->tiles.begin());
			const int hole = static_cast<int>(std::find(slidingPuzzleReceived_->tiles.begin(), slidingPuzzleReceived_->tiles.end(), 0) - slidingPuzzleReceived_->tiles.begin());
			if (std::abs(index / 4 - hole / 4) + std::abs(index % 4 - hole % 4) != 1) return false;
		}
		return Enqueue({ kEvPuzle1Solicitud, 0, { pieceOrKey } });
	}

	void NetworkGame::TakeSlidingPuzzleMoveRequests(std::vector<SlidingPuzzleMoveRequest>& requests)
	{
		requests.clear();
		requests.swap(slidingPuzzleMoveRequests_);
	}

	bool NetworkGame::PublishChemicalPuzzleState(const ChemicalPuzzleState& state)
	{
		if (cfg_.rol != net::Role::Host || !IsValidChemicalPuzzleState(state)) return false;
		const bool changed = !chemicalPuzzleAuthoritative_ ||
			chemicalPuzzleAuthoritative_->doses != state.doses ||
			chemicalPuzzleAuthoritative_->result != state.result || chemicalPuzzleAuthoritative_->flags != state.flags;
		chemicalPuzzleAuthoritative_ = state;
		chemicalPuzzleNeedsPublish_ = chemicalPuzzleNeedsPublish_ || changed;
		if (!chemicalPuzzleNeedsPublish_ || !IsActive()) return true;
		const auto payload = EncodeChemicalPuzzleState(state);
		if (payload.empty() || !servicio_ || !servicio_->QueueEvent(kEvPuzle2Estado, 0, payload)) return false;
		chemicalPuzzleNeedsPublish_ = false;
		return true;
	}

	bool NetworkGame::TakeChemicalPuzzleState(ChemicalPuzzleState& state)
	{
		if (!chemicalPuzzleReceived_ || !chemicalPuzzleReceivedPending_) return false;
		state = *chemicalPuzzleReceived_; chemicalPuzzleReceivedPending_ = false; return true;
	}

	bool NetworkGame::RequestChemicalPuzzleAction(uint8_t action, uint8_t ingredient)
	{
		if (!IsClient()) return false;
		std::vector<uint8_t> payload{ action, ingredient };
		if (!IsValidChemicalPuzzleRequest(payload)) return false;
		if (!chemicalPuzzleReceived_ || (chemicalPuzzleReceived_->result == 1 && action != 3)) return false;
		return Enqueue({ kEvPuzle2Solicitud, 0, std::move(payload) });
	}

	void NetworkGame::TakeChemicalPuzzleActionRequests(std::vector<ChemicalPuzzleActionRequest>& requests)
	{
		requests.clear(); requests.swap(chemicalPuzzleActionRequests_);
	}

	void NetworkGame::Stop()
	{
		if (fase_ == NetworkPhase::Starting) { pendienteDetener_ = true; return; }   // se completa en Actualizar, sin bloquear
		if (arranque_.joinable()) arranque_.join();
		if (servicio_) { servicio_->Stop(); servicio_.reset(); }   // los pares ven la desconexion y liberan la propiedad
		ResetRemoteState();
		fase_ = NetworkPhase::Offline; mensaje_.clear(); puertas_ = nullptr;
	}

	void NetworkGame::FailSession(const std::string& msg)
	{
		if (arranque_.joinable()) arranque_.join();
		if (servicio_) { servicio_->Stop(); servicio_.reset(); }
		ResetRemoteState();
		fase_ = NetworkPhase::Error; mensaje_ = msg;
		std::fprintf(stderr, "Red: %s\n", msg.c_str());
	}

	void NetworkGame::ChangedDoors()
	{
		if (!IsOnline()) return;
		errorPuertas_.clear();
		if (puertas_) sincroPuertas_.RebuildScene(*puertas_, errorPuertas_);
		recuperacionSucia_ = true;
	}

	bool NetworkGame::Enqueue(const OutputEvent& e, net::PeerId soloPara)
	{
		return servicio_ && servicio_->QueueEvent(e.tipo, e.objetivo, e.payload, soloPara);
	}

	bool NetworkGame::SetSceneState(const std::vector<SceneObjectState>& estado, bool difundir)
	{
		if (difundir && (cfg_.rol != net::Role::Host || fase_ != NetworkPhase::Active || estado.size() != estadoEscena_.size())) return false;
		std::map<uint32_t, SceneObjectState> validados;
		for (const auto& objeto : estado)
			if (!IsValidSceneObjectState(objeto) || !validados.emplace(objeto.id, objeto).second) return false;
		if (difundir)
			for (const auto& objeto : estado)
				if (std::none_of(estadoEscena_.begin(), estadoEscena_.end(), [&](const SceneObjectState& x) { return x.id == objeto.id; })) return false;

		std::vector<SceneObjectState> cambios;
		for (const auto& objeto : estado)
		{
			auto anterior = std::find_if(estadoEscena_.begin(), estadoEscena_.end(), [&](const SceneObjectState& x) { return x.id == objeto.id; });
			if (anterior == estadoEscena_.end() || !SameSceneObjectState(*anterior, objeto)) cambios.push_back(objeto);
		}
		std::vector<net::EventMsg> eventos;
		if (difundir)
		{
			for (const auto& objeto : cambios)
			{
				net::EventMsg ev; ev.eventType = kEvEstadoObjetoEscena; ev.targetId = objeto.id;
				ev.payload = EncodeSceneObjectState(objeto);
				if (ev.payload.empty()) return false;
				eventos.push_back(std::move(ev));
			}
			if (!eventos.empty() && (!servicio_ || !servicio_->QueueEvents(eventos))) { ++ignorados_; return false; }
		}
		estadoEscena_ = estado;
		return true;
	}

	void NetworkGame::TakeSceneStates(std::vector<SceneObjectState>& salida)
	{
		salida.clear();
		salida.swap(estadosRecibidos_);
	}

	void NetworkGame::SendPhysicsStates(const std::vector<net::DynamicStateEntry>& estados)
	{
		if (!servicio_ || cfg_.rol != net::Role::Host) return;
		std::vector<net::DynamicStateEntry> activos;
		for (const auto& e : estados)
		{
			estadosFisicosHost_[e.objectId] = e;
			if ((e.flags & 3) != 0) activos.push_back(e);
		}
		servicio_->SubmitLocalDynamics(activos);
	}

	std::map<uint32_t, net::DynamicStateEntry> NetworkGame::EstadosFisicosRemotos() const
	{
		return servicio_ && cfg_.rol == net::Role::Client ? servicio_->DynamicStates() : std::map<uint32_t, net::DynamicStateEntry>{};
	}

	void NetworkGame::TakeReliablePhysicsStates(std::vector<net::DynamicStateEntry>& salida)
	{
		salida.clear();
		salida.swap(estadosFisicosFiables_);
	}

	bool NetworkGame::PublishFinalPhysicsState(const net::DynamicStateEntry& estado, net::PeerId soloPara)
	{
		if (!IsValidPhysicsState(estado) || cfg_.rol != net::Role::Host || !servicio_) return false;
		OutputEvent evento{ kEvEstadoFisicoFinal, estado.objectId, EncodePhysicsState(estado) };
		if (evento.payload.empty() || !Enqueue(evento, soloPara)) return false;
		estadosFisicosHost_[estado.objectId] = estado;
		return true;
	}

	void NetworkGame::TakePhysicsRequests(std::vector<DynamicObjectRequest>& salida)
	{
		salida.swap(solicitudesFisicas_);
		solicitudesFisicas_.clear();
	}

	bool NetworkGame::RequestDynamicGrab(uint32_t id, const glm::vec3& origen, const glm::vec3& direccion, double nowSeconds)
	{
		if (cfg_.rol != net::Role::Client || !IsActive() || id == 0) return false;
		auto payload = EncodeInteractionRay(origen, direccion);
		if (payload.empty() || !Enqueue({ kEvSolicitarAgarreDinamico, id, std::move(payload) })) return false;
		pendingLocalGrabId_ = id;
		pendingLocalGrabExpiresAt_ = nowSeconds + 0.75;
		return true;
	}

	uint32_t NetworkGame::PendingDynamicGrab(double nowSeconds)
	{
		if (pendingLocalGrabId_ == 0) return 0;
		const net::PeerId owner = DynamicOwner(pendingLocalGrabId_);
		if (owner != kSinDueno || nowSeconds >= pendingLocalGrabExpiresAt_)
		{
			pendingLocalGrabId_ = 0;
			pendingLocalGrabExpiresAt_ = 0.0;
			return 0;
		}
		return pendingLocalGrabId_;
	}

	bool NetworkGame::RequestDynamicRelease(uint32_t id, const glm::vec3& speed)
	{
		if (cfg_.rol != net::Role::Client || !IsActive() || id == 0 || !IsValidCoordinate(speed)) return false;
		OutputEvent evento{ kEvSolicitarSoltarDinamico, id, EncodeVec3(speed) };
		return Enqueue(evento);
	}

	void NetworkGame::SetDynamicOwner(uint32_t id, net::PeerId propietario)
	{
		if (id == 0 || (propietario != kSinDueno && propietario > net::kMaxPeerId)) return;
		propietariosDinamicos_[id] = propietario;
		auto estado = estadosFisicosHost_.find(id);
		if (estado != estadosFisicosHost_.end())	{ estado->second.owner = propietario; if (propietario == kSinDueno) estado->second.flags &= ~uint8_t(2); else estado->second.flags |= 2; }
		if (cfg_.rol != net::Role::Host || !servicio_) return;
		std::vector<uint8_t> payload; payload.push_back(static_cast<uint8_t>(propietario & 0xFF));
		payload.push_back(static_cast<uint8_t>(propietario >> 8));
		Enqueue({ kEvPropiedadDinamica, id, std::move(payload) });
	}

	net::PeerId NetworkGame::DynamicOwner(uint32_t id) const
	{
		auto it = propietariosDinamicos_.find(id);
		return it == propietariosDinamicos_.end() ? kSinDueno : it->second;
	}

	uint32_t NetworkGame::DynamicObjectOfPeer(net::PeerId peer) const
	{
		for (const auto& par : propietariosDinamicos_) if (par.second == peer) return par.first;
		return 0;
	}

	bool NetworkGame::PoseOfPeer(net::PeerId peer, net::PoseEntry& salida) const
	{
		if (!servicio_) return false;
		auto poses = servicio_->RemotePoses();
		auto it = poses.find(peer);
		if (it == poses.end()) return false;
		salida = it->second; return true;
	}

	bool NetworkGame::HeadPose(net::PeerId p, const std::map<net::PeerId, net::PoseEntry>& poses, glm::vec3& out) const
	{
		if (p == net::kHostPeerId) { if (!hayPoseLocal_) return false; out = PositionOfPose(poseLocal_.head); return true; }
		const auto it = poses.find(p);
		if (it == poses.end() || !IsValidPose(it->second)) return false;
		out = PositionOfPose(it->second.head); return true;
	}

	void NetworkGame::Update(double ahora, const net::PoseEntry* pose)
	{
		if (fase_ == NetworkPhase::Offline || fase_ == NetworkPhase::Error) return;
		const double dt = std::clamp(ahora - ultimoAhora_, 0.0, 0.25);
		ultimoAhora_ = ahora;

		if (fase_ == NetworkPhase::Starting)
		{
			if (arrancando_.load(std::memory_order_acquire)) return;   // el render sigue sin esperar
			if (arranque_.joinable()) arranque_.join();
			if (pendienteDetener_) { Stop(); return; }
			if (!arranqueOk_.load())
			{
				FailSession(sinTransporte_.load() ? "ENet no esta incluido en esta compilacion: sin transporte de red. Se sigue offline."
					: (cfg_.rol == net::Role::Host
						? "No se pudo escuchar UDP en todas las interfaces en el puerto " + std::to_string(cfg_.puerto) + ". Comprueba si esta en uso."
						: "No se pudo iniciar la conexion a " + cfg_.host + ":" + std::to_string(cfg_.puerto) + ". Comprueba la direccion, el puerto y que ENet pueda abrir UDP."));
				return;
			}
			fase_ = NetworkPhase::Active; recuperacionSucia_ = true;
			std::fprintf(stderr, "Red: %s activo en UDP %u (socket abierto).\n", cfg_.rol == net::Role::Host ? "host" : "cliente", static_cast<unsigned>(cfg_.puerto));
		}

		// 1) Subida de la pose local (solo se LEE: la red nunca escribe en la camara ni en el jugador).
		if (pose && IsValidPose(*pose))
		{
			poseLocal_ = *pose; hayPoseLocal_ = true;
			if (ahora - ultimaSubida_ >= 1.0 / kHzSubidaPose) { servicio_->SubmitLocalPose(*pose); ultimaSubida_ = ahora; }
		}

		// 2) Mensajes recibidos: se aplican AQUI, en el hilo de juego.
		const auto poses = servicio_->RemotePoses();
		std::vector<net::NetEvent> evs;
		servicio_->PollEvents(evs);
		for (const auto& e : evs) { ProcessRequests(e, ahora, poses); if (fase_ != NetworkPhase::Active) return; }

		if (cfg_.rol == net::Role::Client)
		{
			const net::ConnectionState st = servicio_->State();
			if (st == net::ConnectionState::Disconnected)
			{
				FailSession("Sin respuesta de " + cfg_.host + ":" + std::to_string(cfg_.puerto) +
					". Comprueba que el host esta activo, que ambos equipos tienen acceso en la tailnet y que el firewall local permite UDP en el puerto indicado.");
				return;
			}
			if (st == net::ConnectionState::Rejected)
			{
				// NetService publica el estado y el evento por caminos separados; espera un frame si el motivo aun no llego.
				if (mensaje_.empty()) return;
				FailSession("El host rechazo la conexion: " + mensaje_);
				return;
			}
		}
		else BroadcastFromHost(ahora);

		interp_.Update(poses, servicio_->LocalPeer(), ahora);
		const float k = 1.0f - std::exp(-15.0f * static_cast<float>(dt));
		posVisual_ = vista_.conocido ? glm::mix(posVisual_, vista_.pos, k) : posVisual_;
		if (vista_.conocido && glm::distance(posVisual_, vista_.pos) > 3.0f) posVisual_ = vista_.pos;
	}

	void NetworkGame::ProcessRequests(const net::NetEvent& e, double ahora, const std::map<net::PeerId, net::PoseEntry>& poses)
	{
		switch (e.kind)
		{
		case net::NetEvent::PeerJoined:
			if (cfg_.rol == net::Role::Host)
			{
				std::vector<net::EventMsg> eventos;
				for (const auto& objeto : estadoEscena_)
				{
					net::EventMsg ev; ev.eventType = kEvEstadoObjetoEscena; ev.targetId = objeto.id;
					ev.payload = EncodeSceneObjectState(objeto);
					if (ev.payload.empty()) { ++ignorados_; continue; }
					eventos.push_back(std::move(ev));
				}
				if (!eventos.empty() && (!servicio_ || !servicio_->QueueEvents(eventos, e.peer))) ++ignorados_;
				std::vector<net::EventMsg> fisicos;
				for (auto par : estadosFisicosHost_)
				{
					net::EventMsg ev; ev.eventType = kEvEstadoFisicoFinal; ev.targetId = par.first;
					ev.payload = EncodePhysicsState(par.second);
					if (!ev.payload.empty()) fisicos.push_back(std::move(ev));
				}
				if (!fisicos.empty() && (!servicio_ || !servicio_->QueueEvents(fisicos, e.peer))) ++ignorados_;
				if (!relojAutoritativo_.empty()) {
					net::EventMsg reloj; reloj.eventType = kEvRelojPartida; reloj.payload = relojAutoritativo_;
					if (!servicio_ || !servicio_->QueueEvents({ reloj }, e.peer)) ++ignorados_;
				}
				if (hasSessionPhase_) {
					net::EventMsg phase; phase.eventType = kEvFaseSesion; phase.payload = EncodeSessionPhase(sessionPhase_);
					if (phase.payload.empty() || !servicio_ || !servicio_->QueueEvents({phase}, e.peer)) ++ignorados_;
				}
				if (broomPuzzleAuthoritative_) {
					net::EventMsg puzzle; puzzle.eventType = kEvPuzle3Estado; puzzle.payload = EncodeBroomPuzzleState(*broomPuzzleAuthoritative_);
					if (puzzle.payload.empty() || !servicio_ || !servicio_->QueueEvents({ puzzle }, e.peer)) ++ignorados_;
				}
				if (slidingPuzzleAuthoritative_) {
					net::EventMsg puzzle; puzzle.eventType = kEvPuzle1Estado; puzzle.payload = EncodeSlidingPuzzleState(*slidingPuzzleAuthoritative_);
					if (puzzle.payload.empty() || !servicio_ || !servicio_->QueueEvents({ puzzle }, e.peer)) ++ignorados_;
				}
				if (chemicalPuzzleAuthoritative_) {
					net::EventMsg puzzle; puzzle.eventType = kEvPuzle2Estado; puzzle.payload = EncodeChemicalPuzzleState(*chemicalPuzzleAuthoritative_);
					if (puzzle.payload.empty() || !servicio_ || !servicio_->QueueEvents({ puzzle }, e.peer)) ++ignorados_;
				}
				if (hirityPresentationAuthoritative_) {
					net::EventMsg hirity; hirity.eventType = kEvHirityEstado; hirity.payload = EncodeHirityPresentationState(*hirityPresentationAuthoritative_);
					if (hirity.payload.empty() || !servicio_ || !servicio_->QueueEvents({ hirity }, e.peer)) ++ignorados_;
				}
			}
			break;
		case net::NetEvent::PeerLeft:
			interp_.RemoveEntry(e.peer);
			if (cfg_.rol == net::Role::Host)
			{
				arbitro_.OnPeerLeft(e.peer);
				for (const auto& par : propietariosDinamicos_)
					if (par.second == e.peer)
					{
						DynamicObjectRequest solicitud{ par.first, e.peer, false, glm::vec3(0.0f) };
						solicitud.desconexionPeer = true;
						solicitudesFisicas_.push_back(solicitud);
					}
			}
			break;
		case net::NetEvent::StateChanged: estadoConexion_ = e.state; break;
		case net::NetEvent::Rejected: mensaje_ = TextoRechazo(e.rejectReason); break;
		case net::NetEvent::RecoveryReceived:
			if (cfg_.rol != net::Role::Client) { ++ignorados_; break; }
			if (puertas_) sincroPuertas_.ApplyRecovery(*puertas_, e.recovery);
			vista_.ApplyRecovery(e.recovery);
			posVisual_ = vista_.pos;
			break;
		case net::NetEvent::GameEvent:
			if (cfg_.rol == net::Role::Host) ProcessHost(e, ahora, poses); else ProcessClient(e);
			break;
		}
	}

	void NetworkGame::ProcessHost(const net::NetEvent& e, double ahora, const std::map<net::PeerId, net::PoseEntry>& poses)
	{
		const net::EventMsg& ev = e.event;
		glm::vec3 cabeza; const bool hay = HeadPose(e.peer, poses, cabeza);
		RequestResult r = RequestResult::Invalid;
		switch (ev.eventType)
		{
		case kEvPuertaSolicitud:
			if (ev.payload.empty() && puertas_) r = sincroPuertas_.HostHandleRequest(*puertas_, ev.targetId, hay ? &cabeza : nullptr);
			break;
		case kEvPropSolicitar:
			if (ev.payload.empty()) r = arbitro_.RequestToggle(ev.targetId, e.peer, hay ? &cabeza : nullptr, ahora);
			break;
		case kEvPropLiberar:
			if (ev.payload.empty()) r = arbitro_.ReleaseGpu(ev.targetId, e.peer);
			break;
		case kEvPropMover:
		{
			glm::vec3 p;
			if (DecodeVec3(ev.payload, p)) r = arbitro_.Move(ev.targetId, e.peer, p, hay ? &cabeza : nullptr, ahora);
			break;
		}
		case kEvSolicitarAgarreDinamico:
		{
			glm::vec3 origen, direccion;
			if (ev.targetId != 0 && DecodeInteractionRay(ev.payload, origen, direccion))
				solicitudesFisicas_.push_back({ ev.targetId, e.peer, true, glm::vec3(0.0f), origen, glm::normalize(direccion) });
			else ++ignorados_;
			break;
		}
		case kEvSolicitarSoltarDinamico:
		{
			glm::vec3 speed;
			if (DecodeVec3(ev.payload, speed) && ClampHostThrowSpeed(speed))
				solicitudesFisicas_.push_back({ ev.targetId, e.peer, false, speed });
			else ++ignorados_;
			break;
		}
		case kEvPuzle3EnviarCodigo:
			if (ev.targetId == 0 && IsValidBroomPuzzleCode(ev.payload) && broomPuzzleAuthoritative_ &&
				(broomPuzzleAuthoritative_->flags & 0x02u) != 0 && e.peer != net::kHostPeerId)
				broomPuzzleCodeRequests_.push_back({ e.peer, std::string(ev.payload.begin(), ev.payload.end()) });
			else ++ignorados_;
			return; // Requests are consumed by host gameplay, which validates the lock and publishes a new snapshot.
		case kEvWaterEscapeRequest:
		{
			glm::vec3 origin, direction;
			if (ev.targetId == HashId("obj_water") && e.peer != net::kHostPeerId &&
				waterEscapeRequests_.size() < 8 && DecodeInteractionRay(ev.payload, origin, direction))
				waterEscapeRequests_.push_back({ e.peer, origin, glm::normalize(direction) });
			else ++ignorados_;
			return; // The host gameplay validates ownership, progress, pose and unobstructed target.
		}
		case kEvPuzle1Solicitud:
			if (ev.targetId == 0 && IsValidSlidingPuzzleMoveRequest(ev.payload) && e.peer != net::kHostPeerId)
				slidingPuzzleMoveRequests_.push_back({ e.peer, ev.payload[0] });
			else ++ignorados_;
			return; // The gameplay host validates board adjacency, player range and key state.
		case kEvPuzle2Solicitud:
		{
			const auto previous = chemicalPuzzleRequestTimes_.find(e.peer);
			const bool rateOk = previous == chemicalPuzzleRequestTimes_.end() || ahora - previous->second >= 0.12;
			if (ev.targetId == 0 && IsValidChemicalPuzzleRequest(ev.payload) && e.peer != net::kHostPeerId &&
				chemicalPuzzleAuthoritative_ && rateOk) {
				chemicalPuzzleRequestTimes_[e.peer] = ahora;
				chemicalPuzzleActionRequests_.push_back({ e.peer, ev.payload[0], ev.payload[1] });
			} else ++ignorados_;
			return; // Gameplay validates peer range, ownership and current puzzle state.
		}
		case kEvHirityDialogoSolicitar:
			if (ev.targetId == 0 && IsValidHirityDialogueId(ev.payload) && e.peer != net::kHostPeerId)
				hirityDialogueRequests_.emplace_back(ev.payload.begin(), ev.payload.end());
			else ++ignorados_;
			return; // The app accepts catalog IDs through HiritiDirector before broadcasting them.
		default: break;   // los clientes no dictan estados
		}
		if (r != RequestResult::Applied) ++ignorados_;
	}

	void NetworkGame::ProcessClient(const net::NetEvent& e)
	{
		const net::EventMsg& ev = e.event;
		bool ok = false;
		if (ev.eventType == kEvRelojPartida) {
			RunClockState state;
			ok = ev.targetId == 0 && DecodeRunClockState(ev.payload, state);
			if (ok) { relojRecibido_ = state; hasRunClockSnapshot_ = true; authoritativeRunRunning_ = (state.flags & 1u) != 0; }
		}
		else if (ev.eventType == kEvFaseSesion) {
			SessionPhase phase;
			ok = ev.targetId == 0 && DecodeSessionPhase(ev.payload, phase);
			if (ok) {
				sessionPhase_ = phase; hasSessionPhase_ = true; sessionPhaseReceivedPending_ = true;
				clientSawWaitingPhase_ = clientSawWaitingPhase_ || phase == SessionPhase::Waiting;
			}
		}
		else if (ev.eventType == kEvPuzle3Estado) {
			BroomPuzzleState state;
			ok = ev.targetId == 0 && DecodeBroomPuzzleState(ev.payload, state);
			if (ok) { broomPuzzleReceived_ = state; broomPuzzleReceivedPending_ = true; }
		}
		else if (ev.eventType == kEvPuzle3Narrativa) {
			ok = ev.targetId == 0 && ev.payload.size() == 1 && (ev.payload[0] == 1 || ev.payload[0] == 2);
			if (ok) broomPuzzleNarrativeEvents_.push_back(ev.payload[0]);
		}
		else if (ev.eventType == kEvHirityEstado) {
			HirityPresentationState state;
			ok = ev.targetId == 0 && DecodeHirityPresentationState(ev.payload, state);
			if (ok) { hirityPresentationReceived_ = state; hirityPresentationReceivedPending_ = true; }
		}
		else if (ev.eventType == kEvHirityDialogo || ev.eventType == kEvHirityDialogoSolicitar) {
			ok = ev.eventType == kEvHirityDialogo && ev.targetId == 0 && IsValidHirityDialogueId(ev.payload);
			if (ok) hirityDialoguesReceived_.emplace_back(ev.payload.begin(), ev.payload.end());
		}
		else if (ev.eventType == kEvPulsoCorduraPuzle) {
			ok = ev.targetId == 0 && ev.payload.size() == 1 && ev.payload[0] > 0 && ev.payload[0] < 4;
			if (ok) puzzleSanityPulsesReceived_.push_back(ev.payload[0]);
		}
		else if (ev.eventType == kEvPuzle1Estado) {
			SlidingPuzzleState state;
			ok = ev.targetId == 0 && DecodeSlidingPuzzleState(ev.payload, state);
			if (ok) { slidingPuzzleReceived_ = state; slidingPuzzleReceivedPending_ = true; }
		}
		else if (ev.eventType == kEvPuzle2Estado) {
			ChemicalPuzzleState state;
			ok = ev.targetId == 0 && DecodeChemicalPuzzleState(ev.payload, state);
			if (ok) { chemicalPuzzleReceived_ = state; chemicalPuzzleReceivedPending_ = true; }
		}
		else if (ev.eventType == kEvPuertaEstado) ok = puertas_ && sincroPuertas_.ApplyState(*puertas_, ev.targetId, ev.payload);
		else if (ev.eventType == kEvPropEstado && ev.targetId == kObjetoPrueba && cfg_.cuboPrueba) ok = vista_.ApplyState(ev.payload);
		else if (ev.eventType == kEvEstadoObjetoEscena)
		{
			SceneObjectState estado;
			ok = DecodeSceneObjectState(ev.targetId, ev.payload, estado);
			if (ok) estadosRecibidos_.push_back(estado);
		}
		else if (ev.eventType == kEvPropiedadDinamica && ev.payload.size() == 2)
		{
			const auto propietario = static_cast<net::PeerId>(ev.payload[0] | (uint16_t(ev.payload[1]) << 8));
			if (propietario == kSinDueno || propietario <= net::kMaxPeerId)
			{ propietariosDinamicos_[ev.targetId] = propietario; ok = true; }
		}
		else if (ev.eventType == kEvEstadoFisicoFinal)
		{
			net::DynamicStateEntry estado;
			ok = DecodePhysicsState(ev.targetId, ev.payload, estado);
			if (ok)
			{
				estadosFisicosFiables_.push_back(estado);
				propietariosDinamicos_[estado.objectId] = estado.owner;
			}
		}
		if (!ok) ++ignorados_;
	}

	void NetworkGame::BroadcastFromHost(double ahora)
	{
		if (!relojAutoritativo_.empty() && (ahora - ultimoReloj_ >= 0.25)) {
			OutputEvent reloj; reloj.tipo = kEvRelojPartida; reloj.payload = relojAutoritativo_;
			if (Enqueue(reloj)) ultimoReloj_ = ahora;
		}
		std::vector<OutputEvent> salida;
		if (puertas_) sincroPuertas_.HostDetectChanges(*puertas_, salida);
		arbitro_.Tick(ahora);
		for (uint32_t id : arbitro_.TakeChanges())
			if (const SharedObject* o = arbitro_.Buscar(id))
			{
				if (id == kObjetoPrueba && cfg_.cuboPrueba) { vista_.conocido = true; vista_.dueno = o->dueno; vista_.pos = o->pos; }
				salida.push_back(ObjectStateEvent(*o));
			}
		if (!salida.empty()) recuperacionSucia_ = true;
		for (const auto& ev : salida) Enqueue(ev);

		if (recuperacionSucia_)
		{
			std::vector<net::StateEntry> r;
			arbitro_.RecoveryState(r);   // primero: el limite de 64 entradas nunca debe recortarlo
			if (puertas_) sincroPuertas_.RecoveryState(*puertas_, r);
			if (r.size() > net::kMaxRecoveryEntries) r.resize(net::kMaxRecoveryEntries);
			bool igual = r.size() == recuperacionEnviada_.size();
			for (size_t i = 0; igual && i < r.size(); ++i) igual = r[i].objectId == recuperacionEnviada_[i].objectId && r[i].value == recuperacionEnviada_[i].value;
			if (!igual) { servicio_->SetRecoveryState(r); recuperacionEnviada_ = r; }
			recuperacionSucia_ = false;
		}
	}

	bool NetworkGame::InterceptDoor(size_t idx)
	{
		if (!IsClient() || fase_ == NetworkPhase::Error) return false;   // offline o host: la alterna el llamante
		if (fase_ == NetworkPhase::Active && sincroPuertas_.IsOnline(idx)) Enqueue(DoorSync::PendingRequest(sincroPuertas_.NetworkId(idx)));
		return true;   // el cliente jamas cambia la puerta por su cuenta: espera el estado del host
	}

	glm::vec3 NetworkGame::ObjectVisualPosition() const { return OwnsObject() ? destinoAcarreo_ : posVisual_; }

	bool NetworkGame::ToggleAnimatedObject(const glm::vec3& origen, const glm::vec3& dir, double ahora)
	{
		if (fase_ != NetworkPhase::Active || !vista_.conocido) return false;
		const bool host = cfg_.rol == net::Role::Host;
		glm::vec3 cabeza(0.0f); const bool hay = hayPoseLocal_;
		if (hay) cabeza = PositionOfPose(poseLocal_.head);
		if (OwnsObject())
		{
			if (host) arbitro_.ReleaseGpu(kObjetoPrueba, net::kHostPeerId);
			else { OutputEvent e; e.tipo = kEvPropLiberar; e.objetivo = kObjetoPrueba; Enqueue(e); }
			return true;
		}
		if (!RayHitsSphere(origen, dir, vista_.pos, 0.35f, OwnershipArbiter::kAlcance - 0.5f)) return false;
		if (host) arbitro_.RequestToggle(kObjetoPrueba, net::kHostPeerId, hay ? &cabeza : nullptr, ahora);
		else { OutputEvent e; e.tipo = kEvPropSolicitar; e.objetivo = kObjetoPrueba; Enqueue(e); }
		return true;
	}

	void NetworkGame::UpdateCarry(const glm::vec3& origen, const glm::vec3& dir, double ahora)
	{
		if (fase_ != NetworkPhase::Active || !OwnsObject() || !(glm::length(dir) > 1e-6f)) return;
		const glm::vec3 destino = origen + glm::normalize(dir) * 1.5f;
		if (!IsValidCoordinate(destino)) return;
		destinoAcarreo_ = destino;
		const double desde = ahora - ultimoAcarreo_;
		if (desde < 0.05 || (glm::distance(destino, ultimoPosAcarreo_) < 0.01f && desde < 3.0)) return;   // 20 Hz max + latido cada 3 s
		ultimoAcarreo_ = ahora; ultimoPosAcarreo_ = destino;
		if (cfg_.rol == net::Role::Host)
		{
			const glm::vec3 cabeza = hayPoseLocal_ ? PositionOfPose(poseLocal_.head) : origen;
			arbitro_.Move(kObjetoPrueba, net::kHostPeerId, destino, &cabeza, ahora);
		}
		else { OutputEvent e; e.tipo = kEvPropMover; e.objetivo = kObjetoPrueba; e.payload = EncodeVec3(destino); Enqueue(e); }
	}

	std::vector<net::PoseEntry> NetworkGame::RemotePlayersToDraw(double ahora) const
	{
		std::vector<net::PoseEntry> v;
		if (fase_ != NetworkPhase::Active) return v;
		for (net::PeerId p : interp_.Peers())
		{
			net::PoseEntry pe;
			if (p != LocalPeerId() && interp_.SampleAt(p, ahora, pe)) v.push_back(pe);
		}
		return v;
	}

	NetworkDiagnostics NetworkGame::GetDiagnosticInfo() const
	{
		NetworkDiagnostics d; d.fase = fase_; d.escena = escena_; d.mensaje = mensaje_;
		d.modo = cfg_.rol == net::Role::Host ? "Host" : (cfg_.rol == net::Role::Client ? "Cliente" : "Offline");
		d.endpoint = cfg_.rol == net::Role::Host ? "0.0.0.0" : cfg_.host;
		d.puerto = cfg_.puerto;
		if (fase_ == NetworkPhase::Offline) { d.modo = "Offline"; d.estado = "Sin red"; return d; }
		switch (fase_)
		{
		case NetworkPhase::Starting: d.estado = "Iniciando..."; break;
		case NetworkPhase::Error: d.estado = "Error (offline)"; break;
		default:
			switch (servicio_ ? servicio_->State() : net::ConnectionState::Idle)
			{
			case net::ConnectionState::Connecting: d.estado = "Conectando..."; break;
			case net::ConnectionState::Connected: d.estado = cfg_.rol == net::Role::Host ? "Escuchando" : "Conectado"; break;
			case net::ConnectionState::Disconnected: d.estado = "Desconectado"; break;
			case net::ConnectionState::Rejected: d.estado = "Rechazado"; break;
			default: d.estado = "Inactivo"; break;
			}
		}
		if (servicio_) { d.peerLocal = servicio_->LocalPeer(); d.eventosDescartados = servicio_->DroppedEvents(); }
		d.remotos = interp_.Count(); d.eventosIgnorados = ignorados_; d.puertasEnRed = sincroPuertas_.Count();
		return d;
	}
}
