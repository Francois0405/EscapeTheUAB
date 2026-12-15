// NetJuegoTests.cpp
// Adaptador de red del juego (EntornVGI/NetJuego*.h): configuracion, poses PC/OpenXR (Z arriba), interpolacion,
// puertas con el host como autoridad, propiedad temporal del objeto compartido, offline sin ENet ni hilos.
// Usa un transporte en memoria: sin sockets, sin ENet, sin OpenGL, sin Bullet, sin visor.
#include "src/networking/replication/NetGame.h"
#include "src/gameplay/interaction/ThrowCharge.h"
#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/physics/PhysicsWorld.h"
#include "src/networking/replication/Game/RemotePhysicsTimeline.h"
#include "src/networking/replication/Game/HostPhysicsPublication.h"
#include "src/networking/replication/Game/SceneNetworkState.h"
#include "src/networking/session/SessionRules.h"

#include <functional>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <sstream>
#include <thread>

using namespace netgame;

namespace
{
	int fallos = 0;
	void ok(bool c, const char* caso) { if (!c) { std::cerr << "FALLO: " << caso << '\n'; ++fallos; } }
	bool cerca(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
	bool cerca(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) { return glm::distance(a, b) <= eps; }

	using namespace net;
	// ---- Transporte en memoria (thread-safe) ----
	struct Inbox { std::mutex m; std::deque<TransportEvent> q; };
	struct Hub
	{
		Inbox host; std::map<LinkId, std::shared_ptr<Inbox>> clients;
		std::mutex m; LinkId next = 1;
	};
	void Push(Inbox& i, TransportEvent e) { std::lock_guard<std::mutex> l(i.m); i.q.push_back(std::move(e)); }
	void Drain(Inbox& i, std::vector<TransportEvent>& out, int timeoutMs)
	{
		for (int t = 0; t <= timeoutMs; ++t)
		{
			{ std::lock_guard<std::mutex> l(i.m); if (!i.q.empty()) { for (auto& e : i.q) out.push_back(std::move(e)); i.q.clear(); return; } }
			if (timeoutMs == 0) return;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}
	class HostEnd : public ITransport
	{
	public:
		explicit HostEnd(std::shared_ptr<Hub> h) : hub(h) {}
		bool Start() override { return true; }
		void Stop() override {}
		void Poll(std::vector<TransportEvent>& o, int t) override { Drain(hub->host, o, t); }
		void Send(LinkId l, uint8_t ch, bool, const std::vector<uint8_t>& d) override
		{
			std::shared_ptr<Inbox> c; { std::lock_guard<std::mutex> g(hub->m); auto it = hub->clients.find(l); if (it == hub->clients.end()) return; c = it->second; }
			TransportEvent e; e.kind = TransportEvent::Received; e.link = l; e.channel = ch; e.data = d; Push(*c, std::move(e));
		}
		void Broadcast(uint8_t ch, bool r, const std::vector<uint8_t>& d) override { std::vector<LinkId> ids; { std::lock_guard<std::mutex> g(hub->m); for (auto& kv : hub->clients) ids.push_back(kv.first); } for (auto id : ids) Send(id, ch, r, d); }
		void Disconnect(LinkId l) override
		{
			std::shared_ptr<Inbox> c; { std::lock_guard<std::mutex> g(hub->m); auto it = hub->clients.find(l); if (it == hub->clients.end()) return; c = it->second; hub->clients.erase(it); }
			TransportEvent e; e.kind = TransportEvent::Disconnected; e.link = l; Push(*c, e);
		}
		std::shared_ptr<Hub> hub;
	};
	class ClientEnd : public ITransport
	{
	public:
		explicit ClientEnd(std::shared_ptr<Hub> h) : hub(h), inbox(std::make_shared<Inbox>()) {}
		bool Start() override
		{
			{ std::lock_guard<std::mutex> g(hub->m); link = hub->next++; hub->clients[link] = inbox; }
			TransportEvent e; e.kind = TransportEvent::Connected; e.link = link;
			Push(*inbox, e); Push(hub->host, e);
			return true;
		}
		void Stop() override { Disconnect(link); }
		void Poll(std::vector<TransportEvent>& o, int t) override { Drain(*inbox, o, t); }
		void Send(LinkId, uint8_t ch, bool, const std::vector<uint8_t>& d) override
		{ TransportEvent e; e.kind = TransportEvent::Received; e.link = link; e.channel = ch; e.data = d; Push(hub->host, std::move(e)); }
		void Broadcast(uint8_t ch, bool r, const std::vector<uint8_t>& d) override { Send(link, ch, r, d); }
		void Disconnect(LinkId) override
		{
			bool had; { std::lock_guard<std::mutex> g(hub->m); had = hub->clients.erase(link) > 0; }
			if (had) { TransportEvent e; e.kind = TransportEvent::Disconnected; e.link = link; Push(hub->host, e); Push(*inbox, e); }
		}
		std::shared_ptr<Hub> hub; std::shared_ptr<Inbox> inbox; LinkId link = 0;
	};

	// Como ENet: al parar, el host desconecta a todos sus clientes.
	class HostEndRealista : public HostEnd
	{
	public:
		using HostEnd::HostEnd;
		void Stop() override
		{
			std::vector<LinkId> ids; { std::lock_guard<std::mutex> g(hub->m); for (auto& kv : hub->clients) ids.push_back(kv.first); }
			for (auto id : ids) Disconnect(id);
		}
	};
	// ---- puertas simuladas ----
	struct PuertaFalsa { std::string id; bool abierta = false; glm::vec3 punto{ 0 }; };
	class PuertasFalsas : public ISceneDoors
	{
	public:
		std::vector<PuertaFalsa> v;
		size_t Count() const override { return v.size(); }
		std::string Id(size_t i) const override { return v[i].id; }
		bool IsOpen(size_t i) const override { return v[i].abierta; }
		void SetOpen(size_t i, bool a) override { v[i].abierta = a; }
		glm::vec3 Point(size_t i) const override { return v[i].punto; }
		std::function<bool(size_t)> candado;   // host: false = bloqueada (falta la llave)
		int consultas = 0;
		bool MayOpen(size_t i) override { ++consultas; return !candado || candado(i); }
	};
	std::unique_ptr<PuertasFalsas> NuevasPuertas()
	{
		auto p = std::make_unique<PuertasFalsas>();
		p->v.push_back({ "puerta_entrada", false, glm::vec3(0, 2, 1) });
		p->v.push_back({ "puerta_lab", false, glm::vec3(30, 2, 1) });
		return p;
	}

	PoseEntry PoseEn(const glm::vec3& cabeza, const glm::vec3& adelante = glm::vec3(0, 1, 0))
	{
		PoseEntry p; PoseFromDesktop(cabeza, adelante, p); return p;
	}

	double Reloj() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

	struct TestNode
	{
		std::unique_ptr<NetworkGame> red; std::unique_ptr<PuertasFalsas> puertas; PoseEntry pose;
		void Paso() { red->Update(Reloj(), &pose); }
	};
	template <class F> bool Esperar(std::vector<TestNode*> nodos, F cond, double seg = 5.0)
	{
		const double fin = Reloj() + seg;
		while (Reloj() < fin)
		{
			for (auto* n : nodos) n->Paso();
			if (cond()) return true;
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		return false;
	}

	std::unique_ptr<TestNode> Create(std::shared_ptr<Hub> hub, Role rol, const std::string& escena, const glm::vec3& cabeza, int* llamadasFabrica = nullptr)
	{
		auto n = std::make_unique<TestNode>();
		n->puertas = NuevasPuertas(); n->pose = PoseEn(cabeza);
		n->red = std::make_unique<NetworkGame>([hub, llamadasFabrica](const NetworkConfig& c) -> std::unique_ptr<ITransport>
		{
			if (llamadasFabrica) ++*llamadasFabrica;
			if (c.rol == Role::Host) return std::make_unique<HostEndRealista>(hub);
			return std::make_unique<ClientEnd>(hub);
		});
		NetworkConfig cfg; cfg.rol = rol; cfg.nombre = rol == Role::Host ? "host" : "cliente";
		cfg.cuboPrueba = true; // the ownership/replication cases use the debug cube
		ok(n->red->Start(cfg, escena, n->puertas.get(), glm::vec3(0, 1, 1)), "Iniciar acepta la configuracion");
		return n;
	}
}

// Piezas escondidas del puzle 1 en LAN: el host valida y todos, incluido quien llega tarde, ven lo mismo.
namespace
{
	struct PuzzlePeer
	{
		std::unique_ptr<TestNode> node;
		physics::PhysicsWorld world;
		std::unique_ptr<physics::PhysicsScene> scene;
		std::vector<SceneObject> objects;
		std::unique_ptr<SlidingPuzzleObj> puzzle;
		glb::AnimatedScene animated;
		std::unique_ptr<GlbDoors> doors;
		game::interaction::InteractionTarget target;
		bool charging = false;
		float chargeSeconds = 0.0f;
		const bool debugPanels = false;

		void Sync()
		{
			const game::interaction::InteractionContext context{
				objects, puzzle.get(), nullptr, scene, world, *node->red, animated, doors, target, charging, chargeSeconds,
				debugPanels, [] { return true; }, [] { return false; }, [] { return false; },
				[](glm::vec3&, glm::vec3&) {}, [] { return 0.0; },
				[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
				[] {}, [](float) {}
			};
			game::interaction::UpdateSlidingPuzzleNetwork(context);
		}
	};

	const glm::vec3 kCopy6(1.0f, 0.0f, 1.0f), kCopy14(-1.0f, 0.0f, 1.0f);

	std::vector<SceneObject> PuzzleObjects()
	{
		std::vector<SceneObject> objects;
		const auto add = [&](const std::string& id, const glm::vec3& position, bool body) {
			SceneObject object;
			object.id = id;
			object.position = position;
			object.eulerRotation = glm::vec3(0.0f);
			object.escala = glm::vec3(1.0f);
			if (body) {
				object.fisica.presente = true;
				object.fisica.tipo = physics::BodyType::Dynamic;
				object.fisica.forma = physics::BodyShape::Box;
				object.fisica.halfExtents = glm::vec3(0.05f);
				object.fisica.masa = 0.25f;
			}
			objects.push_back(object);
		};
		add("obj_tauler", { 0.0f, 3.0f, 1.0f }, false);
		for (int piece = 1; piece <= 15; ++piece) add("obj_pieza" + std::to_string(piece), { 5.0f + piece, 0.0f, 1.0f }, true);
		add("obj_pieza6_copy", kCopy6, true);
		add("obj_pieza14_copy", kCopy14, true);
		return objects;
	}

	std::unique_ptr<PuzzlePeer> MakePuzzlePeer(std::shared_ptr<Hub> hub, Role role, const glm::vec3& head)
	{
		auto peer = std::make_unique<PuzzlePeer>();
		peer->node = Create(hub, role, "puzzle1", head);
		peer->objects = PuzzleObjects();
		peer->scene = std::make_unique<physics::PhysicsScene>(peer->world);
		std::string error;
		ok(peer->scene->Create(peer->objects, peer->animated, {}, error, role == Role::Host), "crea la fisica del puzle");
		peer->puzzle = std::make_unique<SlidingPuzzleObj>(peer->objects, *peer->scene);
		ok(peer->puzzle->iniciar(&error), "inicia el puzle en cada jugador");
		return peer;
	}

	template <class F> bool SyncUntil(const std::vector<PuzzlePeer*>& peers, F condition, double seconds = 5.0)
	{
		const double end = Reloj() + seconds;
		while (Reloj() < end) {
			for (auto* peer : peers) { peer->node->Paso(); peer->Sync(); }
			if (condition()) return true;
			std::this_thread::sleep_for(std::chrono::milliseconds(2));
		}
		return false;
	}

	void TestHiddenPiecesOverLan()
	{
		constexpr int kReal6 = 6, kReal14 = 14, kCopyIndex6 = 16, kCopyIndex14 = 17;
		auto hub = std::make_shared<Hub>();
		auto host = MakePuzzlePeer(hub, Role::Host, { 0.0f, 0.0f, 1.7f });
		auto c1 = MakePuzzlePeer(hub, Role::Client, { 0.0f, 1.5f, 1.7f });   // alcanza copias y tablero
		auto c2 = MakePuzzlePeer(hub, Role::Client, { 1.0f, -0.6f, 1.7f });
		std::vector<PuzzlePeer*> all = { host.get(), c1.get(), c2.get() };
		ok(SyncUntil(all, [&] {
			PoseEntry a, b;
			return host->node->red->PoseOfPeer(c1->node->red->LocalPeerId(), a) &&
				host->node->red->PoseOfPeer(c2->node->red->LocalPeerId(), b);
		}), "host conoce las poses de los dos clientes");

		std::ostringstream rejected;
		auto* previous = std::cerr.rdbuf(rejected.rdbuf());
		const auto rejections = [&] {
			const std::string text = rejected.str();
			std::size_t count = 0, at = 0;
			while ((at = text.find("Rejected sliding-puzzle request", at)) != std::string::npos) { ++count; ++at; }
			return count;
		};
		// Los dos clientes piden la misma pieza antes de que el host procese nada.
		const bool sent = c1->node->red->RequestSlidingPuzzleMove(kSlidingRequestHiddenPiece6) &&
			c2->node->red->RequestSlidingPuzzleMove(kSlidingRequestHiddenPiece6);
		const bool resolved = SyncUntil(all, [&] { return rejections() == 1; });
		const bool once = host->puzzle->piezasEncontradas() == 1;
		const bool converged = SyncUntil(all, [&] {
			return c1->puzzle->piezasEncontradas() == 1 && c2->puzzle->piezasEncontradas() == 1; });
		const bool boardShown = c1->scene->IsObjectEnabled(kReal6) && c2->scene->IsObjectEnabled(kReal6) &&
			!c1->scene->IsObjectEnabled(kReal14);
		const bool animating = c1->scene->IsObjectEnabled(kCopyIndex6);
		c1->puzzle->actualizar(1.0f);
		const bool removed = !c1->scene->IsObjectEnabled(kCopyIndex6);

		// Fuera de alcance: la segunda pieza esta lejos de c2.
		c2->node->pose = PoseEn({ 40.0f, 40.0f, 1.7f });
		SyncUntil(all, [&] {
			PoseEntry pose;
			return host->node->red->PoseOfPeer(c2->node->red->LocalPeerId(), pose) && PositionOfPose(pose.head).x > 30.0f;
		});
		c2->node->red->RequestSlidingPuzzleMove(kSlidingRequestHiddenPiece14);
		const bool farRejected = SyncUntil(all, [&] { return rejections() == 2; }) && host->puzzle->piezasEncontradas() == 1;
		// Tablero bloqueado: ni pidiendo una pieza adyacente al hueco.
		c1->node->red->RequestSlidingPuzzleMove(10);
		const auto tiles = host->puzzle->estado().tiles;
		const bool lockedRejected = SyncUntil(all, [&] { return rejections() == 3; }) && host->puzzle->estado().tiles == tiles;
		c1->node->red->RequestSlidingPuzzleMove(kSlidingRequestHiddenPiece14);
		const bool both = SyncUntil(all, [&] {
			return host->puzzle->todasLasPiezasEncontradas() && c1->puzzle->todasLasPiezasEncontradas() &&
				c2->puzzle->todasLasPiezasEncontradas(); });

		auto late = MakePuzzlePeer(hub, Role::Client, { 0.0f, -1.0f, 1.7f });
		all.push_back(late.get());
		const bool lateOk = SyncUntil(all, [&] { return late->puzzle->todasLasPiezasEncontradas(); }) &&
			late->scene->IsObjectEnabled(kReal6) && late->scene->IsObjectEnabled(kReal14) &&
			!late->scene->IsObjectEnabled(kCopyIndex6) && !late->scene->IsObjectEnabled(kCopyIndex14);

		c1->node->red->RequestSlidingPuzzleMove(10);
		const bool moved = SyncUntil(all, [&] { return late->puzzle->estado().tiles != tiles; }) &&
			late->puzzle->estado().tiles == host->puzzle->estado().tiles;
		std::cerr.rdbuf(previous);

		ok(sent && resolved && once, "recogida simultanea: el host la acepta una sola vez");
		ok(converged && boardShown, "todos ven la pieza en el tablero");
		ok(animating && removed, "el cliente anima la desaparicion de la copia");
		ok(farRejected, "el host rechaza recoger fuera de alcance");
		ok(lockedRejected, "el host rechaza mover con el tablero bloqueado");
		ok(both, "las dos piezas quedan sincronizadas");
		ok(lateOk, "cliente tardio recibe las piezas ya encontradas sin animacion");
		ok(moved, "con las dos piezas el tablero compartido se mueve");
	}
}

int main()
{
	TestHiddenPiecesOverLan();
	{
		std::vector<uint8_t> phaseBytes = EncodeSessionPhase(SessionPhase::Waiting);
		SessionPhase phase = SessionPhase::Finished;
		ok(phaseBytes == std::vector<uint8_t>{ 0 } && DecodeSessionPhase(phaseBytes, phase) && phase == SessionPhase::Waiting,
			"la fase de sala se serializa como snapshot versionado de un byte");
		for (const auto expected : { SessionPhase::Intro, SessionPhase::Active, SessionPhase::Finished }) {
			phaseBytes = EncodeSessionPhase(expected);
			ok(DecodeSessionPhase(phaseBytes, phase) && phase == expected, "la fase de sesión completa conserva su valor");
		}
		ok(!DecodeSessionPhase({}, phase) && !DecodeSessionPhase({ 4 }, phase) && EncodeSessionPhase(static_cast<SessionPhase>(4)).empty(),
			"la fase de sesión rechaza payloads truncados o desconocidos");
	}
	{
		auto hub = std::make_shared<Hub>();
		auto host = Create(hub, Role::Host, "demo", glm::vec3(0, 0, 1));
		auto initial = Create(hub, Role::Client, "demo", glm::vec3(0, 0, 1));
		bool sawWaiting = false;
		Esperar({ host.get(), initial.get() }, [&] {
			SessionPhase phase;
			if (initial->red->TakeSessionPhase(phase) && phase == SessionPhase::Waiting) sawWaiting = true;
			return sawWaiting;
		});
		ok(sawWaiting && initial->red->JoinedWhileWaiting(), "el jugador inicial recibe el snapshot de sala de espera");
		ok(host->red->PublishSessionPhase(SessionPhase::Intro), "el host avanza a introducción");
		bool sawIntro = false;
		Esperar({ host.get(), initial.get() }, [&] {
			SessionPhase phase;
			if (initial->red->TakeSessionPhase(phase) && phase == SessionPhase::Intro) sawIntro = true;
			return sawIntro;
		});
		ok(sawIntro && initial->red->JoinedWhileWaiting(), "el jugador inicial conserva permiso de introducción local");
		auto late = Create(hub, Role::Client, "demo", glm::vec3(0, 0, 1));
		bool lateSawIntro = false;
		Esperar({ host.get(), late.get() }, [&] {
			SessionPhase phase;
			if (late->red->TakeSessionPhase(phase) && phase == SessionPhase::Intro) lateSawIntro = true;
			return lateSawIntro;
		});
		ok(lateSawIntro && !late->red->JoinedWhileWaiting(), "el cliente tardío recupera fase actual sin repetir introducción");
		ok(host->red->PublishSessionPhase(SessionPhase::Active), "solo el host puede iniciar la fase activa");
		bool lateSawActive = false;
		Esperar({ host.get(), initial.get(), late.get() }, [&] {
			SessionPhase phase;
			if (late->red->TakeSessionPhase(phase) && phase == SessionPhase::Active) lateSawActive = true;
			return lateSawActive;
		});
		ok(lateSawActive && late->red->CurrentSessionPhase() == SessionPhase::Active,
			"la transición autoritativa a partida activa llega al cliente tardío");
		const uint32_t waterId = HashId("obj_water");
		const glm::vec3 rayOrigin(0.0f, 0.0f, 1.5f), rayDirection(0.0f, 1.0f, 0.0f);
		ok(!initial->red->RequestWaterEscape(rayOrigin, rayDirection),
			"un cliente sin propiedad del vaso no puede solicitar la victoria");
		host->red->PublishRunClock(1000u, true, false, 0);
		host->red->SetDynamicOwner(waterId, initial->red->LocalPeerId());
		Esperar({ host.get(), initial.get() }, [&] {
			RunClockState clock;
			initial->red->TakeRunClock(clock);
			return initial->red->MayControlWorld() &&
				initial->red->DynamicObjectOfPeer(initial->red->LocalPeerId()) == waterId;
		});
		ok(!initial->red->RequestWaterEscape(rayOrigin, glm::vec3(0.0f)) &&
			initial->red->RequestWaterEscape(rayOrigin, rayDirection),
			"solo un rayo válido del propietario del vaso se envía al host");
		std::vector<NetworkGame::WaterEscapeRequest> waterRequests;
		Esperar({ host.get(), initial.get() }, [&] {
			host->red->TakeWaterEscapeRequests(waterRequests);
			return !waterRequests.empty();
		});
		ok(waterRequests.size() == 1 && waterRequests[0].peer == initial->red->LocalPeerId() &&
			cerca(waterRequests[0].origin, rayOrigin) && cerca(waterRequests[0].direction, rayDirection),
			"el host recibe una solicitud identificada y el rayo completo; aún debe validar progreso, pose y objetivo");
		host->red->PublishRunClock(1000u, false, true, 1);
		Esperar({ host.get(), initial.get() }, [&] {
			RunClockState clock;
			return initial->red->TakeRunClock(clock) && (clock.flags & 2u) != 0;
		});
		ok(!initial->red->RequestWaterEscape(rayOrigin, rayDirection),
			"el cliente no solicita otra victoria tras el resultado autoritativo");
	}
	{
		auto bytes = EncodeRunClockState(0x12345678u, true, false, 0);
		RunClockState state;
		ok(bytes.size() == 5 && DecodeRunClockState(bytes, state) && state.elapsedMs == 0x12345678u && (state.flags & 1),
			"el snapshot de reloj replica milisegundos y estado de ejecución");
		bytes = EncodeRunClockState(600000u, false, true, 2);
		ok(DecodeRunClockState(bytes, state) && state.elapsedMs == 600000u && state.flags == 10,
			"el snapshot terminal replica resultado compartido");
		ok(!DecodeRunClockState({ 0, 0, 0, 0, 0xF0 }, state) && EncodeRunClockState(0, true, true, 0).empty(),
			"el snapshot de reloj rechaza flags reservados y estados contradictorios");
		ok(ClientMayControlWorld(false, false, false) && !ClientMayControlWorld(true, false, true) &&
			!ClientMayControlWorld(true, true, false) && ClientMayControlWorld(true, true, true),
			"cliente queda en espera hasta recibir el inicio autoritativo del host");
		BroomPuzzleState broom{ 1000, 0x03u, 2 }, broomDecoded;
		const auto broomBytes = EncodeBroomPuzzleState(broom);
		ok(DecodeBroomPuzzleState(broomBytes, broomDecoded) && broomDecoded.cleanPermille == 1000 &&
			broomDecoded.flags == 0x03u && broomDecoded.failedAttempts == 2,
			"snapshot de puzle 3 conserva progreso, revelacion y fallos");
		ok(!DecodeBroomPuzzleState({ 0xE9, 0x03, 0x02, 0 }, broomDecoded) &&
			!DecodeBroomPuzzleState({ 1, 0, 0x20, 0 }, broomDecoded) &&
			!DecodeBroomPuzzleState({ 1, 0, 0x02, 0 }, broomDecoded),
			"snapshot de puzle 3 rechaza progreso fuera de rango, flags desconocidos y revelacion prematura");
		ok(DecodeBroomPuzzleState({ 0xE8, 0x03, 0x27, 0 }, broomDecoded) && (broomDecoded.flags & 0x20u) != 0 &&
			!DecodeBroomPuzzleState({ 0xE8, 0x03, 0x22, 0 }, broomDecoded) &&
			!DecodeBroomPuzzleState({ 0xE8, 0x03, 0x47, 0 }, broomDecoded),
			"V7.5: el vaso guardado (bit 5) solo es valido con la caja resuelta y no hay mas flags");
		netgame::SlidingPuzzleState sliding, slidingDecoded;
		const auto slidingBytes = netgame::EncodeSlidingPuzzleState(sliding);
		ok(slidingBytes.size() == 17 && netgame::DecodeSlidingPuzzleState(slidingBytes, slidingDecoded) &&
			slidingDecoded.tiles == sliding.tiles && slidingDecoded.flags == 0,
			"snapshot del puzle deslizante conserva una permutacion valida y flags de recompensa");
		auto invalidSliding = sliding;
		invalidSliding.tiles[0] = invalidSliding.tiles[1];
		ok(netgame::EncodeSlidingPuzzleState(invalidSliding).empty() &&
			!netgame::DecodeSlidingPuzzleState(std::vector<uint8_t>(16, 0), slidingDecoded) &&
			!netgame::IsValidSlidingPuzzleMoveRequest({ 18 }) && netgame::IsValidSlidingPuzzleMoveRequest({ 0 }) &&
			netgame::IsValidSlidingPuzzleMoveRequest({ netgame::kSlidingRequestHiddenPiece6 }) &&
			netgame::IsValidSlidingPuzzleMoveRequest({ netgame::kSlidingRequestHiddenPiece14 }),
			"snapshot y solicitudes del puzle deslizante rechazan permutaciones y acciones invalidas");
		{
			netgame::SlidingPuzzleState lock, decoded;
			lock.flags = 0x04;
			ok(netgame::EncodeSlidingPuzzleState(lock).empty(), "no hay puerta desbloqueada sin llave recogida");
			lock.flags = 0x06;
			ok(netgame::EncodeSlidingPuzzleState(lock).empty(), "no hay recompensa sin las dos piezas escondidas");
			lock.flags = 0x1E;
			ok(netgame::DecodeSlidingPuzzleState(netgame::EncodeSlidingPuzzleState(lock), decoded) && decoded.flags == 0x1E,
				"llave recogida y puerta desbloqueada es un estado valido y viaja intacto");
			lock.flags = 0x3E;
			ok(netgame::EncodeSlidingPuzzleState(lock).empty(), "bits de flags no definidos siguen rechazados");
			lock.flags = 0x1D;
			ok(netgame::EncodeSlidingPuzzleState(lock).empty(), "llave disponible y puerta desbloqueada a la vez es invalido");
			lock.flags = 0x1E; lock.tiles[0] = 2; lock.tiles[1] = 1;
			ok(netgame::EncodeSlidingPuzzleState(lock).empty(), "recompensa y puerta exigen el tablero resuelto");
		}
		ok(IsValidBroomPuzzleCode({ '4', '6', '9', '5' }) && !IsValidBroomPuzzleCode({ '4', '6', '9', 0 }),
			"solicitud de codigo acepta solo cuatro digitos ASCII");
		HirityPresentationState hirity{ 1u, 12u, 3u }, hirityDecoded;
		const auto hirityBytes = EncodeHirityPresentationState(hirity);
		ok(DecodeHirityPresentationState(hirityBytes, hirityDecoded) && hirityDecoded.flags == 1u &&
			hirityDecoded.faceVariant == 12u && hirityDecoded.gazeTargetPeer == 3u &&
			!DecodeHirityPresentationState({ 0, 13, 0, 0 }, hirityDecoded),
			"snapshot de Hirity valida descubrimiento, expresion y objetivo de mirada");
		ok(IsValidHirityDialogueId({ 'p','u','z','z','l','e','3','.','s','o','l','v','e','d' }) &&
			!IsValidHirityDialogueId({ 'x',';','r','m' }), "IDs de diálogo de Hirity rechazan payloads arbitrarios");
		ChemicalPuzzleState chemical, chemicalDecoded;
		chemical.doses = { 2, 3, 1, 4, 2, 4 }; chemical.result = 1; chemical.flags = 1;
		const auto chemicalBytes = EncodeChemicalPuzzleState(chemical);
		ok(chemicalBytes.size() == 14 && DecodeChemicalPuzzleState(chemicalBytes, chemicalDecoded) &&
			chemicalDecoded.doses == chemical.doses && chemicalDecoded.result == 1 && chemicalDecoded.flags == 1,
			"snapshot químico conserva mezcla correcta y recompensa disponible para clientes tardíos");
		chemicalDecoded.flags = 2;
		ok(IsValidChemicalPuzzleState(chemicalDecoded) &&
			!IsValidChemicalPuzzleState(ChemicalPuzzleState{{1001,0,0,0,0,0},0,0}) &&
			!IsValidChemicalPuzzleState(ChemicalPuzzleState{{2,3,1,4,2,4},2,0}) &&
			!DecodeChemicalPuzzleState({ 0, 0, 0 }, chemicalDecoded),
			"snapshot químico rechaza dosis fuera de rango, resultado contradictorio y payload truncado");
		ok(IsValidChemicalPuzzleRequest({ 1, 5 }) && IsValidChemicalPuzzleRequest({ 2, 0 }) &&
			IsValidChemicalPuzzleRequest({ 3, 0 }) && !IsValidChemicalPuzzleRequest({ 1, 6 }) &&
			!IsValidChemicalPuzzleRequest({ 2, 1 }) && !IsValidChemicalPuzzleRequest({ 9, 0 }),
			"solicitudes químicas validan operación e índice antes de llegar al gameplay host");
	}
	// ---------------- configuracion ----------------
	{
		NetworkConfig c; std::string err;
		std::string host; uint16_t puerto = 1;
		char a0[] = "x";
		char* argv0[] = { a0 };
		ok(ParseArguments(1, argv0, c, err) && c.rol == Role::Offline, "sin argumentos = offline por defecto");
		char h[] = "--host", p[] = "--port", pv[] = "9000";
		char* argvH[] = { a0, h, p, pv };
		ok(ParseArguments(4, argvH, c, err) && c.rol == Role::Host && c.puerto == 9000, "--host --port");
		char cn[] = "--connect", ep[] = "192.168.1.20:7001";
		char* argvC[] = { a0, cn, ep };
		ok(ParseArguments(3, argvC, c, err) && c.rol == Role::Client && c.host == "192.168.1.20" && c.puerto == 7001, "--connect ip:puerto");
		ok(ParseEndpoint("100.64.23.7:7777", host, puerto, err) && host == "100.64.23.7" && puerto == 7777, "IPv4 Tailscale y puerto por defecto");
		ok(ParseEndpoint("100.127.255.254:65535", host, puerto, err) && puerto == 65535, "IPv4 tailnet en limite superior");
		ok(!ParseEndpoint("100.300.1.2:7777", host, puerto, err) && !ParseEndpoint("100.1.2:7777", host, puerto, err), "IPv4 literal invalida rechazada");
		char mal[] = "--connect", ep2[] = "host malo:99999";
		char* argvM[] = { a0, mal, ep2 };
		ok(!ParseArguments(3, argvM, c, err), "endpoint invalido rechazado");
		char pm[] = "70000"; char* argvP[] = { a0, h, p, pm };
		ok(!ParseArguments(4, argvP, c, err), "puerto fuera de rango rechazado");
		puerto = 1;
		ok(ParseEndpoint("10.0.0.5", host, puerto, err) && puerto == 1 && host == "10.0.0.5", "endpoint sin puerto conserva el actual");
		ok(!ParseEndpoint("", host, puerto, err) && !ParseEndpoint("a:0", host, puerto, err) && !ParseEndpoint("a:x", host, puerto, err), "endpoint vacio/puerto 0/no numerico");
	}

	// ---------------- buffer e interpolacion de fisica remota ----------------
	{
		using namespace netgame::timeline;
		const glm::vec3 poseActual(1.0f, 2.0f, 3.0f);
		const glm::quat rotacionActual = glm::angleAxis(0.4f, glm::vec3(0, 0, 1));
		const glm::vec3 poseObjetivo(5.0f, 6.0f, 7.0f);
		const glm::quat rotacionObjetivo = glm::angleAxis(1.0f, glm::vec3(0, 0, 1));
		const auto sinTiempo = BlendRemotePhysicsPose(poseActual, rotacionActual,
			poseObjetivo, rotacionObjetivo, 0.0f);
		ok(cerca(sinTiempo.position, poseActual),
			"delta cero conserva la posicion actual durante la mezcla");
		ok(cerca(sinTiempo.rotation.z, rotacionActual.z) && cerca(sinTiempo.rotation.w, rotacionActual.w),
			"delta cero conserva la rotacion actual durante la mezcla");

		constexpr float mezclaEsperada = 0.834701f;
		ok(cerca(RemotePhysicsBlendFactor(0.1f), mezclaEsperada, 2e-6f),
			"delta 0.1 conserva el factor de mezcla aproximado 0.834701");
		const auto mezclada = BlendRemotePhysicsPose(poseActual, rotacionActual,
			poseObjetivo, rotacionObjetivo, 0.1f);
		const glm::vec3 posicionEsperada = glm::mix(poseActual, poseObjetivo, mezclaEsperada);
		const glm::quat rotacionEsperada = glm::slerp(rotacionActual, rotacionObjetivo, mezclaEsperada);
		ok(cerca(mezclada.position, posicionEsperada),
			"delta 0.1 aplica la posicion interpolada esperada");
		ok(cerca(mezclada.rotation.z, rotacionEsperada.z) && cerca(mezclada.rotation.w, rotacionEsperada.w),
			"delta 0.1 aplica la rotacion interpolada esperada");

		std::map<uint32_t, bool> dormidosAntes;
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 42, false),
			"primera observacion dormida no publica estado final");
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 7, true),
			"primera observacion despierta no publica estado final");
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 42, false),
			"estado dormido repetido no publica estado final");
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 42, true),
			"transicion dormido-a-despierto no publica estado final");
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 42, true),
			"estado despierto repetido no publica estado final");
		ok(netgame::publication::ObserveHostSleepTransition(dormidosAntes, 42, false),
			"transicion despierto-a-dormido publica estado final");
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 42, false),
			"estado dormido posterior a transicion no repite publicacion");
		ok(!netgame::publication::ObserveHostSleepTransition(dormidosAntes, 99, false),
			"ID independiente no hereda estado previo y su primera observacion no publica");
		ok(netgame::publication::ObserveHostSleepTransition(dormidosAntes, 7, false),
			"ID independiente publica su propia transicion despierto-a-dormido");

		const auto estado = [](uint32_t tick, float x, uint8_t flags = 0,
			net::PeerId owner = net::kUnassignedPeerId)
		{
			net::DynamicStateEntry e;
			e.objectId = HashId("timeline_test"); e.tick = tick;
			e.transform.pos[0] = x; e.flags = flags; e.owner = owner;
			return e;
		};

		RemotePhysicsBuffers buffer;
		auto invalido = estado(1, 0); invalido.objectId = 0;
		StoreRemotePhysicsSample(buffer, invalido, 1.0);
		StoreRemotePhysicsSample(buffer, estado(100, 0), 10.0);
		StoreRemotePhysicsSample(buffer, estado(100, 9), 99.0);
		StoreRemotePhysicsSample(buffer, estado(99, 8), 99.0);
		StoreRemotePhysicsSample(buffer, estado(100u + 0x80000000u, 7), 99.0);
		StoreRemotePhysicsSample(buffer, estado(120, 2), 20.0);
		StoreRemotePhysicsSample(buffer, estado(140, 4), 30.0);
		const auto& reconstruidas = buffer.at(HashId("timeline_test"));
		ok(buffer.size() == 1 && reconstruidas.size() == 3 &&
			cerca(static_cast<float>(reconstruidas[0].time), 10.0f) &&
			cerca(static_cast<float>(reconstruidas[1].time), 10.02f) &&
			cerca(static_cast<float>(reconstruidas[2].time), 10.04f) &&
			reconstruidas[1].state.transform.pos[0] == 2.0f,
			"buffer ignora estado invalido, tick igual/antiguo/medio-rango y reconstruye tiempo desde tick pese al jitter de llegada");

		RemotePhysicsBuffers envuelto;
		StoreRemotePhysicsSample(envuelto, estado(0xFFFFFFF0u, 1), 5.0);
		StoreRemotePhysicsSample(envuelto, estado(0x18u, 2), 100.0);
		ok(envuelto.at(HashId("timeline_test")).size() == 2 &&
			cerca(static_cast<float>(envuelto.at(HashId("timeline_test"))[1].time), 5.04f),
			"buffer acepta wraparound y reconstruye el intervalo de 40 ms");

		RemotePhysicsBuffers limitado;
		for (uint32_t i = 1; i <= 9; ++i)
			StoreRemotePhysicsSample(limitado, estado(i, static_cast<float>(i)), 50.0 + i);
		const auto& ultimos = limitado.at(HashId("timeline_test"));
		ok(ultimos.size() == 8 && ultimos.front().state.tick == 2 && ultimos.back().state.tick == 9,
			"el noveno snapshot expulsa el primero y conserva ocho muestras");

		std::deque<RemotePhysicsSample> muestras;
		auto primero = estado(1, 0, 1, 3); primero.linearVelocity[0] = 1;
		auto ultimo = estado(2, 10, 3, 7); ultimo.linearVelocity[0] = 9;
		const float medio = std::sqrt(0.5f);
		ultimo.transform.rot[2] = medio; ultimo.transform.rot[3] = medio;
		muestras.push_back({ 10.0, primero }); muestras.push_back({ 10.04, ultimo });
		const auto antes = InterpolateRemotePhysicsState(muestras, 9.9);
		const auto entre = InterpolateRemotePhysicsState(muestras, 10.10);
		const auto despues = InterpolateRemotePhysicsState(muestras, 10.5);
		ok(cerca(antes.transform.pos[0], 0.0f) && cerca(entre.transform.pos[0], 5.0f) &&
			cerca(despues.transform.pos[0], 10.0f) && entre.tick == 2 && entre.flags == 3 &&
			entre.owner == 7 && entre.linearVelocity[0] == 9 &&
			cerca(entre.transform.rot[2], std::sin(3.14159265f / 8.0f), 1e-3f),
			"interpolacion usa el objetivo de 80 ms, interpola pose sin extrapolar y conserva metadata de la muestra nueva");

		std::deque<RemotePhysicsSample> tresMuestras = {
			{ 10.0, primero }, { 10.04, ultimo }, { 10.08, estado(3, 40) }
		};
		ok(cerca(InterpolateRemotePhysicsState(tresMuestras, 10.10).transform.pos[0], 5.0f),
			"interpolacion con tres muestras conserva el segmento inicial");
		ok(cerca(InterpolateRemotePhysicsState(tresMuestras, 10.14).transform.pos[0], 25.0f),
			"interpolacion selecciona el segmento posterior con tres muestras");

		const std::deque<RemotePhysicsSample> unaMuestra = { { 10.0, estado(1, 6) } };
		ok(cerca(InterpolateRemotePhysicsState(unaMuestra, 100.0).transform.pos[0], 6.0f),
			"una muestra conserva su pose aunque el objetivo quede mucho mas adelante");

		std::deque<RemotePhysicsSample> duracionCero = {
			{ 1.0, primero }, { 1.0, ultimo }
		};
		ok(cerca(InterpolateRemotePhysicsState(duracionCero, 0.0).transform.pos[0], 10.0f),
			"segmento de duracion cero selecciona el extremo posterior");

		RemotePhysicsBuffers finales;
		StoreRemotePhysicsSample(finales, estado(0xFFFFFFFEu, 1), 2.0);
		StoreRemotePhysicsSample(finales, estado(0xFFFFFFFFu, 2), 3.0);
		ApplyReliableFinalPhysicsState(finales, estado(0xFFFFFFFFu, 8), 7.0);
		ApplyReliableFinalPhysicsState(finales, estado(0xFFFFFFFEu, 9), 7.0);
		const auto sinCambio = finales.at(HashId("timeline_test"));
		ApplyReliableFinalPhysicsState(finales, estado(0u, 4), 7.25);
		const auto& finalNuevo = finales.at(HashId("timeline_test"));
		ok(sinCambio.size() == 2 && sinCambio.back().state.transform.pos[0] == 2.0f &&
			finalNuevo.size() == 1 && finalNuevo.front().state.tick == 0 &&
			finalNuevo.front().state.transform.pos[0] == 4.0f &&
			cerca(static_cast<float>(finalNuevo.front().time), 7.25f),
			"final igual o antiguo se ignora y el final nuevo con wraparound colapsa y reancla el buffer a su llegada");

		RemotePhysicsBuffers sinBufferPrevio;
		ApplyReliableFinalPhysicsState(sinBufferPrevio, estado(0, 11), 8.5);
		const auto& primerFinal = sinBufferPrevio.at(HashId("timeline_test"));
		ok(primerFinal.size() == 1 && primerFinal.front().state.tick == 0 &&
			primerFinal.front().state.transform.pos[0] == 11.0f &&
			cerca(static_cast<float>(primerFinal.front().time), 8.5f),
			"estado final fiable sin buffer previo se acepta y reancla a su llegada");
	}

	// ---------------- estado replicable de objetos JSON ----------------
	{
		struct ObjetoConFisica
		{
			std::string id;
			bool colision = true;
			physics::BodyType tipo = physics::BodyType::Static;
		};
		const std::vector<ObjetoConFisica> objetos = {
			{ "mueble", true, physics::BodyType::Static },
			{ "hiriti", true, physics::BodyType::Bouncer },
			{ "caja", true, physics::BodyType::Dynamic }
		};
		const auto hashObjeto = [](const ObjetoConFisica& objeto) { return HashId(objeto.id); };
		const auto objetoReplicable = [](const ObjetoConFisica& objeto)
		{
			return objeto.colision && physics::IsDynamicBody(objeto.tipo);
		};
		const auto& hiriti = objetos[1];
		const uint32_t hiritiId = HashId("hiriti");
		const uint8_t tipoHiriti = SceneCollisionType(hiriti.colision, physics::IsDynamicBody(hiriti.tipo));
		ok(tipoHiriti == 2, "Rebotador de Hiriti se anuncia como cuerpo dynamic replicable");
		SceneObjectState estadoHiriti;
		estadoHiriti.id = hiritiId; estadoHiriti.hasCollision = true;
		estadoHiriti.collisionKind = tipoHiriti; estadoHiriti.masa = 0.25f;
		ok(IsValidSceneObjectState(estadoHiriti) &&
			EncodeSceneObjectState(estadoHiriti).size() == 66,
			"estado inicial de Hiriti conserva su ID persistente y acepta clase replicable");
		std::size_t indiceHiriti = objetos.size();
		ok(UniqueNetworkObjectIndex(hiritiId, objetos, hashObjeto, objetoReplicable, indiceHiriti) && indiceHiriti == 1,
			"filtro de snapshots encuentra el índice único de Hiriti Rebotador");
		auto ambiguos = objetos; ambiguos.push_back(hiriti);
		ok(!UniqueNetworkObjectIndex(hiritiId, ambiguos, hashObjeto, objetoReplicable, indiceHiriti),
			"filtro de snapshots rechaza IDs persistentes ambiguos");
		ok(!UniqueNetworkObjectIndex(HashId("mueble"), objetos, hashObjeto, objetoReplicable, indiceHiriti),
			"filtro de snapshots sigue rechazando objetos estáticos");
		ok(ReplicaPhysicsType(true, 2, physics::BodyType::Bouncer,
			physics::BodyType::Dynamic, physics::BodyType::Bouncer, physics::BodyType::Static) == physics::BodyType::Bouncer &&
			ReplicaPhysicsType(true, 2, physics::BodyType::Static,
				physics::BodyType::Dynamic, physics::BodyType::Bouncer, physics::BodyType::Static) == physics::BodyType::Dynamic &&
			ReplicaPhysicsType(true, 1, physics::BodyType::Bouncer,
				physics::BodyType::Dynamic, physics::BodyType::Bouncer, physics::BodyType::Static) == physics::BodyType::Static &&
			ReplicaPhysicsType(false, 2, physics::BodyType::Bouncer,
				physics::BodyType::Dynamic, physics::BodyType::Bouncer, physics::BodyType::Static) == physics::BodyType::Static,
			"el estado recibido conserva Rebotador local solo con dynamic; static/none del host manda y dynamic discrepante cae a Dinamico");
		ok(!ShouldPauseGameWorld(true, false, false, false, false, true) &&
			ShouldPauseGameWorld(true, false, false, false, false, false) &&
			ShouldPauseGameWorld(true, true, false, false, false, true) &&
			ShouldPauseGameWorld(true, false, true, false, false, true) &&
			ShouldPauseGameWorld(false, false, false, true, false, true) &&
			!ShouldPauseGameWorld(true, false, false, false, true, false),
			"host en PLAY sin foco avanza; cliente/offline sin foco, editor, pausa y menú congelan; XR conserva su excepción");
		glm::vec3 lanzamientoMaximo = glm::normalize(glm::vec3(1.0f, 1.0f, 1.0f)) * kRapidezMaximaLanzamiento;
		ok(ClampHostThrowSpeed(lanzamientoMaximo) && glm::length(lanzamientoMaximo) <= kRapidezMaximaLanzamiento,
			"la velocidad máxima normalizada respeta el límite estricto de 15 m/s");
		glm::vec3 redondeoLanzamiento(kRapidezMaximaLanzamiento + 5e-5f, 0.0f, 0.0f);
		ok(ClampHostThrowSpeed(redondeoLanzamiento) &&
			cerca(glm::length(redondeoLanzamiento), kRapidezMaximaLanzamiento, 1e-6f),
			"el host ajusta solo el pequeño exceso de redondeo float32 a 15 m/s");
		glm::vec3 lanzamientoExcesivo(kRapidezMaximaLanzamiento + 0.01f, 0.0f, 0.0f);
		ok(!ClampHostThrowSpeed(lanzamientoExcesivo),
			"el host rechaza lanzamientos que exceden el margen de redondeo acotado");

		SceneObjectState original;
		original.id = HashId("caja_sobre_mesa");
		original.position = glm::vec3(1.25f, -2.0f, 3.5f);
		original.eulerRotation = glm::vec3(0.0f, 15.0f, 90.0f);
		original.escala = glm::vec3(0.5f, 0.75f, 1.0f);
		original.hasCollision = true; original.collisionKind = 2;
		original.halfExtents = glm::vec3(0.4f, 0.5f, 0.6f);
		original.desplazamiento = glm::vec3(0.1f, 0.0f, -0.2f); original.masa = 4.0f;
		const auto payload = EncodeSceneObjectState(original);
		SceneObjectState recibido;
		ok(payload.size() == 66 && DecodeSceneObjectState(original.id, payload, recibido) &&
			SameSceneObjectState(original, recibido), "estado de objeto JSON ida y vuelta");
		auto truncado = payload; truncado.pop_back();
		ok(!DecodeSceneObjectState(original.id, truncado, recibido), "estado de objeto truncado rechazado");
		original.escala.x = 0.0f;
		ok(EncodeSceneObjectState(original).empty(), "estado de objeto con escala cero rechazado");
	}

	// ---------------- captura y lookup de estado de escena ----------------
	{
		auto makeObject = [](const std::string& id, bool collider, physics::BodyType bodyType, float mass)
		{
			SceneObject object;
			object.id = id;
			object.position = glm::vec3(1.0f, 2.0f, 3.0f);
			object.eulerRotation = glm::vec3(0.0f, 10.0f, 20.0f);
			object.escala = glm::vec3(1.0f);
			object.fisica.presente = collider;
			object.fisica.tipo = bodyType;
			object.fisica.halfExtents = glm::vec3(0.7f, 0.8f, 0.9f);
			object.fisica.desplazamiento = glm::vec3(0.11f, -0.22f, 0.33f);
			object.fisica.masa = mass;
			return object;
		};
		std::vector<SceneObjectState> states;
		const std::vector<SceneObject> objects = {
			makeObject("sin_collider", false, physics::BodyType::Static, 0.0f),
			makeObject("estatico", true, physics::BodyType::Static, 0.0f),
			makeObject("dinamico", true, physics::BodyType::Dynamic, 2.0f),
			makeObject("hiriti", true, physics::BodyType::Bouncer, 0.25f),
			makeObject("dinamico_sin_collider", false, physics::BodyType::Dynamic, 2.0f)
		};
		ok(netgame::scene_network_state::CaptureSceneNetworkStates(objects, states) && states.size() == 5,
			"captura conserva los cinco objetos de escena");
		ok(states.size() == 5, "captura devuelve el numero esperado de estados antes de consultar indices");
		if (states.size() >= 5)
		{
			ok(states[0].id == HashId("sin_collider") && states[1].id == HashId("estatico") &&
				states[2].id == HashId("dinamico") && states[3].id == HashId("hiriti"),
				"captura preserva el orden de objetos de escena");
			ok(states[0].collisionKind == 0 && !states[0].hasCollision &&
				states[1].collisionKind == 1 && states[1].hasCollision &&
				states[2].collisionKind == 2 && states[3].collisionKind == 2 &&
				states[4].collisionKind == 0 && !states[4].hasCollision,
				"captura conserva none, static, dynamic y Rebotador como clases de colision de red");
			ok(cerca(states[2].position, glm::vec3(1.0f, 2.0f, 3.0f)) &&
				cerca(states[2].eulerRotation, glm::vec3(0.0f, 10.0f, 20.0f)) &&
				cerca(states[2].halfExtents, glm::vec3(0.7f, 0.8f, 0.9f)) &&
				cerca(states[2].desplazamiento, glm::vec3(0.11f, -0.22f, 0.33f)),
				"captura copia posicion, rotacion, mitad de tamano y desplazamiento de la fisica");
		}

		const std::vector<SceneObject> duplicateObjects = { objects[0], objects[0] };
		ok(!netgame::scene_network_state::CaptureSceneNetworkStates(duplicateObjects, states) && states.size() == 1,
			"ID persistente duplicado falla y conserva solo la salida parcial anterior");
		const std::vector<SceneObject> hashCollisionObjects = { objects[0], objects[1] };
		const auto collidingHash = [](const std::string&) { return 123u; };
		ok(!netgame::scene_network_state::CaptureSceneNetworkStates(hashCollisionObjects, states, collidingHash) && states.size() == 1,
			"colision de hash falla antes de agregar el segundo estado");
		const auto zeroHash = [](const std::string&) { return 0u; };
		ok(!netgame::scene_network_state::CaptureSceneNetworkStates(std::vector<SceneObject>{ objects[0] }, states, zeroHash) && states.empty(),
			"hash cero se rechaza antes de emitir un estado");
		const auto reservedHash = [](const std::string&) { return kRangoReservadoIni; };
		ok(!netgame::scene_network_state::CaptureSceneNetworkStates(std::vector<SceneObject>{ objects[0] }, states, reservedHash) && states.empty(),
			"hash reservado se rechaza por el validador del estado");

		auto invalidScaleObject = objects[0]; invalidScaleObject.escala.y = 0.0f;
		ok(!netgame::scene_network_state::CaptureSceneNetworkStates(std::vector<SceneObject>{ objects[1], invalidScaleObject }, states) &&
			states.size() == 1 && states[0].id == HashId("estatico"),
			"escala invalida falla despues del mapeo y mantiene la salida parcial");
		auto invalidMassObject = objects[2]; invalidMassObject.fisica.masa = 0.0f;
		ok(!netgame::scene_network_state::CaptureSceneNetworkStates(std::vector<SceneObject>{ objects[1], invalidMassObject }, states) &&
			states.size() == 1 && states[0].id == HashId("estatico"),
			"masa dinamica invalida falla despues del mapeo y mantiene la salida parcial");

		std::size_t index = 77;
		ok(netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(HashId("dinamico"), objects, index) && index == 2,
			"lookup devuelve el unico objeto dinamico por hash persistente");
		ok(!netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(HashId("desconocido"), objects, index),
			"lookup rechaza IDs desconocidos");
		ok(netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(HashId("hiriti"), objects, index) && index == 3,
			"lookup acepta el objeto Rebotador de Hiriti");
		ok(!netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(HashId("dinamico_sin_collider"), objects, index),
			"lookup rechaza un objeto dinamico sin collider");
		const std::vector<SceneObject> duplicateLookupObjects = { objects[2], objects[3] };
		const auto ambiguousHash = [](const std::string&) { return 321u; };
		ok(!netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(321u, duplicateLookupObjects,
			ambiguousHash, index),
			"lookup rechaza exactamente dos coincidencias con el mismo hash inyectado 321");
		ok(!netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(HashId("estatico"), objects, index),
			"lookup sigue rechazando objetos estaticos");
	}

	// ---------------- offline: nada se crea ----------------
	{
		int llamadas = 0;
		NetworkGame red([&llamadas](const NetworkConfig&) -> std::unique_ptr<ITransport> { ++llamadas; return nullptr; });
		auto pu = NuevasPuertas();
		ok(red.Start(NetworkConfig{}, "escena", pu.get(), glm::vec3(0)), "offline: Iniciar devuelve true");
		PoseEntry p = PoseEn(glm::vec3(0, 0, 1.7f));
		for (int i = 0; i < 10; ++i) red.Update(i * 0.016, &p);
		ok(llamadas == 0, "offline: la fabrica de transporte (ENet) NO se invoca");
		ok(!red.IsOnline() && !red.IsActive() && !red.IsHosting() && !red.IsClient(), "offline: sin fase de red");
		ok(red.RemotePlayersToDraw(1.0).empty(), "offline: sin remotos");
		ok(!red.InterceptDoor(0), "offline: la puerta la alterna el juego");
		ok(red.GetDiagnosticInfo().modo == "Offline", "offline: diagnostico");
	}

	// ---------------- sin transporte (ENet no incluido) ----------------
	{
		NetworkGame red([](const NetworkConfig&) -> std::unique_ptr<ITransport> { return nullptr; });
		auto pu = NuevasPuertas(); NetworkConfig c; c.rol = Role::Host;
		ok(red.Start(c, "escena", pu.get(), glm::vec3(0)), "sin transporte: arranca asincrono");
		PoseEntry p = PoseEn(glm::vec3(0));
		bool error = false; const double fin = Reloj() + 3;
		while (Reloj() < fin && !error) { red.Update(Reloj(), &p); error = red.GetDiagnosticInfo().fase == NetworkPhase::Error; std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
		ok(error && !red.IsOnline(), "sin transporte: queda en Error y offline");
		ok(!red.GetDiagnosticInfo().mensaje.empty(), "sin transporte: mensaje de diagnostico");
		ok(!red.InterceptDoor(0), "tras el error el juego vuelve a controlar las puertas");
	}

	// ---------------- poses PC / OpenXR (Z arriba) ----------------
	{
		PoseEntry p;
		ok(PoseFromDesktop(glm::vec3(1, 2, 1.7f), glm::vec3(0, 1, 0), p), "pose PC");
		ok(cerca(PositionOfPose(p.head), glm::vec3(1, 2, 1.7f)), "pose PC: cabeza");
		ok(cerca(RotationOfPose(p.head) * glm::vec3(0, 1, 0), glm::vec3(0, 1, 0)), "pose PC: mirando +Y = identidad");
		const glm::vec3 der = RotationOfPose(p.head) * glm::vec3(1, 0, 0);
		ok(cerca(PositionOfPose(p.rightHand) - PositionOfPose(p.head), der * 0.22f + glm::vec3(0, 1, 0) * 0.35f + glm::vec3(0, 0, -0.30f)), "pose PC: mano derecha a la derecha y delante");
		PoseFromDesktop(glm::vec3(0), glm::vec3(1, 0, 0), p);
		ok(cerca(RotationOfPose(p.head) * glm::vec3(0, 1, 0), glm::vec3(1, 0, 0)), "pose PC: mirando +X");
		ok(cerca((RotationOfPose(p.head) * glm::vec3(0, 0, 1)).z, 1.0f), "pose PC: Z sigue siendo arriba");
		PoseFromDesktop(glm::vec3(0), glm::vec3(0, 0, 1), p);   // mirando recto hacia arriba: no degenera
		ok(IsValidTransform(p.head) && IsValidPose(p), "pose PC: mirada vertical valida");
		ok(!PoseFromDesktop(glm::vec3(NAN, 0, 0), glm::vec3(0, 1, 0), p), "pose PC: NaN rechazado");
		ok(!PoseFromDesktop(glm::vec3(0), glm::vec3(INFINITY, 0, 0), p), "pose PC: direccion infinita rechazada");

		// OpenXR: identidad con anclaje mirando +Y
		vr::Anchor anc; anc.origen = glm::vec3(5, 6, 0); anc.adelante = glm::vec3(0, 1, 0);
		vr::XrPose cab; cab.position = glm::vec3(0, 1.6f, 0);   // XR: Y arriba
		net::PoseEntry vrp;
		ok(PoseFromVr(cab, nullptr, nullptr, anc, vrp), "pose VR sin mandos");
		ok(cerca(PositionOfPose(vrp.head), glm::vec3(5, 6, 1.6f)), "pose VR: Y de XR -> Z del motor");
		ok(cerca(RotationOfPose(vrp.head) * glm::vec3(0, 1, 0), glm::vec3(0, 1, 0)), "pose VR: -Z de XR = adelante");
		vr::XrPose manoD; manoD.position = glm::vec3(0.3f, 1.2f, -0.4f);   // 30 cm a la derecha, 40 cm delante
		PoseFromVr(cab, nullptr, &manoD, anc, vrp);
		ok(cerca(PositionOfPose(vrp.rightHand), glm::vec3(5.3f, 6.4f, 1.2f)), "pose VR: mano derecha real (no el offset de PC)");
		anc.adelante = glm::vec3(1, 0, 0);   // el anclaje gira: adelante de XR = +X del motor
		PoseFromVr(cab, nullptr, &manoD, anc, vrp);
		ok(cerca(RotationOfPose(vrp.head) * glm::vec3(0, 1, 0), glm::vec3(1, 0, 0)), "pose VR: anclaje girado");
		ok(cerca(PositionOfPose(vrp.rightHand), glm::vec3(5.4f, 5.7f, 1.2f)), "pose VR: mano rotada con el anclaje");
		// la conversion no modifica sus entradas (pose local intacta)
		const vr::XrPose copia = cab; PoseFromVr(cab, nullptr, &manoD, anc, vrp);
		ok(cab.position == copia.position && cab.orientacion == copia.orientacion, "pose VR: la pose local no se altera");
		vr::XrPose rara; rara.position = glm::vec3(NAN, 0, 0);
		ok(!PoseFromVr(rara, nullptr, nullptr, anc, vrp), "pose VR: NaN rechazado");
	}

	// ---------------- interpolacion ----------------
	{
		RemoteInterpolator ip;
		std::map<PeerId, PoseEntry> s;
		s[0] = PoseEn(glm::vec3(0, 0, 1)); s[0].peer = 0;     // el local (2) no debe aparecer; el peer 0 es otro jugador
		s[2] = PoseEn(glm::vec3(9, 9, 9)); s[2].peer = 2;
		ip.Update(s, 2, 10.0);
		ok(ip.Count() == 1 && ip.SampleAt(0, 10.0, s[0]), "el jugador local nunca se interpola");
		PoseEntry out;
		ok(!ip.SampleAt(2, 10.0, out), "el local no se muestrea");
		s.erase(2);
		s[0] = PoseEn(glm::vec3(2, 0, 1)); s[0].peer = 0;
		ip.Update(s, 2, 10.05);   // llega 50 ms despues
		ok(ip.SampleAt(0, 10.0 + kRetardoInterpolacion + 0.025, out) && cerca(PositionOfPose(out.head).x, 1.0f, 0.02f), "interpolacion lineal a mitad de camino");
		ok(ip.SampleAt(0, 100.0, out) && cerca(PositionOfPose(out.head).x, 2.0f), "sin extrapolar: se mantiene la ultima");
		ok(ip.SampleAt(0, 0.0, out) && cerca(PositionOfPose(out.head).x, 0.0f), "antes de la primera: primera muestra");
		// rotacion: slerp
		std::map<PeerId, PoseEntry> r; r[3] = PoseEn(glm::vec3(0), glm::vec3(0, 1, 0)); r[3].peer = 3;
		RemoteInterpolator ir; ir.Update(r, 1, 0.0);
		r[3] = PoseEn(glm::vec3(0), glm::vec3(-1, 0, 0)); r[3].peer = 3;   // gira 90 grados
		ir.Update(r, 1, 0.05);
		ir.SampleAt(3, kRetardoInterpolacion + 0.025, out);
		const glm::vec3 f = RotationOfPose(out.head) * glm::vec3(0, 1, 0);
		ok(cerca(glm::length(f), 1.0f) && cerca(glm::degrees(std::acos(glm::dot(f, glm::vec3(0, 1, 0)))), 45.0f, 1.0f), "slerp: 45 grados a mitad de camino");
		std::map<PeerId, PoseEntry> mala; mala[4] = PoseEn(glm::vec3(0)); mala[4].head.pos[0] = NAN;
		RemoteInterpolator im; im.Update(mala, 1, 0.0);
		ok(im.Count() == 0, "snapshot con NaN descartado");
		im.Update({}, 1, 1.0);
		s.clear(); ip.Update(s, 2, 11.0);
		ok(ip.Count() == 0, "peers ausentes del snapshot se descartan");
	}

	// ---------------- puertas: autoridad del host ----------------
	{
		auto pu = NuevasPuertas(); DoorSync sp; std::string err;
		ok(sp.RebuildScene(*pu, err) && sp.Count() == 2, "tabla de puertas por id de escena");
		const uint32_t idE = HashId("puerta_entrada"), idL = HashId("puerta_lab");
		const glm::vec3 cerca1(0, 0, 1.7f), lejos(100, 100, 1.7f);
		ok(sp.HostHandleRequest(*pu, idE, &cerca1) == RequestResult::Applied && pu->v[0].abierta, "host abre la puerta pedida");
		ok(sp.HostHandleRequest(*pu, idE, &lejos) == RequestResult::OutOfReach && pu->v[0].abierta, "fuera de alcance: rechazada");
		ok(sp.HostHandleRequest(*pu, idE, nullptr) == RequestResult::NoPose, "sin pose: rechazada");
		ok(sp.HostHandleRequest(*pu, 0xDEADBEEF, &cerca1) == RequestResult::UnknownId, "id desconocido rechazado");
		ok(sp.HostHandleRequest(*pu, idL, &cerca1) == RequestResult::OutOfReach && !pu->v[1].abierta, "otra puerta lejana: rechazada");
		{
			// Puerta con candado: el host la rechaza sin abrirla, deja cerrar una puerta ya abierta y abre cuando se libera.
			auto cerrada = NuevasPuertas(); DoorSync candado; std::string e2;
			bool llave = false;
			cerrada->candado = [&](size_t i) { return i != 0 || llave; };
			ok(candado.RebuildScene(*cerrada, e2), "tabla de puertas con candado");
			ok(candado.HostHandleRequest(*cerrada, idE, &cerca1) == RequestResult::Locked && !cerrada->v[0].abierta,
				"peticion de cliente sobre puerta bloqueada: rechazada y sigue cerrada");
			std::vector<OutputEvent> sinCambios; candado.HostDetectChanges(*cerrada, sinCambios);
			ok(sinCambios.empty(), "una puerta rechazada no difunde ningun estado");
			llave = true;
			ok(candado.HostHandleRequest(*cerrada, idE, &cerca1) == RequestResult::Applied && cerrada->v[0].abierta,
				"con la llave compartida el host abre la puerta");
			llave = false;
			const int antes = cerrada->consultas;
			ok(candado.HostHandleRequest(*cerrada, idE, &cerca1) == RequestResult::Applied && !cerrada->v[0].abierta &&
				cerrada->consultas == antes, "cerrar una puerta abierta no consulta el candado");
		}
		std::vector<OutputEvent> ev; sp.HostDetectChanges(*pu, ev);
		ok(ev.size() == 1 && ev[0].tipo == kEvPuertaEstado && ev[0].objetivo == idE && ev[0].payload == std::vector<uint8_t>{ 1 }, "cambio difundido una vez");
		ev.clear(); sp.HostDetectChanges(*pu, ev);
		ok(ev.empty(), "sin cambios no hay eventos");
		pu->v[1].abierta = true; sp.HostDetectChanges(*pu, ev);   // la abre el propio host (E o panel de depuracion)
		ok(ev.size() == 1 && ev[0].objetivo == idL, "cambio local del host tambien se difunde");

		auto cl = NuevasPuertas(); DoorSync sc; sc.RebuildScene(*cl, err);
		ok(sc.ApplyState(*cl, idE, { 1 }) && cl->v[0].abierta, "cliente aplica el estado del host");
		ok(sc.ApplyState(*cl, idE, { 1 }) && cl->v[0].abierta, "idempotente");
		ok(!sc.ApplyState(*cl, idE, { 2 }) && !sc.ApplyState(*cl, idE, {}) && !sc.ApplyState(*cl, 1234, { 1 }), "estados invalidos ignorados");
		std::vector<StateEntry> rec; sp.RecoveryState(*pu, rec);
		auto tarde = NuevasPuertas(); DoorSync st; st.RebuildScene(*tarde, err); st.ApplyRecovery(*tarde, rec);
		ok(tarde->v[0].abierta && tarde->v[1].abierta, "recuperacion para quien llega tarde");

		PuertasFalsas dup; dup.v.push_back({ "a", false, {} }); dup.v.push_back({ "a", false, {} }); dup.v.push_back({ "b", false, {} });
		DoorSync sd;
		ok(!sd.RebuildScene(dup, err) && sd.Count() == 1 && !err.empty(), "ids duplicados: excluidos de la red con aviso");
	}

	// ---------------- propiedad temporal ----------------
	{
		OwnershipArbiter a; a.DefineAnimation(kObjetoPrueba, glm::vec3(0, 2, 1)); a.TakeChanges();
		const glm::vec3 cerca1(0, 0, 1.7f), lejos(50, 50, 1.7f);
		ok(a.RequestToggle(kObjetoPrueba, 1, &lejos, 0) == RequestResult::OutOfReach && a.Buscar(kObjetoPrueba)->dueno == kSinDueno, "fuera de alcance no concede");
		ok(a.RequestToggle(kObjetoPrueba, 1, nullptr, 0) == RequestResult::NoPose, "sin pose no concede");
		ok(a.RequestToggle(kObjetoPrueba, 1, &cerca1, 0) == RequestResult::Applied && a.Buscar(kObjetoPrueba)->dueno == 1, "concede al primero");
		ok(a.RequestToggle(kObjetoPrueba, 2, &cerca1, 1) == RequestResult::Busy, "segundo solicitante: ocupado");
		ok(a.Move(kObjetoPrueba, 2, glm::vec3(0, 1, 1), &cerca1, 1) == RequestResult::NotOwner, "solo el dueno mueve");
		ok(a.Move(kObjetoPrueba, 1, glm::vec3(0, 1.5f, 1.5f), &cerca1, 1) == RequestResult::Applied && cerca(a.Buscar(kObjetoPrueba)->pos, glm::vec3(0, 1.5f, 1.5f)), "dueno mueve");
		ok(a.Move(kObjetoPrueba, 1, glm::vec3(NAN, 0, 0), &cerca1, 1) == RequestResult::Invalid, "posicion NaN rechazada");
		ok(a.Move(kObjetoPrueba, 1, glm::vec3(0, 40, 1), &cerca1, 1) == RequestResult::OutOfReach, "teletransporte rechazado");
		ok(a.ReleaseGpu(kObjetoPrueba, 2) == RequestResult::NotOwner, "otro no puede soltar");
		a.TakeChanges();
		a.Tick(5.0);
		ok(a.Buscar(kObjetoPrueba)->dueno == 1, "la concesion sigue viva a mitad de plazo");
		a.Tick(1.0 + OwnershipArbiter::kConcesion + 0.1);
		ok(a.Buscar(kObjetoPrueba)->dueno == kSinDueno && a.TakeChanges().size() == 1, "la concesion caduca y se difunde");
		a.RequestToggle(kObjetoPrueba, 3, &cerca1, 20.0); a.TakeChanges();
		a.OnPeerLeft(3);
		ok(a.Buscar(kObjetoPrueba)->dueno == kSinDueno && a.TakeChanges().size() == 1, "desconexion libera la propiedad");
		ok(a.RequestToggle(kObjetoPrueba, 4, &cerca1, 30.0) == RequestResult::Applied, "queda disponible para otro");
		a.ReleaseGpu(kObjetoPrueba, 4);
		ok(a.Buscar(kObjetoPrueba)->dueno == kSinDueno, "soltar libera");

		SharedObjectView v; std::vector<StateEntry> rec; a.RequestToggle(kObjetoPrueba, 2, &cerca1, 40.0); a.RecoveryState(rec);
		ok(v.ApplyRecovery(rec) && v.conocido && v.dueno == 2 && cerca(v.pos, a.Buscar(kObjetoPrueba)->pos, 0.002f), "recuperacion del objeto (dueno y posicion)");
		ok(!v.ApplyRecovery({}), "recuperacion incompleta ignorada");
		SharedObjectView w;
		ok(w.ApplyState(EncodeObjectState(1, glm::vec3(1, 2, 3))) && w.dueno == 1 && cerca(w.pos, glm::vec3(1, 2, 3)), "estado del objeto ida y vuelta");
		ok(!w.ApplyState({ 1, 2, 3 }), "payload corto rechazado");
		auto mal = EncodeObjectState(1, glm::vec3(1, 2, 3)); mal[2] = mal[3] = mal[4] = 0xFF; mal[5] = 0x7F;   // NaN/inf
		SharedObjectView x; ok(!x.ApplyState(mal) && !x.conocido, "payload con NaN rechazado");
		ok(RayHitsSphere(glm::vec3(0), glm::vec3(0, 1, 0), glm::vec3(0, 2, 0.2f), 0.35f, 3.0f) && !RayHitsSphere(glm::vec3(0), glm::vec3(0, 1, 0), glm::vec3(0, 2, 1.0f), 0.35f, 3.0f), "rayo contra el objeto");
	}

	// ---------------- integracion: host + 2 clientes (transporte en memoria) ----------------
	{
		auto hub = std::make_shared<Hub>();
		int fabricas = 0;
		auto host = Create(hub, Role::Host, "aula", glm::vec3(0, 0, 1.7f), &fabricas);
		SceneObjectState caja;
		caja.id = HashId("caja_sobre_mesa"); caja.position = glm::vec3(2, 1, 0.5f);
		caja.hasCollision = true; caja.collisionKind = 2; caja.masa = 2.0f;
		ok(host->red->SetSceneState({ caja }, false), "host registra el estado inicial de la escena");
		auto c1 = Create(hub, Role::Client, "aula", glm::vec3(0, -0.5f, 1.7f), &fabricas);
		std::vector<TestNode*> hostYC1 = { host.get(), c1.get() };
		ok(Esperar(hostYC1, [&] { return host->red->IsActive() && c1->red->IsActive() && host->red->GetDiagnosticInfo().remotos == 1; }), "host y primer cliente conectan");
		host->red->PublishRunClock(123456u, true, false, 0);
		bool clockSnapshot = false;
		ok(Esperar(hostYC1, [&] {
			RunClockState state;
			if (!c1->red->TakeRunClock(state)) return false;
			clockSnapshot = state.elapsedMs == 123456u && (state.flags & 1u) != 0;
			return true;
		}) && clockSnapshot && c1->red->HasAuthoritativeRunClock(), "cliente usa el reloj autoritativo del host para la infección compartida");
		BroomPuzzleState puzzle3{ 1000, 0x07u, 0 };
		ok(host->red->PublishBroomPuzzleState(puzzle3), "host conserva y publica snapshot autoritativo del puzle 3");
		BroomPuzzleState puzzle3Client;
		ok(Esperar(hostYC1, [&] { return c1->red->TakeBroomPuzzleState(puzzle3Client); }) &&
			puzzle3Client.cleanPermille == 1000 && puzzle3Client.flags == 0x07u,
			"cliente recibe progreso y resolucion del puzle 3 desde el host");
		netgame::SlidingPuzzleState slidingAuthoritative, slidingClient;
		slidingAuthoritative.tiles = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,0,15 };
		ok(host->red->PublishSlidingPuzzleState(slidingAuthoritative) &&
			Esperar(hostYC1, [&] { return c1->red->TakeSlidingPuzzleState(slidingClient); }) &&
		slidingClient.tiles == slidingAuthoritative.tiles,
			"host publica y el cliente recupera el tablero autoritativo del puzle deslizante");
		ok(c1->red->RequestSlidingPuzzleMove(15), "cliente solicita una pieza adyacente en vez de mutar el puzle localmente");
		std::vector<NetworkGame::SlidingPuzzleMoveRequest> slidingRequests;
		ok(Esperar(hostYC1, [&] { host->red->TakeSlidingPuzzleMoveRequests(slidingRequests); return !slidingRequests.empty(); }) &&
			slidingRequests.size() == 1 && slidingRequests[0].pieceOrKey == 15 &&
			slidingRequests[0].peer == c1->red->LocalPeerId(),
			"host recibe solicitud de movimiento asociada al peer autenticado");
		ok(!c1->red->RequestSlidingPuzzleMove(13) && !c1->red->RequestSlidingPuzzleMove(18),
			"cliente no solicita una pieza no adyacente ni un identificador fuera de rango");
		{
			// La llave recogida y la puerta del laboratorio desbloqueada viajan con el puzle (cliente y cliente tardio).
			slidingAuthoritative.tiles = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0 };
			slidingAuthoritative.flags = 0x1E;
			netgame::SlidingPuzzleState unlocked;
			ok(host->red->PublishSlidingPuzzleState(slidingAuthoritative) &&
				Esperar(hostYC1, [&] { return c1->red->TakeSlidingPuzzleState(unlocked); }) && unlocked.flags == 0x1E,
				"el cliente recibe llave recogida y puerta desbloqueada desde el host");
		}
		netgame::ChemicalPuzzleState chemicalHost, chemicalClient;
		ok(host->red->PublishChemicalPuzzleState(chemicalHost) &&
			Esperar(hostYC1, [&] { return c1->red->TakeChemicalPuzzleState(chemicalClient); }) &&
			chemicalClient.doses == chemicalHost.doses && chemicalClient.result == 0,
			"cliente recibe el snapshot inicial autoritativo del puzle químico");
		ok(c1->red->RequestChemicalPuzzleAction(1, 4), "cliente solicita una dosis química acotada al host");
		std::vector<NetworkGame::ChemicalPuzzleActionRequest> chemicalRequests;
		ok(Esperar(hostYC1, [&] { host->red->TakeChemicalPuzzleActionRequests(chemicalRequests); return !chemicalRequests.empty(); }) &&
			chemicalRequests.size() == 1 && chemicalRequests[0].peer == c1->red->LocalPeerId() &&
			chemicalRequests[0].action == 1 && chemicalRequests[0].ingredient == 4,
			"host asocia la solicitud química al peer autenticado y al ingrediente validado");
		chemicalHost.doses = { 2, 3, 1, 4, 2, 4 }; chemicalHost.result = 1; chemicalHost.flags = 1;
		ok(host->red->PublishChemicalPuzzleState(chemicalHost) &&
			Esperar(hostYC1, [&] { return c1->red->TakeChemicalPuzzleState(chemicalClient); }) &&
			chemicalClient.doses == chemicalHost.doses && chemicalClient.flags == 1,
			"host difunde la mezcla resuelta y la recompensa sin mutación local del cliente");
		ok(!c1->red->RequestChemicalPuzzleAction(1, 0) && !c1->red->RequestChemicalPuzzleAction(9),
			"cliente no puede cambiar la mezcla resuelta ni enviar acciones químicas desconocidas");
		ok(c1->red->RequestBroomPuzzleCode("4695"), "cliente con codigo revelado solicita validacion al host");
		std::vector<NetworkGame::BroomPuzzleCodeRequest> codeRequests;
		ok(Esperar(hostYC1, [&] { host->red->TakeBroomPuzzleCodeRequests(codeRequests); return !codeRequests.empty(); }) &&
			codeRequests.size() == 1 && codeRequests[0].peer == c1->red->LocalPeerId() && codeRequests[0].code == "4695",
			"host recibe candidato de codigo con peer autenticado para validarlo localmente");
		std::vector<uint8_t> puzzleCues;
		ok(host->red->PublishBroomPuzzleNarrative(1) &&
			Esperar(hostYC1, [&] { c1->red->TakeBroomPuzzleNarrative(puzzleCues); return !puzzleCues.empty(); }) &&
			puzzleCues == std::vector<uint8_t>{ 1 },
			"cue narrativo puntual del anfitrion llega separado del snapshot");
		std::vector<uint8_t> sanityEvents;
		ok(host->red->PublishPuzzleSanityPulse(3) &&
			Esperar(hostYC1, [&] { c1->red->TakePuzzleSanityPulses(sanityEvents); return !sanityEvents.empty(); }) &&
			sanityEvents == std::vector<uint8_t>{ 3 } && !host->red->PublishPuzzleSanityPulse(0),
			"el pulso temporal de cordura se replica como evento validado, no como snapshot");
		netgame::HirityPresentationState hirityState{ 1u, 12u, c1->red->LocalPeerId() }, hirityClient;
		ok(host->red->PublishHirityPresentation(hirityState) &&
			Esperar(hostYC1, [&] { return c1->red->TakeHirityPresentation(hirityClient); }) &&
			hirityClient.flags == 1u && hirityClient.faceVariant == 12u && hirityClient.gazeTargetPeer == c1->red->LocalPeerId(),
			"host difunde descubrimiento y cara de Hirity como estado replicado");
		ok(c1->red->RequestHirityDialogue("interaction.grab"), "cliente solicita al host un cue de diálogo permitido");
		std::vector<std::string> hirityRequests;
		ok(Esperar(hostYC1, [&] { host->red->TakeHirityDialogueRequests(hirityRequests); return !hirityRequests.empty(); }) &&
			hirityRequests == std::vector<std::string>{ "interaction.grab" }, "host recibe cue solicitado con ID validado");
		std::vector<std::string> hirityEvents;
		ok(host->red->PublishHirityDialogue("interaction.grab") &&
			Esperar(hostYC1, [&] { c1->red->TakeHirityDialogues(hirityEvents); return !hirityEvents.empty(); }) &&
			hirityEvents == std::vector<std::string>{ "interaction.grab" },
			"cue de Hirity aceptado llega una vez separado del snapshot");
		const std::vector<std::string> effects{ "fx.knock." + std::to_string(HashId("obj_table")), "fx.whistle" };
		std::vector<std::string> received;
		ok(host->red->PublishHirityDialogue(effects[0]) && host->red->PublishHirityDialogue(effects[1]) &&
			Esperar(hostYC1, [&] {
				c1->red->TakeHirityDialogues(hirityEvents);
				received.insert(received.end(), hirityEvents.begin(), hirityEvents.end());
				return received.size() >= effects.size();
			}) && received == effects, "golpes y silbidos del host llegan con el mismo id");
		std::vector<SceneObjectState> estadosEscena;
		const bool inicialRecibido = Esperar(hostYC1, [&] {
			c1->red->TakeSceneStates(estadosEscena);
			return std::any_of(estadosEscena.begin(), estadosEscena.end(), [&](const auto& e) { return e.id == caja.id && cerca(e.position, caja.position); });
		});
		ok(inicialRecibido, "cliente recibe el estado inicial del objeto por ID");
		caja.position = glm::vec3(3, 2, 1); caja.collisionKind = 1; caja.masa = 2.0f;
		ok(host->red->SetSceneState({ caja }, true), "host publica un cambio discreto de objeto");
		const bool cambioRecibido = Esperar(hostYC1, [&] {
			c1->red->TakeSceneStates(estadosEscena);
			return std::any_of(estadosEscena.begin(), estadosEscena.end(), [&](const auto& e) {
				return e.id == caja.id && cerca(e.position, caja.position) && e.collisionKind == 1;
			});
		});
		ok(cambioRecibido,
			"el cliente recibe transformacion y cambio dinamico a estatico");
		net::DynamicStateEntry enVuelo; enVuelo.objectId = HashId("caja_en_vuelo"); enVuelo.tick = 10;
		ok(CanChargeThrow(false, net::Role::Client, enVuelo.objectId) &&
			!CanChargeThrow(false, net::Role::Client, 0) &&
			CanChargeThrow(true, net::Role::Offline, 0),
			"lanzamiento cliente usa propiedad confirmada y offline conserva el agarre local");
		ok(IsNewerPhysicsState(12, true, 10) && !IsNewerPhysicsState(9, true, 10) &&
			IsNewerPhysicsState(0, true, 0xFFFFFFFFu),
			"estado fiable no revierte snapshot nuevo y tick admite wraparound");
		ok(CanAcquireDynamic(kSinDueno, 1, 0) && !CanAcquireDynamic(1, 2, 0) &&
			!CanAcquireDynamic(kSinDueno, 1, 501),
			"solo un solicitante adquiere el objeto y cada jugador mantiene un agarre activo");
		ok(std::fabs(NextSnapshotTime(4.0, 1000, 1040) - 4.04) < 1e-9 &&
			std::fabs(NextSnapshotTime(4.0, 0xFFFFFFF0u, 0x18u) - 4.04) < 1e-9,
			"buffer fisico reconstruye intervalos de host y wraparound sin usar jitter de llegada");
		enVuelo.transform.pos[0] = 5.0f; enVuelo.flags = 0; enVuelo.owner = kSinDueno;
		ok(host->red->PublishFinalPhysicsState(enVuelo), "host publica estado final fiable del objeto");
		std::vector<net::DynamicStateEntry> finales;
		const bool finalRecibido = Esperar(hostYC1, [&] {
			c1->red->TakeReliablePhysicsStates(finales);
			return !finales.empty();
		});
		ok(finalRecibido && finales.size() == 1 && finales[0].tick == 10 && finales[0].transform.pos[0] == 5.0f,
			"evento fiable conserva tick y pose final");
		const auto peerC1 = c1->red->LocalPeerId();
		ok(c1->red->RequestDynamicGrab(enVuelo.objectId, { 0, 0, 1 }, { 0, 1, 0 }, 20.0),
			"cliente envia solicitud fiable de agarre con su rayo");
		ok(c1->red->PendingDynamicGrab(20.1) == enVuelo.objectId &&
			c1->red->PendingDynamicGrab(20.8) == 0,
			"owner prediction is available immediately and expires if the host never confirms the request");
		std::vector<DynamicObjectRequest> solicitudes;
		const bool agarreRecibido = Esperar(hostYC1, [&] {
			host->red->TakePhysicsRequests(solicitudes);
			return !solicitudes.empty();
		});
		ok(agarreRecibido && solicitudes.size() == 1 && solicitudes[0].id == enVuelo.objectId && solicitudes[0].peer == peerC1 && solicitudes[0].grabActionHandle,
			"host recibe la solicitud con peer e ID asignados por el protocolo");
		host->red->SetDynamicOwner(enVuelo.objectId, peerC1);
		ok(Esperar(hostYC1, [&] { return c1->red->DynamicOwner(enVuelo.objectId) == peerC1; }),
			"el host confirma la propiedad al cliente");
		ok(c1->red->PendingDynamicGrab(20.2) == 0,
			"confirmed ownership replaces the temporary grab prediction");
		ok(c1->red->RequestDynamicRelease(enVuelo.objectId, { 0, 0, 5 }), "cliente envia velocidad de lanzamiento");
		solicitudes.clear();
		const bool lanzamientoRecibido = Esperar(hostYC1, [&] {
			host->red->TakePhysicsRequests(solicitudes);
			return !solicitudes.empty();
		});
		ok(lanzamientoRecibido && solicitudes.size() == 1 && !solicitudes[0].grabActionHandle && solicitudes[0].peer == peerC1 && cerca(solicitudes[0].speed.z, 5.0f),
			"el host recibe solicitud de lanzamiento del propietario actual");
		ok(c1->red->RequestDynamicRelease(enVuelo.objectId,
			{ kRapidezMaximaLanzamiento + 5e-5f, 0.0f, 0.0f }),
			"el transporte acepta el exceso float32 acotado para que decida el host");
		solicitudes.clear();
		const bool lanzamientoRedondeadoRecibido = Esperar(hostYC1, [&] {
			host->red->TakePhysicsRequests(solicitudes);
			return !solicitudes.empty();
		});
		ok(lanzamientoRedondeadoRecibido && solicitudes.size() == 1 &&
			cerca(glm::length(solicitudes[0].speed), kRapidezMaximaLanzamiento, 1e-6f),
			"el host entrega una velocidad ajustada exactamente al límite de 15 m/s");
		const size_t ignoradosAntes = host->red->GetDiagnosticInfo().eventosIgnorados;
		ok(c1->red->RequestDynamicRelease(enVuelo.objectId,
			{ kRapidezMaximaLanzamiento + 0.01f, 0.0f, 0.0f }),
			"el transporte permite enviar una solicitud excesiva para validación autoritativa");
		const bool excesoRechazado = Esperar(hostYC1, [&] {
			return host->red->GetDiagnosticInfo().eventosIgnorados > ignoradosAntes;
		});
		solicitudes.clear();
		host->red->TakePhysicsRequests(solicitudes);
		ok(excesoRechazado && solicitudes.empty(),
			"la ruta real de recepción del host rechaza el exceso fuera del margen y no crea una solicitud de lanzamiento");
		auto c2 = Create(hub, Role::Client, "aula", glm::vec3(1, -0.5f, 1.7f), &fabricas);
		std::vector<TestNode*> todos = { host.get(), c1.get(), c2.get() };
		ok(Esperar(todos, [&] { return host->red->IsActive() && c1->red->IsActive() && c2->red->IsActive() && host->red->GetDiagnosticInfo().remotos == 2 && c1->red->GetDiagnosticInfo().remotos >= 1; }), "los tres se conectan y se ven");
		bool lateClock = false;
		ok(Esperar(todos, [&] {
			RunClockState state;
			if (!c2->red->TakeRunClock(state)) return false;
			lateClock = state.elapsedMs == 123456u && (state.flags & 1u) != 0;
			return true;
		}) && lateClock && c2->red->HasAuthoritativeRunClock(), "cliente tardío recibe el reloj V9 actual del host");
		BroomPuzzleState lateBroom;
		ok(Esperar(todos, [&] { return c2->red->TakeBroomPuzzleState(lateBroom); }) &&
			lateBroom.cleanPermille == 1000 && lateBroom.flags == 0x07u,
			"cliente tardío recibe el snapshot vigente del puzle 3");
		netgame::SlidingPuzzleState lateSliding;
		ok(Esperar(todos, [&] { return c2->red->TakeSlidingPuzzleState(lateSliding); }) &&
			lateSliding.tiles == slidingAuthoritative.tiles && lateSliding.flags == slidingAuthoritative.flags,
			"cliente tardío recibe el mismo snapshot del puzle deslizante sin reiniciarlo");
		netgame::ChemicalPuzzleState lateChemical;
		ok(Esperar(todos, [&] { return c2->red->TakeChemicalPuzzleState(lateChemical); }) &&
			lateChemical.doses == chemicalHost.doses && lateChemical.result == 1 && lateChemical.flags == 1,
			"cliente tardío recupera mezcla, resolución y recompensa química vigentes desde el host");
		c2->red->TakeBroomPuzzleNarrative(puzzleCues);
		ok(puzzleCues.empty(), "el cliente tardío no reproduce cues narrativos pasados al sincronizar el snapshot");
		c2->red->TakePuzzleSanityPulses(sanityEvents);
		ok(sanityEvents.empty(), "el cliente tardío no repite pulsos visuales anteriores");
		netgame::HirityPresentationState lateHirity;
		ok(Esperar(todos, [&] { return c2->red->TakeHirityPresentation(lateHirity); }) &&
			lateHirity.flags == 1u && lateHirity.faceVariant == 12u,
			"cliente tardío recupera el estado de presentación vigente de Hirity");
		c2->red->TakeHirityDialogues(hirityEvents);
		ok(hirityEvents.empty(), "cliente tardío no reproduce cues de Hirity anteriores al snapshot");
		ok(fabricas == 3, "una fabrica de transporte por participante, solo al iniciar");
		const bool tardioEscena = Esperar(todos, [&] {
			c2->red->TakeSceneStates(estadosEscena);
			return std::any_of(estadosEscena.begin(), estadosEscena.end(), [&](const auto& e) {
				return e.id == caja.id && cerca(e.position, caja.position) && e.collisionKind == 1;
			});
		});
		ok(tardioEscena,
			"late join recibe el ultimo estado autoritativo");
		// Reutiliza 'finales' del estado anterior: drenar no debe reencolar su contenido antiguo.
		const bool tardioFisica = Esperar(todos, [&] {
			c2->red->TakeReliablePhysicsStates(finales);
			return std::any_of(finales.begin(), finales.end(), [&](const auto& estado) {
				return estado.objectId == enVuelo.objectId && estado.owner == peerC1;
			});
		});
		if (!tardioFisica)
		{
			const auto diag = c2->red->GetDiagnosticInfo();
			std::cerr << "late-join timeout: fase=" << static_cast<int>(diag.fase) << " peer=" << c2->red->LocalPeerId()
				<< " expected-owner=" << peerC1 << " dropped=" << diag.eventosDescartados << " ignorados=" << diag.eventosIgnorados << '\n';
			for (const auto& estado : finales)
				std::cerr << "late-join state: id=" << estado.objectId << " owner=" << estado.owner << " flags=" << int(estado.flags) << '\n';
		}
		ok(tardioFisica && finales.size() == 1 && finales[0].objectId == enVuelo.objectId && finales[0].owner == peerC1,
			"late join recibe el estado y propietario físico vigente");
		ok(Esperar(todos, [&] { return c1->red->Objeto().conocido && c2->red->Objeto().conocido; }), "recuperacion: los clientes conocen el objeto compartido");

		// jugadores remotos: nunca el propio
		ok(Esperar(todos, [&] { return host->red->RemotePlayersToDraw(Reloj()).size() == 2 && c1->red->RemotePlayersToDraw(Reloj()).size() == 2; }), "cada uno ve a los otros dos (host y el otro cliente)");
		bool propio = false;
		for (auto* n : todos) for (const auto& r : n->red->RemotePlayersToDraw(Reloj())) if (r.peer == n->red->LocalPeerId()) propio = true;
		ok(!propio, "nadie dibuja su propio avatar");
		// el movimiento de c2 llega interpolado a c1
		c2->pose = PoseEn(glm::vec3(1.0f, -0.5f, 1.7f));
		for (int i = 0; i < 10; ++i) { c2->pose = PoseEn(glm::vec3(1.0f + 0.1f * i, -0.5f, 1.7f)); for (auto* n : todos) n->Paso(); std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
		bool visto = false; PeerId idC2 = c2->red->LocalPeerId();
		for (const auto& r : c1->red->RemotePlayersToDraw(Reloj())) if (r.peer == idC2 && PositionOfPose(r.head).x > 1.05f) visto = true;
		ok(visto, "c1 ve moverse a c2");

		// puertas: el cliente solo pide; el host decide y todos convergen
		ok(c1->red->InterceptDoor(0), "cliente: la puerta no se alterna localmente");
		ok(!c1->puertas->v[0].abierta, "cliente: la puerta sigue cerrada hasta que decide el host");
		ok(Esperar(todos, [&] { return host->puertas->v[0].abierta && c1->puertas->v[0].abierta && c2->puertas->v[0].abierta; }), "host abre y difunde: los tres abiertos");
		c2->red->InterceptDoor(1);   // puerta_lab esta a 30 m: el host la rechaza
		Esperar(todos, [&] { return false; }, 0.3);
		ok(!host->puertas->v[1].abierta && !c2->puertas->v[1].abierta, "peticion fuera de alcance rechazada por el host");
		ok(host->red->GetDiagnosticInfo().eventosIgnorados >= 1, "el host cuenta las peticiones rechazadas");
		ok(!host->red->InterceptDoor(0), "host: alterna localmente");
		host->puertas->v[0].abierta = false;   // E del host
		ok(Esperar(todos, [&] { return !c1->puertas->v[0].abierta && !c2->puertas->v[0].abierta; }), "puerta del host se replica a los clientes");

		// objeto compartido: c1 lo coge; c2 no puede; al desconectarse c1 se libera
		const glm::vec3 posObj = host->red->Objeto().pos;
		const glm::vec3 desde = posObj - glm::vec3(0, 1.0f, 0.2f);   // mirando al objeto desde 1 m
		const glm::vec3 dir = glm::normalize(posObj - desde);
		c1->pose = PoseEn(desde, dir); c2->pose = PoseEn(desde + glm::vec3(0.3f, 0, 0), dir);
		ok(!c1->red->ToggleAnimatedObject(desde, glm::vec3(0, 0, 1), Reloj()), "no apuntando al objeto no se pide");
		ok(c1->red->ToggleAnimatedObject(desde, dir, Reloj()), "c1 pide el objeto");
		const PeerId id1 = c1->red->LocalPeerId();
		ok(Esperar(todos, [&] { return host->red->Objeto().dueno == id1 && c2->red->Objeto().dueno == id1 && c1->red->OwnsObject(); }), "c1 es dueno y todos lo saben");
		c2->red->ToggleAnimatedObject(desde, dir, Reloj());
		Esperar(todos, [&] { return false; }, 0.3);
		ok(host->red->Objeto().dueno == id1, "c2 no puede quitarselo a c1");
		const glm::vec3 destino = desde + dir * 1.5f;
		c1->red->UpdateCarry(desde, dir, Reloj());
		ok(Esperar(todos, [&] { return cerca(host->red->Objeto().pos, destino, 0.01f); }), "el dueno mueve el objeto y el host lo acepta");
		ok(Esperar(todos, [&] { return cerca(c2->red->Objeto().pos, destino, 0.01f); }), "los demas ven el movimiento");
		c1->red->Stop();   // c1 se desconecta con el objeto en la mano
		std::vector<TestNode*> resto = { host.get(), c2.get() };
		ok(Esperar(resto, [&] { return host->red->Objeto().dueno == kSinDueno && c2->red->Objeto().dueno == kSinDueno; }), "al desconectar el dueno se libera la propiedad");
		ok(Esperar(resto, [&] { return host->red->GetDiagnosticInfo().remotos == 1; }), "el host deja de interpolar al desconectado");
		c2->pose = PoseEn(desde, dir);
		ok(c2->red->ToggleAnimatedObject(desde, dir, Reloj()) && Esperar(resto, [&] { return c2->red->OwnsObject(); }), "otro jugador puede cogerlo despues");
		c2->red->ToggleAnimatedObject(desde, dir, Reloj());   // E de nuevo: soltar
		ok(Esperar(resto, [&] { return host->red->Objeto().dueno == kSinDueno; }), "soltar libera");

		// llegada tardia: recibe el estado actual
		host->puertas->v[1].abierta = true; host->puertas->v[1].punto = glm::vec3(0, 2, 1);
		ok(Esperar(resto, [&] { return c2->puertas->v[1].abierta; }), "puerta abierta replicada");
		auto c3 = Create(hub, Role::Client, "aula", glm::vec3(0, -1, 1.7f), &fabricas);
		resto.push_back(c3.get());
		ok(Esperar(resto, [&] { return c3->puertas->v[1].abierta && !c3->puertas->v[0].abierta && c3->red->Objeto().conocido; }), "quien llega tarde recibe el estado de puertas y objeto");

		// el host cae: los clientes pasan a Error y vuelven a controlar sus puertas
		host->red->Stop();
		std::vector<TestNode*> clientes = { c2.get(), c3.get() };
		ok(Esperar(clientes, [&] { return c2->red->GetDiagnosticInfo().fase == NetworkPhase::Error && c3->red->GetDiagnosticInfo().fase == NetworkPhase::Error; }), "si cae el host el cliente lo detecta");
		ok(!c2->red->InterceptDoor(0) && c2->red->RemotePlayersToDraw(Reloj()).empty(), "tras caer el host: control local y sin fantasmas");
		for (auto* n : { c2.get(), c3.get() }) n->red->Stop();
	}

	// ---------------- escena distinta: el host rechaza ----------------
	{
		auto hub = std::make_shared<Hub>();
		auto host = Create(hub, Role::Host, "aula", glm::vec3(0, 0, 1.7f));
		auto c = Create(hub, Role::Client, "otra_escena", glm::vec3(0, 0, 1.7f));
		std::vector<TestNode*> v = { host.get(), c.get() };
		ok(Esperar(v, [&] { return c->red->GetDiagnosticInfo().fase == NetworkPhase::Error; }), "escena distinta: el cliente queda en error");
		ok(c->red->GetDiagnosticInfo().mensaje.find("escena") != std::string::npos, "el mensaje explica el rechazo");
		host->red->Stop();
	}

	// ---------------- scene network fingerprint (ET2) ----------------
	{
		const auto stateWithIds = [](std::initializer_list<uint32_t> ids) {
			std::vector<SceneObjectState> state;
			for (uint32_t id : ids) { SceneObjectState object; object.id = id; state.push_back(object); }
			return state;
		};
		const auto state = stateWithIds({ 0x9ABCDEF0u, 0x12345678u, 0xCAFEBABEu, 0x01020304u });
		const std::string fingerprint = SceneNetworkFingerprint("aula", state);

		// Golden values produced by the pre-extraction function body (main.cpp at 9e13716).
		ok(fingerprint == "ET2-10187028", "fingerprint: golden value for unsorted multi-byte IDs");
		ok(SceneNetworkFingerprint("", {}) == "ET2-811C9DC5", "fingerprint: empty name and no IDs is the FNV-1a seed");

		ok(SceneNetworkFingerprint("aula", stateWithIds({ 0x01020304u, 0x12345678u, 0x9ABCDEF0u, 0xCAFEBABEu })) == fingerprint,
			"fingerprint: object order does not matter");
		ok(SceneNetworkFingerprint("aulb", state) != fingerprint, "fingerprint: scene name matters");
		ok(SceneNetworkFingerprint("aula", stateWithIds({ 0x9ABCDEF0u, 0x12345678u, 0xCAFEBABEu, 0x01020304u, 0x0BADF00Du })) != fingerprint,
			"fingerprint: adding an ID changes it");
		ok(SceneNetworkFingerprint("aula", stateWithIds({ 0x9ABCDEF0u, 0x12345678u, 0xCAFEBABEu })) != fingerprint,
			"fingerprint: removing an ID changes it");

		const std::string unnamed = SceneNetworkFingerprint("", state);
		ok(unnamed != fingerprint, "fingerprint: empty name differs from a named scene");
		for (const std::string& value : { fingerprint, unnamed })
			ok(value.size() == 12 && value.size() <= net::kMaxSceneIdLength && value.rfind("ET2-", 0) == 0 &&
				value.find_first_not_of("0123456789ABCDEF", 4) == std::string::npos,
				"fingerprint: ET2- prefix, 8 uppercase hex digits, fits the handshake");

		// Same inputs the game uses: file stem as name, captured architecture and objects (no animated).
		const std::filesystem::path scenePath =
			std::filesystem::path(ENTORNVGI_SOURCE_ASSETS_DIR) / "scenes" / "aula_informatica_calibrada.json";
		SceneData sceneData;
		std::string error;
		std::vector<SceneObjectState> sceneState;
		const bool captured = LoadSceneDataJson(scenePath, sceneData, error) &&
			scene_network_state::CaptureSceneNetworkStates(sceneData.objetos, sceneState);
		ok(captured, "fingerprint: calibrated scene loads and captures");
		const std::string sceneFingerprint = captured
			? SceneNetworkFingerprint(scenePath.stem().string(), sceneState) : std::string();
		ok(captured && !sceneFingerprint.empty() &&
			SceneNetworkFingerprint(scenePath.stem().string(), sceneState) == sceneFingerprint,
			"fingerprint: calibrated scene has a stable nonempty fingerprint");
	}

	// ---------------- throw charge arithmetic ----------------
	{
		using namespace game::interaction;
		ok(ThrowChargeFraction(0.0f) == 0.0f && cerca(ThrowChargeFraction(kMaxThrowChargeSeconds * 0.5f), 0.5f) &&
			ThrowChargeFraction(10.0f) == 1.0f && ThrowChargeFraction(-1.0f) == 0.0f,
			"throw charge: fraction is linear and clamped");
		ok(ThrowSpeed(0.0f) == 3.0f && ThrowSpeed(1.0f) == kRapidezMaximaLanzamiento,
			"throw charge: speed goes from 3 m/s to the host limit");
		ok(cerca(AdvanceThrowCharge(0.5f, 0.25f), 0.75f) && AdvanceThrowCharge(1.2f, 1.0f) == kMaxThrowChargeSeconds &&
			AdvanceThrowCharge(0.5f, -1.0f) == 0.5f, "throw charge: advance saturates and ignores negative delta");
		glm::vec3 velocity = glm::normalize(glm::vec3(0.3f, -0.7f, 0.2f)) * ThrowSpeed(1.0f);
		ok(ClampHostThrowSpeed(velocity), "throw charge: a full-charge throw is accepted by the host");
	}

	// ---------------- network session pure rules ----------------
	{
		using namespace netgame::session;
		net::PoseEntry pose;
		pose.head = ToTransform(glm::vec3(0.0f, 0.0f, 1.7f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
		pose.rightHand = ToTransform(glm::vec3(0.4f, 0.0f, 1.2f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
		const glm::vec3 ahead(0.0f, 1.0f, 0.0f);

		ok(RemoteGrabRayMatchesPose(glm::vec3(0.0f, 0.0f, 1.7f), ahead, pose), "session: ray from the peer head is accepted");
		ok(RemoteGrabRayMatchesPose(glm::vec3(0.4f, -0.84f, 1.2f), ahead, pose) &&
			!RemoteGrabRayMatchesPose(glm::vec3(0.4f, -0.86f, 1.2f), ahead, pose), "session: origin tolerance is 0.85 m");
		ok(RemoteGrabRayMatchesPose(glm::vec3(0.0f, 0.0f, 1.7f), glm::vec3(0.79f, 0.61f, 0.0f), pose) &&
			!RemoteGrabRayMatchesPose(glm::vec3(0.0f, 0.0f, 1.7f), glm::vec3(0.81f, 0.59f, 0.0f), pose),
			"session: alignment threshold is 0.60");
		ok(!RemoteGrabRayMatchesPose(glm::vec3(0.0f, 0.0f, 1.7f), glm::vec3(std::nanf("")), pose),
			"session: non-finite direction is rejected");

		ok(GrabAnchorsToHead(glm::vec3(0.0f, 0.0f, 1.7f), pose) && !GrabAnchorsToHead(glm::vec3(0.4f, 0.0f, 1.2f), pose),
			"session: grab anchors to the closest of head and hand");

		ok(ThrowChargeFromReleaseVelocity(glm::vec3(0.0f)) == 0.0f &&
			cerca(ThrowChargeFromReleaseVelocity(glm::vec3(0.0f, 9.0f, 0.0f)), 0.5f) &&
			ThrowChargeFromReleaseVelocity(glm::vec3(40.0f, 0.0f, 0.0f)) == 1.0f,
			"session: release velocity maps to a clamped throw charge");

		const glm::vec3 eye(1.0f, 2.0f, 1.7f);
		ok(cerca(SharedObjectSpawnPosition(eye, glm::vec3(3.0f, 0.0f, 5.0f)), glm::vec3(3.0f, 2.0f, 1.2f)),
			"session: shared object spawns 2 m ahead ignoring pitch");
		ok(cerca(SharedObjectSpawnPosition(eye, glm::vec3(0.0f, 0.0f, 1.0f)), glm::vec3(1.0f, 4.0f, 1.2f)),
			"session: looking straight up falls back to +Y");

		ok(PhysicsSnapshotTick(1.5) == 1500u && PhysicsSnapshotTick(4294967.5) == 204u,
			"session: snapshot tick is in milliseconds and wraps");
		ok(PhysicsStateFlags(false, kSinDueno) == 0 && PhysicsStateFlags(true, kSinDueno) == 1 &&
			PhysicsStateFlags(false, net::kHostPeerId) == 2 && PhysicsStateFlags(true, net::kHostPeerId) == 3,
			"session: flags encode activity and ownership");
	}

	if (fallos == 0) std::cout << "NetJuegoTests OK\n";
	return fallos == 0 ? 0 : 1;
}
