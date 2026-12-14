#ifndef ENTORNVGI_ANIMACION_HIRITI_H
#define ENTORNVGI_ANIMACION_HIRITI_H

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <limits>

namespace game
{
	class HiritiAnimator
	{
	public:
		static constexpr int NumeroBotes = 7;
		static constexpr float AlcanceDescubrimiento = 10.0f;
		static constexpr float TiempoHastaAgarrame = 5.0f;
		static constexpr float PotenciaMinimaSonidoDanio = 0.5f;
		static constexpr float TiempoEstableParaReanudarSeguimiento = 0.75f;
		static constexpr float VelocidadEstableParaReanudarSeguimiento = 0.15f;
		static constexpr float AlcanceAnticipacionObstaculos = 2.2f;
		static constexpr float CooldownReaparicion = 30.0f;
		static constexpr float DistanciaParaReaparecer = 10.0f;

		bool UpdateRespawnTimer(bool estaLejos, bool interaccionJugador, float delta)
		{
			if (std::isfinite(delta) && delta > 0.0f)
				m_tiempoDesdeReaparicion += delta;
			return estaLejos && !interaccionJugador &&
				m_tiempoDesdeReaparicion >= CooldownReaparicion;
		}

		void RegisterRespawn()
		{
			m_tiempoDesdeReaparicion = 0.0f;
		}

