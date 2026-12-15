// NetJuegoLogica.h
// -----------------------------------------------------------------------------
// Logica PURA del multijugador del juego (sin OpenGL, sin Bullet, sin OpenXR, sin hilos): se prueba en
// tests/NetJuegoTests.cpp. Es el adaptador entre la capa de red estable (Network/) y el motor:
//   * configuracion offline/host/cliente, IP y puerto (linea de comandos y menu);
//   * conversion de poses PC y OpenXR -> protocolo (Z arriba, metros) SIN tocar la pose local;
//   * interpolacion de jugadores remotos a partir de snapshots a 20 Hz;
//   * puertas con IDs de escena y el host como autoridad;
//   * propiedad temporal de un objeto compartido de prueba (alcance, concesion, liberacion al desconectar).
// Convenio de ejes (igual que el motor): X derecha, Y adelante, Z ARRIBA. La rotacion de red es la del
// triedro (X=derecha, Y=adelante, Z=arriba): la identidad mira hacia +Y.
// Nada de esto se usa en modo Offline.
// -----------------------------------------------------------------------------
#pragma once

#include "networking/transport/NetProtocol.h"
#include "networking/transport/NetSession.h"
#include "src/vr/VrView.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace netgame
{
	// ------------------------------------------------------------------ configuracion
	constexpr uint16_t kPuertoPorDefecto = 7777;
	constexpr double kHzSubidaPose = 30.0;     // el cliente no envia mas de esto, aunque el juego vaya a 144 fps
	constexpr double kRetardoInterpolacion = 0.10;   // s: dos snapshots a 20 Hz

	struct NetworkConfig
	{
		net::Role rol = net::Role::Offline;   // OFFLINE por defecto: ni hilo, ni sockets, ni ENet
		std::string host = "127.0.0.1";       // solo cliente
		uint16_t puerto = kPuertoPorDefecto;
		std::string nombre = "jugador";
		bool cuboPrueba = false;              // cubo amarillo del test de replicacion: solo depuracion y tests
	};

	inline bool IsValidPort(long p) { return p >= 1 && p <= 65535; }

	inline bool IsValidIPv4Literal(const std::string& host)
	{
		if (host.find_first_not_of("0123456789.") != std::string::npos || host.find('.') == std::string::npos) return true; // nombre DNS
		size_t inicio = 0;
		for (int octeto = 0; octeto < 4; ++octeto)
		{
			const size_t fin = host.find('.', inicio);
			const size_t final = octeto == 3 ? host.size() : fin;
			if (final == std::string::npos || final == inicio || final - inicio > 3 || (octeto == 3 && fin != std::string::npos)) return false;
			unsigned valor = 0;
			for (size_t i = inicio; i < final; ++i) valor = valor * 10 + static_cast<unsigned>(host[i] - '0');
			if (valor > 255) return false;
			inicio = final + 1;
		}
		return true;
	}

	// "host" o "host:puerto" (IPv4 o nombre DNS). No acepta espacios ni caracteres raros.
	inline bool ParseEndpoint(const std::string& texto, std::string& host, uint16_t& puerto, std::string& error)
	{
		std::string h = texto; long p = puerto;
		const size_t dos = texto.rfind(':');
		if (dos != std::string::npos)
		{
			h = texto.substr(0, dos);
			const std::string ps = texto.substr(dos + 1);
			if (ps.empty() || ps.size() > 5 || !std::all_of(ps.begin(), ps.end(), [](char c) { return c >= '0' && c <= '9'; }))
			{ error = "Puerto no valido"; return false; }
			p = std::stol(ps);
		}
		if (h.empty() || h.size() > 253) { error = "IP o nombre de host vacio o demasiado largo"; return false; }
		if (!IsValidIPv4Literal(h)) { error = "La direccion IPv4 no es valida"; return false; }
		for (char c : h)
		{
			const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_';
			if (!ok) { error = "El host contiene caracteres no validos"; return false; }
		}
		if (!IsValidPort(p)) { error = "Puerto fuera de rango (1-65535)"; return false; }
		host = h; puerto = static_cast<uint16_t>(p);
		return true;
	}

	// --host [--port N] | --connect HOST[:PORT] [--name NOMBRE]. Sin argumentos de red: Offline.
	inline bool ParseArguments(int argc, char** argv, NetworkConfig& cfg, std::string& error)
	{
		NetworkConfig r;
		long puertoCli = -1; std::string endpoint;
		for (int i = 1; i < argc; ++i)
		{
			const std::string a = argv[i] ? argv[i] : "";
			auto valor = [&](std::string& out) { if (i + 1 >= argc) return false; out = argv[++i]; return true; };
			if (a == "--host") r.rol = net::Role::Host;
			else if (a == "--connect") { std::string v; if (!valor(v)) { error = "--connect necesita HOST[:PUERTO]"; return false; } r.rol = net::Role::Client; endpoint = v; }
			else if (a == "--port")
			{
				std::string v; if (!valor(v) || v.empty() || v.size() > 5 || !std::all_of(v.begin(), v.end(), [](char c) { return c >= '0' && c <= '9'; }))
				{ error = "--port necesita un numero"; return false; }
				puertoCli = std::stol(v);
				if (!IsValidPort(puertoCli)) { error = "Puerto fuera de rango (1-65535)"; return false; }
			}
			else if (a == "--name") { std::string v; if (!valor(v) || v.empty()) { error = "--name necesita un nombre"; return false; } r.nombre = v.substr(0, net::kMaxNameLength); }
		}
		if (puertoCli > 0) r.puerto = static_cast<uint16_t>(puertoCli);
		if (r.rol == net::Role::Client && !ParseEndpoint(endpoint, r.host, r.puerto, error)) return false;
		cfg = r;
		return true;
	}

	// ------------------------------------------------------------------ ids y payloads
	// FNV-1a de 32 bits: el ID de red de una puerta es el hash estable de su id de escena ("puerta_entrada").
	inline uint32_t HashId(const std::string& s)
	{
		uint32_t h = 2166136261u;
		for (unsigned char c : s) { h ^= c; h *= 16777619u; }
		return h;
	}
	constexpr uint32_t kObjetoPrueba = 0x53480001u;      // objeto compartido de prueba (usa +0..+3 en recuperacion)
	constexpr uint32_t kRangoReservadoIni = 0x53480000u, kRangoReservadoFin = 0x5348000Fu;
	inline bool IsReservedId(uint32_t id) { return id >= kRangoReservadoIni && id <= kRangoReservadoFin; }

	enum GameplayEvent : uint16_t
	{
		kEvPuertaSolicitud = 0x0100,   // cliente -> host: "alterna esta puerta" (target = ID de red de la puerta)
		kEvPuertaEstado    = 0x0101,   // host -> todos: payload u8 (1 = abierta)
		kEvPropSolicitar   = 0x0110,   // cliente -> host
		kEvPropLiberar     = 0x0111,   // cliente -> host
		kEvPropMover       = 0x0112,   // dueno -> host: 3 x f32
		kEvPropEstado      = 0x0113,   // host -> todos: u16 dueno (0xFFFF = nadie) + 3 x f32
		kEvEstadoObjetoEscena = 0x0120, // host -> cliente(s): estado fiable de un objeto JSON existente
		kEvSolicitarAgarreDinamico = 0x0130, // cliente -> host: solicita agarrar targetId
		kEvSolicitarSoltarDinamico = 0x0131, // cliente -> host: velocidad lineal (3 x f32)
		kEvPropiedadDinamica = 0x0132, // host -> todos: u16 propietario, 0xFFFF = libre
		kEvEstadoFisicoFinal = 0x0133, // host -> todos/cliente tardío: estado fiable y vigente
		kEvRelojPartida = 0x0140, // host -> todos: milisegundos u32 + flags running/finished/outcome
		kEvFaseSesion = 0x0141, // host -> todos/cliente tardio: fase autoritativa (1 byte)
		kEvPuzle3Estado = 0x0150, // host -> todos/cliente tardío: progreso y flags autoritativos
		kEvPuzle3EnviarCodigo = 0x0151, // cliente -> host: candidato ASCII de cuatro dígitos
		kEvPuzle3Narrativa = 0x0152, // host -> clientes actuales: cue narrativo único, no snapshot
		kEvHirityEstado = 0x0160, // host -> todos/cliente tardío: estado de presentación de Hirity
		kEvHirityDialogo = 0x0161, // host -> clientes actuales: cue de diálogo aceptado
		kEvHirityDialogoSolicitar = 0x0162, // cliente -> host: solicitud de un cue del catálogo
		kEvPulsoCorduraPuzle = 0x0170, // host -> clientes actuales: evento de puzle, no se reconstruye de snapshots
		kEvPuzle1Estado = 0x0180, // host -> todos/cliente tardío: tablero autoritativo + estado de llave
		kEvPuzle1Solicitud = 0x0181, // cliente -> host: pieza 1..15 o 0 para recoger la llave
		kEvPuzle2Estado = 0x0190, // host -> todos/cliente tardio: mezcla, validacion y recompensa
		kEvPuzle2Solicitud = 0x0191, // cliente -> host: accion validada de mezcla/recompensa
		kEvWaterEscapeRequest = 0x0192 // cliente -> host: rayo de uso del vaso; el host valida la victoria
	};

	struct ChemicalPuzzleState
	{
		std::array<uint16_t, 6> doses{};
		uint8_t result = 0; // 0 sin validar, 1 correcto, 2 incorrecto
		uint8_t flags = 0; // bit 0 tarjeta disponible, bit 1 recogida
	};

	inline bool IsValidChemicalPuzzleState(const ChemicalPuzzleState& s)
	{
		if (s.result > 2 || (s.flags & 0xFCu) != 0 || (s.flags & 3u) == 3u) return false;
		bool empty = true, correct = true;
		constexpr std::array<uint16_t, 6> expected{ 2, 3, 1, 4, 2, 4 };
		for (size_t i = 0; i < s.doses.size(); ++i) {
			if (s.doses[i] > 1000) return false;
			empty = empty && s.doses[i] == 0;
			correct = correct && s.doses[i] == expected[i];
		}
		if ((s.result == 1 && !correct) || (s.result == 2 && !empty)) return false;
		return s.flags == 0 || s.result == 1;
	}

	inline std::vector<uint8_t> EncodeChemicalPuzzleState(const ChemicalPuzzleState& s)
	{
		if (!IsValidChemicalPuzzleState(s)) return {};
		std::vector<uint8_t> out;
		out.reserve(14);
		for (uint16_t dose : s.doses) { out.push_back(uint8_t(dose)); out.push_back(uint8_t(dose >> 8)); }
		out.push_back(s.result); out.push_back(s.flags);
		return out;
	}

	inline bool DecodeChemicalPuzzleState(const std::vector<uint8_t>& payload, ChemicalPuzzleState& out)
	{
		if (payload.size() != 14) return false;
		ChemicalPuzzleState candidate;
		for (size_t i = 0; i < candidate.doses.size(); ++i)
			candidate.doses[i] = uint16_t(payload[i * 2] | (uint16_t(payload[i * 2 + 1]) << 8));
		candidate.result = payload[12]; candidate.flags = payload[13];
		if (!IsValidChemicalPuzzleState(candidate)) return false;
		out = candidate;
		return true;
	}

	// 1: verter (segundo byte = indice), 2: validar, 3: recoger recompensa.
	inline bool IsValidChemicalPuzzleRequest(const std::vector<uint8_t>& payload)
	{
		return payload.size() == 2 && ((payload[0] == 1 && payload[1] < 6) ||
			((payload[0] == 2 || payload[0] == 3) && payload[1] == 0));
	}

	struct SlidingPuzzleState
	{
		std::array<uint8_t, 16> tiles{ 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0 };
		// bit 0 llave disponible, bit 1 llave recogida, bit 2 puerta del laboratorio desbloqueada (gasta la llave),
		// bits 3 y 4 piezas escondidas 6 y 14 encontradas (el tablero no se mueve hasta tener las dos)
		uint8_t flags = 0;
	};

	// Valores de kEvPuzle1Solicitud ademas de 1..15 (mover pieza) y 0 (recoger la llave).
	inline constexpr uint8_t kSlidingRequestHiddenPiece6 = 16;
	inline constexpr uint8_t kSlidingRequestHiddenPiece14 = 17;

	inline bool IsValidSlidingPuzzleState(const SlidingPuzzleState& s)
	{
		if ((s.flags & 0xE0u) != 0 || (s.flags & 0x03u) == 0x03u) return false;
		if ((s.flags & 0x04u) != 0 && (s.flags & 0x02u) == 0) return false;   // sin llave recogida no hay puerta que desbloquear
		if ((s.flags & 0x07u) != 0 && (s.flags & 0x18u) != 0x18u) return false;   // sin las dos piezas no hay recompensa
		std::array<bool, 16> seen{};
		for (uint8_t tile : s.tiles) {
			if (tile > 15 || seen[tile]) return false;
			seen[tile] = true;
		}
		const bool solved = s.tiles == std::array<uint8_t, 16>{ 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0 };
		return (s.flags & 0x07u) == 0 || solved;
	}

	inline std::vector<uint8_t> EncodeSlidingPuzzleState(const SlidingPuzzleState& s)
	{
		if (!IsValidSlidingPuzzleState(s)) return {};
		std::vector<uint8_t> bytes(s.tiles.begin(), s.tiles.end());
		bytes.push_back(s.flags);
		return bytes;
	}

	inline bool DecodeSlidingPuzzleState(const std::vector<uint8_t>& payload, SlidingPuzzleState& out)
	{
		if (payload.size() != 17) return false;
		SlidingPuzzleState state;
		std::copy_n(payload.begin(), 16, state.tiles.begin());
		state.flags = payload[16];
		if (!IsValidSlidingPuzzleState(state)) return false;
		out = state;
		return true;
	}

	inline bool IsValidSlidingPuzzleMoveRequest(const std::vector<uint8_t>& payload)
	{
		return payload.size() == 1 && payload[0] <= kSlidingRequestHiddenPiece14;
	}

	struct BroomPuzzleState
	{
		uint16_t cleanPermille = 0;
		uint8_t flags = 0; // bit 0 escoba tomada, bit 1 código visible, bit 2 resuelto, bit 3 llave disponible, bit 4 llave recogida, bit 5 vaso de agua guardado (V7.5)
		uint8_t failedAttempts = 0;
	};

	inline bool IsValidBroomPuzzleState(const BroomPuzzleState& s)
	{
		return s.cleanPermille <= 1000 && (s.flags & 0xC0u) == 0 &&
			(((s.flags & 0x02u) != 0) == (s.cleanPermille == 1000)) &&
			(((s.flags & 0x1Cu) == 0) || ((s.flags & 0x02u) != 0)) &&
			(((s.flags & 0x10u) == 0) || ((s.flags & 0x08u) == 0)) &&
			(((s.flags & 0x20u) == 0) || ((s.flags & 0x04u) != 0));   // el vaso solo se guarda con la caja resuelta
	}

	inline std::vector<uint8_t> EncodeBroomPuzzleState(const BroomPuzzleState& s)
	{
		if (!IsValidBroomPuzzleState(s)) return {};
		return { uint8_t(s.cleanPermille), uint8_t(s.cleanPermille >> 8), s.flags, s.failedAttempts };
	}

	inline bool DecodeBroomPuzzleState(const std::vector<uint8_t>& payload, BroomPuzzleState& out)
	{
		if (payload.size() != 4) return false;
		BroomPuzzleState candidate;
		candidate.cleanPermille = uint16_t(payload[0] | (uint16_t(payload[1]) << 8));
		candidate.flags = payload[2]; candidate.failedAttempts = payload[3];
		if (!IsValidBroomPuzzleState(candidate)) return false;
		out = candidate;
		return true;
	}

	inline bool IsValidBroomPuzzleCode(const std::vector<uint8_t>& payload)
	{
		return payload.size() == 4 && std::all_of(payload.begin(), payload.end(), [](uint8_t c) { return c >= '0' && c <= '9'; });
	}

	struct HirityPresentationState
	{
		uint8_t flags = 0; // bit 0: descubierto; el dueño físico sigue en la réplica dinámica existente
		uint8_t faceVariant = 10;
		uint16_t gazeTargetPeer = net::kUnassignedPeerId;
	};

	inline bool IsValidHirityPresentationState(const HirityPresentationState& s)
	{
		return (s.flags & 0xFEu) == 0 && s.faceVariant <= 12 &&
			(s.gazeTargetPeer == net::kUnassignedPeerId || s.gazeTargetPeer <= net::kMaxPeerId);
	}

	inline std::vector<uint8_t> EncodeHirityPresentationState(const HirityPresentationState& s)
	{
		if (!IsValidHirityPresentationState(s)) return {};
		return { s.flags, s.faceVariant, uint8_t(s.gazeTargetPeer), uint8_t(s.gazeTargetPeer >> 8) };
	}

	inline bool DecodeHirityPresentationState(const std::vector<uint8_t>& payload, HirityPresentationState& out)
	{
		if (payload.size() != 4) return false;
		HirityPresentationState candidate;
		candidate.flags = payload[0]; candidate.faceVariant = payload[1];
		candidate.gazeTargetPeer = uint16_t(payload[2] | (uint16_t(payload[3]) << 8));
		if (!IsValidHirityPresentationState(candidate)) return false;
		out = candidate;
		return true;
	}

	inline bool IsValidHirityDialogueId(const std::vector<uint8_t>& payload)
	{
		return !payload.empty() && payload.size() <= 64 && std::all_of(payload.begin(), payload.end(), [](uint8_t c) {
			return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
		});
	}

	struct RunClockState { uint32_t elapsedMs = 0; uint8_t flags = 0; };
	enum class SessionPhase : uint8_t { Waiting = 0, Intro = 1, Active = 2, Finished = 3 };
	inline bool IsValidSessionPhase(SessionPhase phase)
	{
		return static_cast<uint8_t>(phase) <= static_cast<uint8_t>(SessionPhase::Finished);
	}
	inline std::vector<uint8_t> EncodeSessionPhase(SessionPhase phase)
	{
		return IsValidSessionPhase(phase) ? std::vector<uint8_t>{static_cast<uint8_t>(phase)} : std::vector<uint8_t>{};
	}
	inline bool DecodeSessionPhase(const std::vector<uint8_t>& payload, SessionPhase& phase)
	{
		if (payload.size() != 1 || payload[0] > static_cast<uint8_t>(SessionPhase::Finished)) return false;
		phase = static_cast<SessionPhase>(payload[0]);
		return true;
	}
	inline bool ClientMayControlWorld(bool isClient, bool hasAuthoritativeClock, bool hostRunning)
	{
		return !isClient || (hasAuthoritativeClock && hostRunning);
	}
	inline std::vector<uint8_t> EncodeRunClockState(uint32_t elapsedMs, bool running, bool finished, uint8_t outcome)
	{
		if (outcome > 2 || (running && finished)) return {};
		return { uint8_t(elapsedMs), uint8_t(elapsedMs >> 8), uint8_t(elapsedMs >> 16), uint8_t(elapsedMs >> 24),
			uint8_t((running ? 1 : 0) | (finished ? 2 : 0) | (outcome << 2)) };
	}
	inline bool DecodeRunClockState(const std::vector<uint8_t>& payload, RunClockState& state)
	{
		if (payload.size() != 5 || (payload[4] & 0xF0) != 0 || (payload[4] & 0x03) == 0x03 || (payload[4] >> 2) > 2) return false;
		state.elapsedMs = uint32_t(payload[0]) | (uint32_t(payload[1]) << 8) | (uint32_t(payload[2]) << 16) | (uint32_t(payload[3]) << 24);
		state.flags = payload[4];
		return true;
	}

	struct DynamicObjectRequest
	{
		uint32_t id = 0;
		net::PeerId peer = net::kUnassignedPeerId;
		bool grabActionHandle = false;
		glm::vec3 speed{ 0.0f }, origen{ 0.0f }, direccion{ 0.0f };
		bool desconexionPeer = false;
	};

	inline bool CanChargeThrow(bool agarreFisicoLocal, net::Role rol, uint32_t objetoPropio)
	{
		return agarreFisicoLocal || (rol == net::Role::Client && objetoPropio != 0);
	}

	inline bool IsNewerPhysicsState(uint32_t tickCandidato, bool hayEstado, uint32_t tickActual)
	{
		return !hayEstado || net::SeqNewer(tickCandidato, tickActual);
	}

	inline bool CanAcquireDynamic(net::PeerId propietarioActual, net::PeerId solicitante, uint32_t objetoYaSujeto)
	{
		return propietarioActual == net::kUnassignedPeerId && solicitante <= net::kMaxPeerId && objetoYaSujeto == 0;
	}

	inline double NextSnapshotTime(double tiempoAnterior, uint32_t tickAnterior, uint32_t tickNuevo)
	{
		return tiempoAnterior + static_cast<double>(static_cast<uint32_t>(tickNuevo - tickAnterior)) / 1000.0;
	}

	inline bool IsValidTransform(const net::Transform7& t);
	inline bool IsValidCoordinate(const glm::vec3& v);
	namespace detail { inline void WriteF32(std::vector<uint8_t>& b, float f); inline float ReadF32(const uint8_t* p); }

	inline bool IsValidPhysicsState(const net::DynamicStateEntry& e)
	{
		if (e.objectId == 0 || !IsValidTransform(e.transform) || (e.flags & ~uint8_t(3)) != 0 ||
			(e.owner != net::kUnassignedPeerId && e.owner > net::kMaxPeerId) ||
			((e.flags & 2) != 0) != (e.owner != net::kUnassignedPeerId)) return false;
		for (float v : e.linearVelocity) if (!std::isfinite(v) || std::fabs(v) > 1000.0f) return false;
		for (float v : e.angularVelocity) if (!std::isfinite(v) || std::fabs(v) > 1000.0f) return false;
		return true;
	}

	inline std::vector<uint8_t> EncodePhysicsState(const net::DynamicStateEntry& e)
	{
		std::vector<uint8_t> b;
		if (!IsValidPhysicsState(e)) return b;
		b.reserve(59);
		for (float f : e.transform.pos) detail::WriteF32(b, f);
		for (float f : e.transform.rot) detail::WriteF32(b, f);
		for (float f : e.linearVelocity) detail::WriteF32(b, f);
		for (float f : e.angularVelocity) detail::WriteF32(b, f);
		for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(e.tick >> (8 * i)));
		b.push_back(e.flags);
		b.push_back(static_cast<uint8_t>(e.owner & 0xFF)); b.push_back(static_cast<uint8_t>(e.owner >> 8));
		return b;
	}

	inline bool DecodePhysicsState(uint32_t id, const std::vector<uint8_t>& b, net::DynamicStateEntry& out)
	{
		if (b.size() != 59) return false;
		net::DynamicStateEntry e; e.objectId = id;
		std::size_t at = 0;
		for (float& f : e.transform.pos) { f = detail::ReadF32(&b[at]); at += 4; }
		for (float& f : e.transform.rot) { f = detail::ReadF32(&b[at]); at += 4; }
		for (float& f : e.linearVelocity) { f = detail::ReadF32(&b[at]); at += 4; }
		for (float& f : e.angularVelocity) { f = detail::ReadF32(&b[at]); at += 4; }
		for (int i = 0; i < 4; ++i) e.tick |= uint32_t(b[at++]) << (8 * i);
		e.flags = b[at++]; e.owner = static_cast<net::PeerId>(b[at] | (uint16_t(b[at + 1]) << 8));
		if (!IsValidPhysicsState(e)) return false;
		out = e; return true;
	}

	inline std::vector<uint8_t> EncodeInteractionRay(const glm::vec3& origen, const glm::vec3& direccion)
	{
		if (!IsValidCoordinate(origen) || !IsValidCoordinate(direccion) || glm::length(direccion) < 0.5f || glm::length(direccion) > 1.5f) return {};
		std::vector<uint8_t> b; b.reserve(24);
		for (float f : { origen.x, origen.y, origen.z, direccion.x, direccion.y, direccion.z }) detail::WriteF32(b, f);
		return b;
	}

	inline bool DecodeInteractionRay(const std::vector<uint8_t>& b, glm::vec3& origen, glm::vec3& direccion)
	{
		if (b.size() != 24) return false;
		origen = glm::vec3(detail::ReadF32(&b[0]), detail::ReadF32(&b[4]), detail::ReadF32(&b[8]));
		direccion = glm::vec3(detail::ReadF32(&b[12]), detail::ReadF32(&b[16]), detail::ReadF32(&b[20]));
		return IsValidCoordinate(origen) && IsValidCoordinate(direccion) && glm::length(direccion) >= 0.5f && glm::length(direccion) <= 1.5f;
	}

	struct OutputEvent { uint16_t tipo = 0; uint32_t objetivo = 0; std::vector<uint8_t> payload; };

	// El contrato de escena distingue solo cuerpos estáticos de cuerpos replicables;
	// la réplica conserva una subclase local conocida si el host aún reporta dynamic.
	inline uint8_t SceneCollisionType(bool presente, bool cuerpoDinamico)
	{
		return !presente ? 0 : (cuerpoDinamico ? 2 : 1);
	}

	// El protocolo solo reporta none/static/dynamic. Al aplicar el estado recibido,
	// conserva Rebotador únicamente si el host sigue marcando dynamic y ya existe en
	// la configuración local. En cualquier discrepancia manda el estado del host.
	template <typename BodyType>
	inline BodyType ReplicaPhysicsType(bool colisionHostPresente, uint8_t tipoHost,
		BodyType tipoLocal, BodyType dinamico, BodyType rebotador, BodyType estatico)
	{
		if (!colisionHostPresente || tipoHost != 2) return estatico;
		return tipoLocal == rebotador ? rebotador : dinamico;
	}

	// El foco pausa la simulación local offline/cliente, pero nunca la autoridad host.
	// El editor, la pausa explícita y salir de PLAY sí la congelan para todos.
	inline bool ShouldPauseGameWorld(bool enPlay, bool editorActivo, bool pausaExplicita,
		bool tieneFoco, bool sesionXRActiva, bool esHost)
	{
		return !enPlay || editorActivo || pausaExplicita ||
			(!tieneFoco && !sesionXRActiva && !esHost);
	}

	constexpr float kRapidezMaximaLanzamiento = 15.0f;
	constexpr float kMargenRedondeoLanzamiento = 1e-4f;
	inline bool IsValidCoordinate(const glm::vec3& v);

	// Admite únicamente el pequeño exceso que puede introducir float32 al normalizar
	// y escalar el lanzamiento máximo; velocidades mayores se rechazan sin cambiar.
	inline bool ClampHostThrowSpeed(glm::vec3& speed)
	{
		if (!IsValidCoordinate(speed)) return false;
		const float rapidez = glm::length(speed);
		if (!std::isfinite(rapidez) || rapidez > kRapidezMaximaLanzamiento + kMargenRedondeoLanzamiento)
			return false;
		if (rapidez > kRapidezMaximaLanzamiento)
			speed *= kRapidezMaximaLanzamiento / rapidez;
		return true;
	}

	template <typename T, typename IdFn, typename ReplicableFn>
	inline bool UniqueNetworkObjectIndex(uint32_t id, const std::vector<T>& objetos, IdFn hashId,
		ReplicableFn esReplicable, std::size_t& indice)
	{
		std::size_t encontrados = 0;
		for (std::size_t i = 0; i < objetos.size(); ++i)
			if (hashId(objetos[i]) == id) { indice = i; ++encontrados; }
		return encontrados == 1 && indice < objetos.size() && esReplicable(objetos[indice]);
	}

	// Estado replicable de un objeto OBJ existente. El identificador se deriva del id
	// persistente del JSON; no depende del orden de las listas ni de punteros de Bullet.
	struct SceneObjectState
	{
		uint32_t id = 0;
		glm::vec3 position{ 0.0f }, eulerRotation{ 0.0f }, escala{ 1.0f };
		bool hasCollision = false;
		uint8_t collisionKind = 0; // 0 = none, 1 = static, 2 = dynamic
		glm::vec3 halfExtents{ 0.5f }, desplazamiento{ 0.0f };
		float masa = 0.0f;
	};

	inline bool IsValidSceneObjectState(const SceneObjectState& e)
	{
		if (e.id == 0 || IsReservedId(e.id)) return false;
		auto vectorValido = [](const glm::vec3& v, float maximo)
		{
			return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
				std::fabs(v.x) <= maximo && std::fabs(v.y) <= maximo && std::fabs(v.z) <= maximo;
		};
		if (!vectorValido(e.position, net::kMaxCoordinate) || !vectorValido(e.eulerRotation, 360000.0f) ||
			!vectorValido(e.escala, 10000.0f) || e.escala.x == 0.0f || e.escala.y == 0.0f || e.escala.z == 0.0f ||
			!std::isfinite(e.masa) || e.masa < 0.0f || e.masa > 1000000.0f) return false;
		if (!e.hasCollision) return e.collisionKind == 0;
		return (e.collisionKind == 1 || e.collisionKind == 2) &&
			vectorValido(e.halfExtents, 10000.0f) && e.halfExtents.x > 0.0f && e.halfExtents.y > 0.0f && e.halfExtents.z > 0.0f &&
			vectorValido(e.desplazamiento, net::kMaxCoordinate) &&
			(e.collisionKind != 2 || e.masa > 0.0f);
	}

	inline bool SameSceneObjectState(const SceneObjectState& a, const SceneObjectState& b)
	{
		return a.id == b.id && a.position == b.position && a.eulerRotation == b.eulerRotation && a.escala == b.escala &&
			a.hasCollision == b.hasCollision && a.collisionKind == b.collisionKind &&
			a.halfExtents == b.halfExtents && a.desplazamiento == b.desplazamiento && a.masa == b.masa;
	}

	inline std::string SceneNetworkFingerprint(const std::string& sceneName, const std::vector<SceneObjectState>& sceneState)
	{
		// El saludo ENet solo admite 64 bytes. Un fingerprint compacto del nombre de
		// escena y del conjunto de IDs persistentes detecta JSON incompatibles al entrar.
		uint32_t hash = 2166136261u;
		auto mix = [&hash](uint8_t byte) { hash = (hash ^ byte) * 16777619u; };
		for (unsigned char c : sceneName) mix(c);
		std::vector<uint32_t> ids;
		ids.reserve(sceneState.size());
		for (const auto& object : sceneState) ids.push_back(object.id);
		std::sort(ids.begin(), ids.end());
		for (uint32_t id : ids)
			for (unsigned int shift = 0; shift < 32; shift += 8)
				mix(static_cast<uint8_t>((id >> shift) & 0xFFu));
		char result[16];
		std::snprintf(result, sizeof(result), "ET2-%08X", hash);
		return result;
	}

	inline std::vector<uint8_t> EncodeSceneObjectState(const SceneObjectState& e)
	{
		std::vector<uint8_t> b;
		if (!IsValidSceneObjectState(e)) return b;
		b.reserve(66);
		for (float f : { e.position.x, e.position.y, e.position.z, e.eulerRotation.x, e.eulerRotation.y, e.eulerRotation.z,
			e.escala.x, e.escala.y, e.escala.z, e.halfExtents.x, e.halfExtents.y, e.halfExtents.z,
			e.desplazamiento.x, e.desplazamiento.y, e.desplazamiento.z, e.masa }) detail::WriteF32(b, f);
		b.push_back(e.hasCollision ? 1 : 0);
		b.push_back(e.collisionKind);
		return b;
	}

	inline bool DecodeSceneObjectState(uint32_t id, const std::vector<uint8_t>& b, SceneObjectState& out)
	{
		if (b.size() != 66) return false;
		SceneObjectState e; e.id = id;
		float* valores[] = { &e.position.x, &e.position.y, &e.position.z, &e.eulerRotation.x, &e.eulerRotation.y, &e.eulerRotation.z,
			&e.escala.x, &e.escala.y, &e.escala.z, &e.halfExtents.x, &e.halfExtents.y, &e.halfExtents.z,
			&e.desplazamiento.x, &e.desplazamiento.y, &e.desplazamiento.z, &e.masa };
		for (std::size_t i = 0; i < 16; ++i) *valores[i] = detail::ReadF32(&b[i * 4]);
		if (b[64] > 1) return false;
		e.hasCollision = b[64] != 0; e.collisionKind = b[65];
		if (!IsValidSceneObjectState(e)) return false;
		out = e;
		return true;
	}

	inline bool IsValidCoordinate(const glm::vec3& v)
	{
		return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
			std::fabs(v.x) <= net::kMaxCoordinate && std::fabs(v.y) <= net::kMaxCoordinate && std::fabs(v.z) <= net::kMaxCoordinate;
	}

	namespace detail
	{
		inline void WriteU16(std::vector<uint8_t>& b, uint16_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }
		inline void WriteF32(std::vector<uint8_t>& b, float f) { uint32_t u; std::memcpy(&u, &f, 4); for (int i = 0; i < 4; ++i) b.push_back(uint8_t(u >> (8 * i))); }
		inline uint16_t ReadU16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
		inline float ReadF32(const uint8_t* p) { uint32_t u = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); float f; std::memcpy(&f, &u, 4); return f; }
	}

	inline std::vector<uint8_t> EncodeVec3(const glm::vec3& v)
	{
		std::vector<uint8_t> b; detail::WriteF32(b, v.x); detail::WriteF32(b, v.y); detail::WriteF32(b, v.z); return b;
	}
	inline bool DecodeVec3(const std::vector<uint8_t>& b, glm::vec3& v)
	{
		if (b.size() != 12) return false;
		glm::vec3 t(detail::ReadF32(&b[0]), detail::ReadF32(&b[4]), detail::ReadF32(&b[8]));
		if (!IsValidCoordinate(t)) return false;
		v = t; return true;
	}
	constexpr net::PeerId kSinDueno = net::kUnassignedPeerId;
	inline std::vector<uint8_t> EncodeObjectState(net::PeerId dueno, const glm::vec3& p)
	{
		std::vector<uint8_t> b; detail::WriteU16(b, dueno);
		const auto v = EncodeVec3(p); b.insert(b.end(), v.begin(), v.end()); return b;
	}
	inline bool DecodeObjectState(const std::vector<uint8_t>& b, net::PeerId& dueno, glm::vec3& p)
	{
		if (b.size() != 14) return false;
		const net::PeerId d = detail::ReadU16(&b[0]);
		if (d != kSinDueno && d > net::kMaxPeerId) return false;
		glm::vec3 t; if (!DecodeVec3(std::vector<uint8_t>(b.begin() + 2, b.end()), t)) return false;
		dueno = d; p = t; return true;
	}

	// ------------------------------------------------------------------ poses (PC y OpenXR -> red)
	inline net::Transform7 ToTransform(const glm::vec3& p, const glm::quat& q)
	{
		net::Transform7 t; t.pos[0] = p.x; t.pos[1] = p.y; t.pos[2] = p.z;
		const glm::quat n = glm::normalize(q);
		t.rot[0] = n.x; t.rot[1] = n.y; t.rot[2] = n.z; t.rot[3] = n.w;
		return t;
	}
	inline glm::vec3 PositionOfPose(const net::Transform7& t) { return glm::vec3(t.pos[0], t.pos[1], t.pos[2]); }
	inline glm::quat RotationOfPose(const net::Transform7& t)
	{
		glm::quat q(t.rot[3], t.rot[0], t.rot[1], t.rot[2]);   // glm: w,x,y,z
		const float l = glm::length(q);
		return l > 1e-6f ? q / l : glm::quat(1, 0, 0, 0);
	}
	inline bool IsValidTransform(const net::Transform7& t)
	{
		for (float f : t.pos) if (!std::isfinite(f) || std::fabs(f) > net::kMaxCoordinate) return false;
		float n2 = 0; for (float f : t.rot) { if (!std::isfinite(f)) return false; n2 += f * f; }
		return n2 > 1e-6f;
	}
	inline bool IsValidPose(const net::PoseEntry& p) { return IsValidTransform(p.head) && IsValidTransform(p.leftHand) && IsValidTransform(p.rightHand); }

	// Rotacion del triedro (derecha, adelante, arriba) con Z como vertical. Robusto si 'adelante' es casi vertical.
	inline glm::quat RotationFromForward(const glm::vec3& adelante)
	{
		glm::vec3 f = adelante;
		if (!(glm::length(f) > 1e-6f)) f = glm::vec3(0, 1, 0);
		f = glm::normalize(f);
		glm::vec3 d = glm::cross(f, glm::vec3(0, 0, 1));
		d = glm::length(d) > 1e-4f ? glm::normalize(d) : glm::vec3(1, 0, 0);
		const glm::vec3 a = glm::cross(d, f);
		return glm::normalize(glm::quat_cast(glm::mat3(d, f, a)));
	}

	// ADAPTADOR PC: ojos y direccion de mirada de la camara FPS. Las manos son un offset fijo respecto a la cabeza.
	// Solo LEE la camara: no modifica nada del jugador local.
	inline bool PoseFromDesktop(const glm::vec3& ojos, const glm::vec3& adelante, net::PoseEntry& out)
	{
		if (!IsValidCoordinate(ojos) || !std::isfinite(adelante.x + adelante.y + adelante.z)) return false;
		const glm::quat q = RotationFromForward(adelante);
		const glm::vec3 der = q * glm::vec3(1, 0, 0), fwd = q * glm::vec3(0, 1, 0), arr = q * glm::vec3(0, 0, 1);
		out = net::PoseEntry{};
		out.head = ToTransform(ojos, q);
		out.rightHand = ToTransform(ojos + der * 0.22f + fwd * 0.35f - arr * 0.30f, q);
		out.leftHand = ToTransform(ojos - der * 0.22f + fwd * 0.35f - arr * 0.30f, q);
		return true;
	}

	// ADAPTADOR OpenXR: poses del espacio de OpenXR + el mismo Anclaje que usa el render -> mundo del motor.
	// Rotacion de red = rotacion de mundo del dispositivo * (cambio de ejes OpenXR local -> triedro de red).
	inline net::Transform7 TransformFromXr(const vr::XrPose& pose, const vr::Anchor& anclaje)
	{
		const glm::mat4 m = vr::EyeWorld(pose, anclaje);
		const glm::mat3 xrAEjesRed(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));   // X->X, Y(red)->-Z(xr), Z(red)->Y(xr)
		return ToTransform(glm::vec3(m[3]), glm::quat_cast(glm::mat3(m) * xrAEjesRed));
	}
	// Si un mando no esta disponible se usa el offset de PC respecto a la cabeza.
	inline bool PoseFromVr(const vr::XrPose& cabeza, const vr::XrPose* izq, const vr::XrPose* der,
		const vr::Anchor& anclaje, net::PoseEntry& out)
	{
		net::PoseEntry base;
		base.head = TransformFromXr(cabeza, anclaje);
		if (!IsValidTransform(base.head)) return false;
		const glm::vec3 fwd = RotationOfPose(base.head) * glm::vec3(0, 1, 0);
		net::PoseEntry fallback;
		if (!PoseFromDesktop(PositionOfPose(base.head), fwd, fallback)) return false;
		base.leftHand = izq ? TransformFromXr(*izq, anclaje) : fallback.leftHand;
		base.rightHand = der ? TransformFromXr(*der, anclaje) : fallback.rightHand;
		if (!IsValidTransform(base.leftHand)) base.leftHand = fallback.leftHand;
		if (!IsValidTransform(base.rightHand)) base.rightHand = fallback.rightHand;
		out = base;
		return true;
	}

	// ------------------------------------------------------------------ interpolacion de remotos
	inline bool SamePose(const net::PoseEntry& a, const net::PoseEntry& b)
	{
		return std::memcmp(&a.head, &b.head, sizeof(net::Transform7)) == 0 &&
			std::memcmp(&a.leftHand, &b.leftHand, sizeof(net::Transform7)) == 0 &&
			std::memcmp(&a.rightHand, &b.rightHand, sizeof(net::Transform7)) == 0;
	}

	inline net::Transform7 BlendTransform(const net::Transform7& a, const net::Transform7& b, float t)
	{
		const glm::vec3 p = glm::mix(PositionOfPose(a), PositionOfPose(b), t);
		return ToTransform(p, glm::slerp(RotationOfPose(a), RotationOfPose(b), t));
	}
	inline net::PoseEntry BlendPose(const net::PoseEntry& a, const net::PoseEntry& b, float t)
	{
		net::PoseEntry r; r.peer = b.peer;
		r.head = BlendTransform(a.head, b.head, t);
		r.leftHand = BlendTransform(a.leftHand, b.leftHand, t);
		r.rightHand = BlendTransform(a.rightHand, b.rightHand, t);
		return r;
	}

	// Guarda las ultimas muestras (con su hora de llegada) de cada jugador remoto y las reproduce con un
	// retraso fijo: lerp de posicion + slerp de rotacion. Sin extrapolar: tras la ultima muestra se mantiene.
	class RemoteInterpolator
	{
	public:
		static constexpr size_t kMaxMuestras = 8;

		// 'snapshot' = RemotePoses() del servicio. El jugador local se excluye SIEMPRE (nunca se dibuja ni se
		// interpola el propio). Los peers que ya no estan en el snapshot se descartan.
		void Update(const std::map<net::PeerId, net::PoseEntry>& snapshot, net::PeerId local, double ahora)
		{
			for (auto it = datos_.begin(); it != datos_.end();)
				if (snapshot.find(it->first) == snapshot.end()) it = datos_.erase(it); else ++it;
			for (const auto& kv : snapshot)
			{
				if (kv.first == local || kv.first == net::kUnassignedPeerId || !IsValidPose(kv.second)) continue;
				auto& cola = datos_[kv.first];
				if (!cola.empty() && SamePose(cola.back().pose, kv.second)) continue;
				cola.push_back({ ahora, kv.second });
				while (cola.size() > kMaxMuestras) cola.pop_front();
			}
		}
		void RemoveEntry(net::PeerId p) { datos_.erase(p); }
		void ClearState() { datos_.clear(); }
		size_t Count() const { return datos_.size(); }
		std::vector<net::PeerId> Peers() const { std::vector<net::PeerId> v; for (const auto& kv : datos_) v.push_back(kv.first); return v; }

		bool SampleAt(net::PeerId peer, double ahora, net::PoseEntry& out) const
		{
			const auto it = datos_.find(peer);
			if (it == datos_.end() || it->second.empty()) return false;
			const auto& c = it->second;
			const double t = ahora - kRetardoInterpolacion;
			if (t <= c.front().t) { out = c.front().pose; out.peer = peer; return true; }
			if (t >= c.back().t) { out = c.back().pose; out.peer = peer; return true; }
			for (size_t i = 1; i < c.size(); ++i)
				if (t <= c[i].t)
				{
					const double span = c[i].t - c[i - 1].t;
					const float f = span > 1e-9 ? static_cast<float>((t - c[i - 1].t) / span) : 1.0f;
					out = BlendPose(c[i - 1].pose, c[i].pose, std::clamp(f, 0.0f, 1.0f)); out.peer = peer; return true;
				}
			out = c.back().pose; out.peer = peer; return true;
		}
	private:
		struct PoseSample { double t; net::PoseEntry pose; };
		std::map<net::PeerId, std::deque<PoseSample>> datos_;
	};

	// ------------------------------------------------------------------ puertas (host = autoridad)
	class ISceneDoors
	{
	public:
		virtual ~ISceneDoors() = default;
		virtual size_t Count() const = 0;
		virtual std::string Id(size_t i) const = 0;              // id estable de escena
		virtual bool IsOpen(size_t i) const = 0;                // abierta o abriendose
		virtual void SetOpen(size_t i, bool abrir) = 0;     // idempotente
		virtual glm::vec3 Point(size_t i) const = 0;             // punto de interaccion (mundo, Z arriba)
		// Solo el host: false si la puerta cerrada esta bloqueada y no puede abrirse ahora (p. ej. falta la llave).
		// Si la puerta se desbloquea con esta peticion, quien implementa consume la llave aqui, una sola vez.
		virtual bool MayOpen(size_t) { return true; }
	};

	enum class RequestResult { Applied, UnknownId, OutOfReach, NoPose, NotOwner, Busy, Invalid, Locked };

	class DoorSync
	{
	public:
		static constexpr float kAlcanceHost = 3.0f;   // RADIO_INTERACCION (2 m) + margen de latencia

		// Construye la tabla ID de red -> puerta. Devuelve false (y 'error') si hay IDs repetidos, colisiones de
		// hash o IDs reservados; las puertas conflictivas quedan EXCLUIDAS de la red (siguen funcionando en local).
		bool RebuildScene(const ISceneDoors& p, std::string& error)
		{
			porId_.clear(); idDe_.assign(p.Count(), 0); ultimo_.assign(p.Count(), -1);
			std::map<uint32_t, int> cuenta; error.clear();
			std::map<std::string, int> nombres;
			for (size_t i = 0; i < p.Count(); ++i)
			{
				const std::string n = p.Id(i);
				const uint32_t h = HashId(n);
				++cuenta[h]; ++nombres[n];
				idDe_[i] = h;
			}
			bool todoBien = true;
			for (size_t i = 0; i < p.Count(); ++i)
			{
				const std::string n = p.Id(i);
				if (n.empty() || nombres[n] > 1 || cuenta[idDe_[i]] > 1 || IsReservedId(idDe_[i]))
				{ error += (error.empty() ? "" : "; ") + std::string("puerta '") + n + "' excluida de la red (id vacio/repetido/colision)"; todoBien = false; continue; }
				porId_[idDe_[i]] = i; ultimo_[i] = p.IsOpen(i) ? 1 : 0;
			}
			return todoBien;
		}
		size_t Count() const { return porId_.size(); }
		bool IndexOf(uint32_t id, size_t& idx) const { auto it = porId_.find(id); if (it == porId_.end()) return false; idx = it->second; return true; }
		uint32_t NetworkId(size_t idx) const { return idx < idDe_.size() ? idDe_[idx] : 0; }
		bool IsOnline(size_t idx) const { return idx < idDe_.size() && porId_.count(idDe_[idx]) > 0; }

		static OutputEvent PendingRequest(uint32_t id) { OutputEvent e; e.tipo = kEvPuertaSolicitud; e.objetivo = id; return e; }

		// HOST: valida y aplica. 'cabeza' = ultima pose conocida del solicitante (nullptr si no hay).
		RequestResult HostHandleRequest(ISceneDoors& p, uint32_t id, const glm::vec3* cabeza)
		{
			size_t i; if (!IndexOf(id, i) || i >= p.Count()) return RequestResult::UnknownId;
			if (!cabeza) return RequestResult::NoPose;
			if (glm::distance(*cabeza, p.Point(i)) > kAlcanceHost) return RequestResult::OutOfReach;
			if (!p.IsOpen(i) && !p.MayOpen(i)) return RequestResult::Locked;
			p.SetOpen(i, !p.IsOpen(i));
			return RequestResult::Applied;
		}
		// HOST: emite el estado de las puertas que cambiaron (por E del host, por clientes o por depuracion).
		void HostDetectChanges(const ISceneDoors& p, std::vector<OutputEvent>& out)
		{
			for (const auto& kv : porId_)
			{
				const size_t i = kv.second; if (i >= p.Count()) continue;
				const int abierta = p.IsOpen(i) ? 1 : 0;
				if (abierta == ultimo_[i]) continue;
				ultimo_[i] = abierta;
				OutputEvent e; e.tipo = kEvPuertaEstado; e.objetivo = kv.first; e.payload = { uint8_t(abierta) };
				out.push_back(std::move(e));
			}
		}
		// CLIENTE: aplica el estado que dicta el host (idempotente).
		bool ApplyState(ISceneDoors& p, uint32_t id, const std::vector<uint8_t>& payload)
		{
			size_t i; if (payload.size() != 1 || payload[0] > 1 || !IndexOf(id, i) || i >= p.Count()) return false;
			p.SetOpen(i, payload[0] == 1);
			return true;
		}
		void RecoveryState(const ISceneDoors& p, std::vector<net::StateEntry>& out) const
		{
			for (const auto& kv : porId_) if (kv.second < p.Count()) out.push_back({ kv.first, p.IsOpen(kv.second) ? 1 : 0 });
		}
		void ApplyRecovery(ISceneDoors& p, const std::vector<net::StateEntry>& v)
		{
			for (const auto& e : v) { size_t i; if (IndexOf(e.objectId, i) && i < p.Count() && (e.value == 0 || e.value == 1)) p.SetOpen(i, e.value == 1); }
		}
	private:
		std::map<uint32_t, size_t> porId_;
		std::vector<uint32_t> idDe_;
		std::vector<int> ultimo_;
	};

	// ------------------------------------------------------------------ propiedad temporal de objetos
	struct SharedObject
	{
		uint32_t id = 0; glm::vec3 pos{ 0 };
		net::PeerId dueno = kSinDueno; double expira = 0.0;
	};

	// Solo la usa el HOST. Un objeto tiene como mucho un dueno; la propiedad es una CONCESION que caduca si
	// el dueno deja de moverlo, y se libera al soltar, al caducar o al desconectarse.
	class OwnershipArbiter
	{
	public:
		static constexpr float kAlcance = 3.0f;          // cabeza <-> objeto para pedirlo
		static constexpr float kAlcanceAcarreo = 4.0f;   // cabeza <-> objeto mientras se mueve
		static constexpr float kSaltoMaximo = 5.0f;      // m entre dos movimientos consecutivos
		static constexpr double kConcesion = 10.0;       // s sin moverlo = se libera

		void DefineAnimation(uint32_t id, const glm::vec3& pos) { SharedObject o; o.id = id; o.pos = pos; obj_[id] = o; cambios_.push_back(id); }
		const SharedObject* Buscar(uint32_t id) const { auto it = obj_.find(id); return it == obj_.end() ? nullptr : &it->second; }

		RequestResult RequestToggle(uint32_t id, net::PeerId quien, const glm::vec3* cabeza, double ahora)
		{
			auto it = obj_.find(id); if (it == obj_.end()) return RequestResult::UnknownId;
			if (!cabeza || !IsValidCoordinate(*cabeza)) return RequestResult::NoPose;
			SharedObject& o = it->second;
			if (o.dueno != kSinDueno && o.dueno != quien) return RequestResult::Busy;
			if (glm::distance(*cabeza, o.pos) > kAlcance) return RequestResult::OutOfReach;
			if (o.dueno != quien) { o.dueno = quien; cambios_.push_back(id); }
			o.expira = ahora + kConcesion;
			return RequestResult::Applied;
		}
		RequestResult ReleaseGpu(uint32_t id, net::PeerId quien)
		{
			auto it = obj_.find(id); if (it == obj_.end()) return RequestResult::UnknownId;
			if (it->second.dueno != quien) return RequestResult::NotOwner;
			it->second.dueno = kSinDueno; cambios_.push_back(id);
			return RequestResult::Applied;
		}
		RequestResult Move(uint32_t id, net::PeerId quien, const glm::vec3& nueva, const glm::vec3* cabeza, double ahora)
		{
			auto it = obj_.find(id); if (it == obj_.end()) return RequestResult::UnknownId;
			SharedObject& o = it->second;
			if (o.dueno != quien) return RequestResult::NotOwner;
			if (!IsValidCoordinate(nueva)) return RequestResult::Invalid;
			if (!cabeza || !IsValidCoordinate(*cabeza)) return RequestResult::NoPose;
			if (glm::distance(*cabeza, nueva) > kAlcanceAcarreo || glm::distance(o.pos, nueva) > kSaltoMaximo) return RequestResult::OutOfReach;
			o.pos = nueva; o.expira = ahora + kConcesion; cambios_.push_back(id);
			return RequestResult::Applied;
		}
		// Desconexion o expulsion: libera todo lo que tuviera ese jugador.
		void OnPeerLeft(net::PeerId p)
		{
			for (auto& kv : obj_) if (kv.second.dueno == p) { kv.second.dueno = kSinDueno; cambios_.push_back(kv.first); }
		}
		void Tick(double ahora)
		{
			for (auto& kv : obj_) if (kv.second.dueno != kSinDueno && ahora > kv.second.expira) { kv.second.dueno = kSinDueno; cambios_.push_back(kv.first); }
		}
		// Ids cambiados desde la ultima llamada (sin repetidos) para difundirlos.
		std::vector<uint32_t> TakeChanges()
		{
			std::vector<uint32_t> r; for (uint32_t id : cambios_) if (std::find(r.begin(), r.end(), id) == r.end()) r.push_back(id);
			cambios_.clear(); return r;
		}
		void RecoveryState(std::vector<net::StateEntry>& out) const
		{
			for (const auto& kv : obj_)
			{
				const SharedObject& o = kv.second;
				out.push_back({ o.id, o.dueno == kSinDueno ? 0 : int32_t(o.dueno) + 1 });
				out.push_back({ o.id + 1, int32_t(std::lround(o.pos.x * 1000.0f)) });
				out.push_back({ o.id + 2, int32_t(std::lround(o.pos.y * 1000.0f)) });
				out.push_back({ o.id + 3, int32_t(std::lround(o.pos.z * 1000.0f)) });
			}
		}
	private:
		std::map<uint32_t, SharedObject> obj_;
		std::vector<uint32_t> cambios_;
	};

	inline OutputEvent ObjectStateEvent(const SharedObject& o)
	{
		OutputEvent e; e.tipo = kEvPropEstado; e.objetivo = o.id; e.payload = EncodeObjectState(o.dueno, o.pos); return e;
	}

	// Vista del objeto en el CLIENTE (y en el host para dibujar): refleja lo que dicta el host.
	struct SharedObjectView
	{
		bool conocido = false; net::PeerId dueno = kSinDueno; glm::vec3 pos{ 0 };

		bool ApplyState(const std::vector<uint8_t>& payload)
		{
			net::PeerId d; glm::vec3 p; if (!DecodeObjectState(payload, d, p)) return false;
			conocido = true; dueno = d; pos = p; return true;
		}
		bool ApplyRecovery(const std::vector<net::StateEntry>& v)
		{
			int hay = 0; int32_t d = 0, x = 0, y = 0, z = 0;
			for (const auto& e : v)
			{
				if (e.objectId == kObjetoPrueba) { d = e.value; ++hay; }
				else if (e.objectId == kObjetoPrueba + 1) { x = e.value; ++hay; }
				else if (e.objectId == kObjetoPrueba + 2) { y = e.value; ++hay; }
				else if (e.objectId == kObjetoPrueba + 3) { z = e.value; ++hay; }
			}
			if (hay != 4 || d < 0 || d > int32_t(net::kMaxPeerId) + 1) return false;
			const glm::vec3 p(x / 1000.0f, y / 1000.0f, z / 1000.0f);
			if (!IsValidCoordinate(p)) return false;
			conocido = true; dueno = d == 0 ? kSinDueno : net::PeerId(d - 1); pos = p; return true;
		}
		void Reset() { *this = SharedObjectView{}; }
	};

	// Rayo (origen, direccion) contra la esfera del objeto: para elegir el objeto compartido con ratón/mando.
	inline bool RayHitsSphere(const glm::vec3& o, const glm::vec3& dir, const glm::vec3& c, float radio, float maxDist, float* tOut = nullptr)
	{
		if (!(glm::length(dir) > 1e-6f)) return false;
		const glm::vec3 d = glm::normalize(dir), oc = c - o;
		const float t = glm::dot(oc, d);
		if (t < 0.0f || t > maxDist + radio) return false;
		const float dist2 = glm::dot(oc, oc) - t * t;
		if (dist2 > radio * radio) return false;
		if (tOut) *tOut = t;
		return true;
	}

	// Lineas (x,y,z,r,g,b,a) de una caja orientada: la usa el avatar y el objeto compartido (shader de ejes).
	inline void AppendBoxLines(std::vector<float>& v, const glm::vec3& centro, const glm::quat& rot, const glm::vec3& mitad, const glm::vec4& c)
	{
		glm::vec3 esq[8];
		for (int i = 0; i < 8; ++i)
			esq[i] = centro + rot * glm::vec3((i & 1 ? 1 : -1) * mitad.x, (i & 2 ? 1 : -1) * mitad.y, (i & 4 ? 1 : -1) * mitad.z);
		static const int aristas[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
		for (const auto& a : aristas)
			for (int k = 0; k < 2; ++k) { const glm::vec3& p = esq[a[k]]; v.insert(v.end(), { p.x, p.y, p.z, c.r, c.g, c.b, c.a }); }
	}
	inline void AppendLine(std::vector<float>& v, const glm::vec3& a, const glm::vec3& b, const glm::vec4& c)
	{
		v.insert(v.end(), { a.x, a.y, a.z, c.r, c.g, c.b, c.a, b.x, b.y, b.z, c.r, c.g, c.b, c.a });
	}
	// Avatar sencillo: cabeza (con linea de mirada), torso que cuelga de la cabeza (solo guinada) y dos manos.
	inline void BuildAvatar(std::vector<float>& v, const net::PoseEntry& p, const glm::vec4& color)
	{
		const glm::vec3 cab = PositionOfPose(p.head); const glm::quat rc = RotationOfPose(p.head);
		AppendBoxLines(v, cab, rc, glm::vec3(0.11f, 0.11f, 0.12f), color);
		AppendLine(v, cab, cab + rc * glm::vec3(0, 0.5f, 0), glm::vec4(1, 1, 1, 1));
		const glm::vec3 fwd = rc * glm::vec3(0, 1, 0);
		const glm::quat guinada = RotationFromForward(glm::vec3(fwd.x, fwd.y, 0.0f));
		AppendBoxLines(v, cab - glm::vec3(0, 0, 0.45f), guinada, glm::vec3(0.18f, 0.09f, 0.28f), color);
		AppendBoxLines(v, PositionOfPose(p.leftHand), RotationOfPose(p.leftHand), glm::vec3(0.04f), color);
		AppendBoxLines(v, PositionOfPose(p.rightHand), RotationOfPose(p.rightHand), glm::vec3(0.04f), color);
	}
}