		bool IsFollowSuspended() const { return m_seguimientoSuspendido; }
		bool IsDiscovered() const { return m_descubierto; }
		bool ApplyNetworkDiscovery(bool discovered)
		{
			if (!discovered || m_descubierto) return false;
			return DiscoverByInteraction();
		}
		bool& GazeEnabled() { return m_gazeEnabled; }
		bool GazeEnabled() const { return m_gazeEnabled; }
		float& GazeSpeed() { return m_gazeSpeed; }
		bool& AutomaticExpressions() { return m_automaticExpressions; }
		bool AutomaticExpressions() const { return m_automaticExpressions; }
		bool HasGaze() const { return m_hasGaze; }
		float GazeWeight() const { return m_gazeWeight; }
		glm::quat VisualGaze() const { return m_gaze; }
		std::uint16_t GazeTargetPeer() const { return m_gazeTargetPeer; }
		bool GazeTargetAvailable() const { return m_gazeTargetAvailable; }
		void SetGazeTargetAvailable(bool available) { m_gazeTargetAvailable = available; }
		void SetGazeTargetPeer(std::uint16_t peer) { m_gazeTargetPeer = peer; }
		void UpdateGazeTarget(std::uint16_t owner, std::uint16_t unassigned, float delta)
		{
			if (owner != unassigned) { m_gazeTargetPeer = owner; m_gazePeerHold = 5.0f; }
			else if (std::isfinite(delta) && delta > 0.0f && m_gazePeerHold > 0.0f)
			{
				m_gazePeerHold -= delta;
				if (m_gazePeerHold <= 0.0f) m_gazeTargetPeer = unassigned;
			}
		}
		// Purely visual rotation: local +Y is the imported face, Z is game up.
		void UpdateVisualGaze(const glm::vec3& direction, bool targetAvailable, bool frozen, float delta)
		{
			if (!std::isfinite(delta) || delta <= 0.0f) return;
			// Weight eases visual gaze in/out so physics rotation takes over smoothly when held/thrown.
			const float step = std::min(delta, 0.1f) * 5.0f;
			const bool apply = m_gazeEnabled && !frozen && (m_hasGaze || targetAvailable);
			m_gazeWeight = apply ? std::min(1.0f, m_gazeWeight + step) : std::max(0.0f, m_gazeWeight - step);
			if (!apply) return;
			if (!targetAvailable)
			{
				if (!m_hasGaze) return;
				m_gazeMissing += delta;
				if (m_gazeMissing > 4.0f)
					m_gaze = glm::normalize(glm::slerp(m_gaze, glm::quat(1, 0, 0, 0), 1.0f - std::exp(-std::min(delta, 0.1f))));
				return;
			}
			if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z)) return;
			m_gazeMissing = 0.0f;
			const float horizontal = glm::length(glm::vec2(direction.x, direction.y));
			if (horizontal < 1.0e-4f) return;
			const float yaw = std::atan2(-direction.x, direction.y);
			const float pitch = std::clamp(std::atan2(direction.z, horizontal), -1.05f, 1.05f);
			const glm::quat desired = glm::angleAxis(yaw, glm::vec3(0, 0, 1)) * glm::angleAxis(pitch, glm::vec3(1, 0, 0));
			const float speed = std::isfinite(m_gazeSpeed) ? std::clamp(m_gazeSpeed, 0.1f, 10.0f) : 3.0f;
			const float blend = 1.0f - std::exp(-speed * std::min(delta, 0.1f));
			m_gaze = glm::normalize(glm::slerp(m_gaze, desired, blend));
			m_hasGaze = true;
		}
		// Mientras se sostiene, el rostro sigue al portador sin depender del giro de Bullet.
		// Se conserva la ultima mirada si falta temporalmente la pose del portador.
		void UpdateHeldGaze(const glm::vec3& direction, bool targetAvailable)
		{
			if (!m_gazeEnabled) { m_gazeWeight = 0.0f; return; }
			if (!targetAvailable || !std::isfinite(direction.x) || !std::isfinite(direction.y) ||
				!std::isfinite(direction.z) || glm::length(direction) < 1.0e-4f) return;
			const float horizontal = glm::length(glm::vec2(direction.x, direction.y));
			const glm::vec3 frenteAnterior = m_gaze * glm::vec3(0, 1, 0);
			const float yaw = horizontal > 1.0e-4f ? std::atan2(-direction.x, direction.y)
				: std::atan2(-frenteAnterior.x, frenteAnterior.y);
			const float pitch = std::atan2(direction.z, horizontal);
			m_gaze = glm::normalize(glm::angleAxis(yaw, glm::vec3(0, 0, 1)) *
				glm::angleAxis(pitch, glm::vec3(1, 0, 0)));
			m_hasGaze = true;
			m_gazeWeight = 1.0f;
			m_gazeMissing = 0.0f;
		}
		int FaceVariant() const { return m_faceVariant; }
		void SetFaceVariant(int value) { m_faceVariant = std::clamp(value, 0, 12); m_faceRemaining = 0.0f; }
		void ReactFace(int value, float seconds)
		{
			if (!m_automaticExpressions || !std::isfinite(seconds) || seconds <= 0.0f) return;
			m_faceVariant = std::clamp(value, 0, 12); m_faceRemaining = seconds;
		}
		void AdvanceFace(float delta)
		{
			if (!std::isfinite(delta) || delta <= 0.0f || m_faceRemaining <= 0.0f) return;
			m_faceRemaining -= delta;
			if (m_faceRemaining <= 0.0f) m_faceVariant = 10;
		}
		float TimeSinceRespawn() const { return m_tiempoDesdeReaparicion; }

		static glm::vec3 ComputeFollowDirection(const glm::vec3& posicionHiriti,
			const glm::vec3& posicionJugador, const std::array<float, 5>& distanciasObstaculos)
		{
			const glm::vec2 haciaJugador(posicionJugador.x - posicionHiriti.x,
				posicionJugador.y - posicionHiriti.y);
			const float distancia = glm::length(haciaJugador);
			if (!std::isfinite(distancia) || distancia < 1.0e-4f) return glm::vec3(0.0f);

			const glm::vec2 objetivo = haciaJugador / distancia;
			constexpr float angulos[] = { 0.0f, 0.7853981634f, -0.7853981634f, 1.5707963268f, -1.5707963268f };
			float mejorPuntuacion = -std::numeric_limits<float>::infinity();
			glm::vec2 mejorDireccion = objetivo;
			for (std::size_t i = 0; i < distanciasObstaculos.size(); ++i)
			{
				const float distanciaObstaculo = distanciasObstaculos[i];
				if (!std::isfinite(distanciaObstaculo)) continue;
				const float angulo = angulos[i];
				const float coseno = std::cos(angulo);
				const float seno = std::sin(angulo);
				const glm::vec2 candidata(
					objetivo.x * coseno - objetivo.y * seno,
					objetivo.x * seno + objetivo.y * coseno);
				const float alineacion = glm::dot(candidata, objetivo);
				const float espacioLibre = std::clamp(
					distanciaObstaculo / AlcanceAnticipacionObstaculos, 0.0f, 1.0f);
				const float puntuacion = alineacion * 0.65f + espacioLibre * 0.35f;
				if (puntuacion > mejorPuntuacion)
				{
					mejorPuntuacion = puntuacion;
					mejorDireccion = candidata;
				}
			}
			return glm::vec3(mejorDireccion.x, mejorDireccion.y, 0.0f);
		}

		bool Update(bool puedeDescubrir, const glm::vec3& origen,
			const glm::vec3& direccion, const glm::vec3& centro, float radio)
		{
			if (!m_descubierto && puedeDescubrir && IsLookingAt(origen, direccion, centro, radio))
			{
				m_descubierto = true;
				m_esperandoAgarrame = true;
				m_tiempoDesdeDescubrimiento = 0.0f;
				return true;
			}
			return false;
		}

		bool UpdateGrabMe(float delta)
		{
			if (!m_esperandoAgarrame || !std::isfinite(delta) || delta <= 0.0f) return false;

			m_tiempoDesdeDescubrimiento += delta;
			if (m_tiempoDesdeDescubrimiento < TiempoHastaAgarrame) return false;

			m_esperandoAgarrame = false;
			return true;
		}

		bool MarkGrabbed()
		{
			if (!m_descubierto || m_agarrado) return false;
			m_agarrado = true;
			m_esperandoAgarrame = false;
			return true;
		}

		// Un agarre físico validado por el host también cuenta como descubrimiento, incluso si
		// la detección visual local y la hitbox no coinciden exactamente entre dos réplicas.
		bool DiscoverByInteraction()
		{
			if (m_descubierto) return false;
			m_descubierto = true;
			m_esperandoAgarrame = false;
			m_tiempoDesdeDescubrimiento = 0.0f;
			return true;
		}

		void MarkThrownByPlayer(float potencia)
		{
			m_sonidoDanioPendiente = std::isfinite(potencia) && potencia > PotenciaMinimaSonidoDanio;
			m_seguimientoSuspendido = true;
			m_tiempoEstable = 0.0f;
		}

		int UpdateContact(bool hayContacto)
		{
			const bool nuevoImpacto = m_sonidoDanioPendiente && hayContacto && !m_habiaContacto;
			m_habiaContacto = hayContacto;
			if (!nuevoImpacto) return -1;

			m_sonidoDanioPendiente = false;
			const int variante = m_siguienteSonidoDanio;
			m_siguienteSonidoDanio = 1 - m_siguienteSonidoDanio;
			return variante;
		}

		bool UpdateFollowSuspension(bool jugadorManipula, const glm::vec3& speed, float delta)
		{
			if (jugadorManipula)
			{
				m_seguimientoSuspendido = true;
				m_tiempoEstable = 0.0f;
				return false;
			}
			if (!m_seguimientoSuspendido) return true;

			if (std::isfinite(delta) && delta > 0.0f &&
				std::isfinite(speed.x) && std::isfinite(speed.y) && std::isfinite(speed.z) &&
				glm::length(speed) <= VelocidadEstableParaReanudarSeguimiento)
			{
				m_tiempoEstable += delta;
				if (m_tiempoEstable >= TiempoEstableParaReanudarSeguimiento)
				{
					m_seguimientoSuspendido = false;
					m_tiempoEstable = 0.0f;
					m_tiempoDesdeReaparicion = 0.0f;
					return true;
				}
			}
			else
				m_tiempoEstable = 0.0f;
			return false;
		}

		static glm::vec3 ComputeFollowAcceleration(const glm::vec3& posicionHiriti,
			const glm::vec3& posicionJugador, const glm::vec3& speed,
			const glm::vec3& direccionSeguimiento, float distanciaParada,
			float velocidadMaxima, float aceleracionMaxima)
		{
			const glm::vec2 haciaJugador(posicionJugador.x - posicionHiriti.x,
				posicionJugador.y - posicionHiriti.y);
			const glm::vec2 velocidadHorizontal(speed.x, speed.y);
			const float distancia = glm::length(haciaJugador);
			if (!std::isfinite(distancia) || !std::isfinite(velocidadHorizontal.x) ||
				!std::isfinite(velocidadHorizontal.y) || !std::isfinite(distanciaParada) ||
				!std::isfinite(velocidadMaxima) || !std::isfinite(aceleracionMaxima) ||
				distanciaParada < 0.0f ||
				velocidadMaxima <= 0.0f || aceleracionMaxima <= 0.0f)
				return glm::vec3(0.0f);

			const glm::vec2 direccionHorizontal(direccionSeguimiento.x, direccionSeguimiento.y);
			const float longitudDireccion = glm::length(direccionHorizontal);
			const glm::vec2 direccion = longitudDireccion > 1.0e-4f
				? direccionHorizontal / longitudDireccion : glm::vec2(0.0f);
			const float distanciaDeFrenado = std::max(0.0f, distancia - distanciaParada);
			const float rapidezDeseada = std::min(velocidadMaxima,
				std::sqrt(2.0f * aceleracionMaxima * distanciaDeFrenado));
			const glm::vec2 velocidadDeseada = direccion * rapidezDeseada;
			glm::vec2 aceleracion = (velocidadDeseada - velocidadHorizontal) * 2.5f;
			const float magnitud = glm::length(aceleracion);
			if (magnitud > aceleracionMaxima)
				aceleracion *= aceleracionMaxima / magnitud;
			return glm::vec3(aceleracion.x, aceleracion.y, 0.0f);
		}

		// Las reapariciones alternan la risa y el saludo, empezando por la risa.
		bool TakeLaughTurn() { m_laughTurn = !m_laughTurn; return m_laughTurn; }

		void Reset()
		{
			m_gaze = glm::quat(1, 0, 0, 0); m_hasGaze = false; m_gazeWeight = 0.0f; m_gazeTargetPeer = 0xffff; m_gazePeerHold = 0.0f; m_gazeMissing = 0.0f; m_gazeTargetAvailable = false;
			m_faceVariant = 10;
			m_faceRemaining = 0.0f;
			m_descubierto = false;
			m_esperandoAgarrame = false;
			m_agarrado = false;
			m_tiempoDesdeDescubrimiento = 0.0f;
			m_tiempoDesdeReaparicion = 0.0f;
			m_sonidoDanioPendiente = false;
			m_habiaContacto = false;
			m_siguienteSonidoDanio = 0;
			m_laughTurn = false;
			m_seguimientoSuspendido = false;
			m_tiempoEstable = 0.0f;
		}

	private:
		bool m_laughTurn = false;
		static bool IsLookingAt(const glm::vec3& origen, const glm::vec3& direccion,
			const glm::vec3& centro, float radio)
		{
			const float longitudDireccion = glm::length(direccion);
			if (longitudDireccion < 1.0e-5f) return false;

			const glm::vec3 rayo = direccion / longitudDireccion;
			const glm::vec3 haciaCentro = centro - origen;
			const float distanciaSobreRayo = glm::dot(haciaCentro, rayo);
			if (distanciaSobreRayo <= 0.0f || distanciaSobreRayo > AlcanceDescubrimiento) return false;

			const glm::vec3 diferencia = haciaCentro - rayo * distanciaSobreRayo;
			const float radioDeteccion = std::max(radio * 1.5f, 0.1f);
			return glm::dot(diferencia, diferencia) <= radioDeteccion * radioDeteccion;
		}

		bool m_descubierto = false;
		int m_faceVariant = 10;
		glm::quat m_gaze = glm::quat(1, 0, 0, 0);
		bool m_hasGaze = false;
		float m_gazeWeight = 0.0f;
		bool m_gazeEnabled = true;
		bool m_automaticExpressions = true;
		float m_gazeSpeed = 3.0f;
		std::uint16_t m_gazeTargetPeer = 0xffff;
		float m_gazePeerHold = 0.0f;
		float m_gazeMissing = 0.0f;
		bool m_gazeTargetAvailable = false;
		float m_faceRemaining = 0.0f;
		bool m_esperandoAgarrame = false;
		bool m_agarrado = false;
		float m_tiempoDesdeDescubrimiento = 0.0f;
		bool m_sonidoDanioPendiente = false;
		bool m_habiaContacto = false;
		int m_siguienteSonidoDanio = 0;
		bool m_seguimientoSuspendido = false;
		float m_tiempoEstable = 0.0f;
		float m_tiempoDesdeReaparicion = 0.0f;
	};
}

#endif
