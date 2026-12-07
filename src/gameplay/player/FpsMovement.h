// MovimientoFPS.h
// -----------------------------------------------------------------------------
// Velocidad, sprint, estamina y balanceo visual de la cámara FPS. Solo usa la biblioteca estándar:
// ni Bullet, ni OpenGL, ni GLFW, así que se prueba sin ventana (tests/MovimientoFPSTests.cpp).
//
// REPARTO DE TRABAJO
//   * Este módulo decide CUÁNTO corre el jugador (velocidad deseada) y cuánto se balancea la cámara.
//   * La velocidad se entrega a Bullet con MundoFisico::FijarVelocidadJugador: el módulo nunca mueve nada.
//   * El balanceo es SOLO visual (un desplazamiento de la matriz de vista en pantalla). No toca la cápsula
//     ni la dirección de colisiones/interacción, y NO se aplica en VR (ahí manda la cabeza del jugador).
// -----------------------------------------------------------------------------
#pragma once

#include <algorithm>
#include <cmath>

namespace fps
{
	// Un fotograma muy largo (arrastrar la ventana, un parón) no debe disparar la simulación.
	constexpr float DeltaMaximo = 0.05f;
	inline float ClampDelta(float delta) { return std::clamp(delta, 0.0f, DeltaMaximo); }

	// Aproximación exponencial hacia un objetivo, independiente de los FPS: tras t segundos queda
	// exp(-tasa*t) de la distancia, se ejecute en un paso o en muchos.
	inline float DollyIn(float actual, float objetivo, float tasaPorSegundo, float delta)
	{
		return actual + (objetivo - actual) * (1.0f - std::exp(-tasaPorSegundo * (std::max)(delta, 0.0f)));
	}

	// 0 -> 1 con arranque y llegada suaves (derivada 0 en los extremos).
	inline float HermiteSmoothing(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	// -------------------------------------------------------------------------
	// Velocidades, sprint y estamina
	// -------------------------------------------------------------------------
	struct MovementParameters
	{
		float walkSpeed = 3.0f;    // m/s
		float crouchSpeed = 1.4f;   // m/s
		float sprintSpeed = 5.2f;     // m/s
		float velocitySmoothing = 7.0f;  // 1/s: cambios caminar <-> correr en ~0,4 s

		float maxStamina = 100.0f;
		float drainPerSecond = 20.0f;      // sprint continuo: 5 s
		float recoveryPerSecond = 12.0f; // de vacío a lleno: ~8,3 s (tras el retardo)
		float retardoRecuperacion = 1.0f;     // s sin sprint antes de empezar a recuperar
		float minimoTrasAgotarse = 25.0f;     // tras agotarse hay que llegar a este valor para volver a correr
		float agachadoMaximoParaSprint = 0.02f;   // fracción de agachado (0 de pie, 1 agachado) tolerada para correr
	};

	// Lo que ocurre en este fotograma. Quien llama ya ha aplicado las reglas de pausa/foco/modo.
	struct MovementInput
	{
		bool activo = false;          // modo FPS jugable (no pausa, sin foco perdido, sin paneles de depuración)
		bool wantsToMove = false;   // hay alguna tecla de dirección pulsada
		bool sprintRequested = false;    // Shift mantenido
		bool enSuelo = true;
		float crouchRatio = 0.0f; // 0 = de pie, 1 = totalmente agachado
	};

	class PlayerMovement
	{
	public:
		MovementParameters parametros;

		// Avanza el estado un fotograma. Devuelve la velocidad (m/s) con la que mover al jugador si hay teclas.
		float Update(float deltaSinLimitar, const MovementInput& entrada)
		{
			const float delta = ClampDelta(deltaSinLimitar);
			if (!entrada.activo)
			{	// Pausa o entrada bloqueada: el mundo del jugador se congela (ni consume, ni recupera, ni acelera).
				sprintando = false;
				return velocidadActual;
			}
			const MovementParameters& p = parametros;
			estamina = std::clamp(estamina, 0.0f, p.maxStamina);

			// ¿Se puede correr ahora?
			if (agotada && estamina >= p.minimoTrasAgotarse) agotada = false;
			sprintando = entrada.sprintRequested && entrada.wantsToMove && entrada.enSuelo && !agotada &&
				estamina > 0.0f && entrada.crouchRatio <= p.agachadoMaximoParaSprint;

			if (sprintando)
			{
				estamina -= p.drainPerSecond * delta;
				tiempoSinSprint = 0.0f;
				if (estamina <= 0.0f) { estamina = 0.0f; agotada = true; sprintando = false; }
			}
			else
			{
				tiempoSinSprint += delta;
				if (tiempoSinSprint >= p.retardoRecuperacion)
					estamina = (std::min)(p.maxStamina, estamina + p.recoveryPerSecond * delta);
				if (agotada && estamina >= p.minimoTrasAgotarse) agotada = false;
			}

			// Velocidad deseada: caminar <-> agachado según lo agachado que se esté; sprint si procede.
			const float agachado = std::clamp(entrada.crouchRatio, 0.0f, 1.0f);
			const float objetivo = sprintando ? p.sprintSpeed
				: p.walkSpeed + (p.crouchSpeed - p.walkSpeed) * agachado;
			velocidadActual = DollyIn(velocidadActual, objetivo, p.velocitySmoothing, delta);
			return velocidadActual;
		}

		float VelocityValue() const { return velocidadActual; }
		bool IsSprinting() const { return sprintando; }
		bool IsExhausted() const { return agotada; }
		float StaminaValue() const { return estamina; }
		float StaminaFraction() const { return parametros.maxStamina > 0.0f ? estamina / parametros.maxStamina : 0.0f; }
		float TimeWithoutSprint() const { return tiempoSinSprint; }

		void Reset()
		{
			estamina = parametros.maxStamina;
			velocidadActual = parametros.walkSpeed;
			tiempoSinSprint = 0.0f;
			sprintando = agotada = false;
		}

	private:
		float estamina = 100.0f;
		float velocidadActual = 3.0f;
		float tiempoSinSprint = 0.0f;
		bool sprintando = false;
		bool agotada = false;
	};

	// -------------------------------------------------------------------------
	// Balanceo visual de la cámara y del móvil
	// -------------------------------------------------------------------------
	struct BobParameters
	{
		float multiplicador = 1.0f;          // ajuste global desde el panel F1 (0 = sin balanceo)
		float amplitudCaminar = 0.015f;      // m (vertical): 1,5 cm
		float amplitudCorrer = 0.035f;       // m: 3,5 cm
		float amplitudAgachado = 0.008f;     // m: 0,8 cm
		float lateralRelativo = 0.6f;        // el balanceo lateral es esta fracción del vertical
		float walkStride = 1.5f;         // m recorridos por ciclo completo (pie izquierdo + derecho)
		float runStride = 2.2f;          // m
		float entrada = 8.0f;                // 1/s: rapidez con que aparece al empezar a andar
		float salida = 5.0f;                 // 1/s: rapidez con que se amortigua al detenerse
		float minimumSpeed = 0.15f;       // m/s reales por debajo de los cuales se considera parado
	};

	struct VisualOffset
	{
		float lateral = 0.0f;    // m, hacia la derecha de la cámara
		float vertical = 0.0f;   // m, hacia arriba
	};

	class CameraBob
	{
	public:
		BobParameters parametros;

		// 'distanciaHorizontal': metros REALES recorridos por la cápsula en este fotograma (no la velocidad pedida:
		// si se choca con una pared, la cámara no se balancea). 'velocidadObjetivo' = MovimientoJugador::Velocidad().
		void Update(float deltaSinLimitar, float distanciaHorizontal, bool enSuelo, bool activo,
			float velocidadObjetivo, const MovementParameters& mov, float crouchRatio)
		{
			const float delta = ClampDelta(deltaSinLimitar);
			if (!activo || delta <= 0.0f) return;   // en pausa se queda como está

			const BobParameters& p = parametros;
			const float velocidadReal = distanciaHorizontal / delta;
			const bool andando = enSuelo && velocidadReal > p.minimumSpeed;

			// Cuánto de "correr" hay: 0 al caminar, 1 al correr (continuo, sigue a la velocidad suavizada).
			const float rango = (std::max)(mov.sprintSpeed - mov.walkSpeed, 1e-3f);
			const float correr = std::clamp((velocidadObjetivo - mov.walkSpeed) / rango, 0.0f, 1.0f);
			const float agachado = std::clamp(crouchRatio, 0.0f, 1.0f);
			const float zancada = p.walkStride + (p.runStride - p.walkStride) * correr;
			if (andando) fase += 6.28318530718f * distanciaHorizontal / (std::max)(zancada, 0.1f);
			if (fase > 6.28318530718f * 1000.0f) fase = std::fmod(fase, 6.28318530718f);   // sin perder precisión

			peso = DollyIn(peso, andando ? 1.0f : 0.0f, andando ? p.entrada : p.salida, delta);

			const float amplitudDePie = p.amplitudCaminar + (p.amplitudCorrer - p.amplitudCaminar) * correr;
			amplitud = (amplitudDePie + (p.amplitudAgachado - amplitudDePie) * agachado) * p.multiplicador;
		}

		// Dos pasos por ciclo en vertical (cada pie) y uno en lateral (de un lado a otro).
		VisualOffset Offset() const
		{
			VisualOffset d;
			d.vertical = std::sin(2.0f * fase) * amplitud * peso;
			d.lateral = std::sin(fase) * amplitud * peso * parametros.lateralRelativo;
			return d;
		}

		float CurrentPhase() const { return fase; }                 // radianes (un ciclo = 2*pi)
		float WeightValue() const { return peso; }                 // 0 parado ... 1 andando
		// Relación con la amplitud de caminar de pie: 1 al caminar, ~2,3 al correr, ~0,5 agachado. Para el móvil.
		float AmplitudeFactor() const
		{
			const float base = parametros.amplitudCaminar * parametros.multiplicador;
			return base > 1e-6f ? amplitud / base : 0.0f;
		}
		void Reset() { fase = 0.0f; peso = 0.0f; amplitud = 0.0f; }

	private:
		float fase = 0.0f;
		float peso = 0.0f;
		float amplitud = 0.0f;
	};

	// -------------------------------------------------------------------------
	// Pasos por distancia horizontal real recorrida
	// -------------------------------------------------------------------------
	enum class StepState
	{
		Idle,
		Walking,
		Sprint,
		Crouched
	};

	struct StepParameters
	{
		// Mitad de la zancada de BalanceoCamara (un ciclo 2*PI son 2 pasos: izq + der)
		float distanciaPasoCaminar  = 0.85f; // m por paso
		float distanciaPasoSprint   = 1.25f; // m por paso
		float distanciaPasoAgachado = 0.65f; // m por paso
		float minimumSpeed       = 0.15f; // m/s reales mínimos (evita pasos contra paredes)
	};

	class StepController
	{
	public:
		StepParameters parametros;

		// Devuelve true en el fotograma exacto en que toca reproducir un paso.
		// 'distanciaHorizontal' es la misma distancia real de la cápsula que usa BalanceoCamara.
		bool Update(float deltaSinLimitar, float distanciaHorizontal, bool enSuelo, bool activo, StepState estado)
		{
			const float delta = ClampDelta(deltaSinLimitar);

			// Sin pasos en menús/pausa, en el aire o en reposo
			if (!activo || !enSuelo || estado == StepState::Idle || delta <= 0.0f)
			{
				if (!enSuelo) distanciaAcumulada = 0.0f; // Al caer/saltar se reinicia el ciclo
				return false;
			}

			// Filtro contra paredes (si velocidadReal <= velocidadMinima, la cápsula está chocando)
			const float velocidadReal = distanciaHorizontal / delta;
			if (velocidadReal <= parametros.minimumSpeed || distanciaHorizontal > 5.0f)
			{
				return false;
			}

			distanciaAcumulada += distanciaHorizontal;

			float umbral = parametros.distanciaPasoCaminar;
			if (estado == StepState::Sprint)        umbral = parametros.distanciaPasoSprint;
			else if (estado == StepState::Crouched) umbral = parametros.distanciaPasoAgachado;

			if (distanciaAcumulada >= umbral)
			{
				distanciaAcumulada -= umbral;
				return true;
			}

			return false;
		}

		void Reset()
		{
			distanciaAcumulada = 0.0f;
		}

	private:
		float distanciaAcumulada = 0.0f;
	};

	// -------------------------------------------------------------------------
	// Barra de estamina: opacidad y valor mostrado, suavizados
	// -------------------------------------------------------------------------
	// Viñeta de agotamiento. El estado rojo, no un porcentaje arbitrario, activa
	// el efecto. El centro queda limpio; el borde respira sin flashes ni movimiento de cámara.
	class ExhaustionVignette
	{
	public:
		void Update(float deltaSeconds, bool exhausted, bool active)
		{
			if (!active || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f) return;
			const float delta = ClampDelta(deltaSeconds);
			strength_ = DollyIn(strength_, exhausted ? 1.0f : 0.0f, exhausted ? 5.0f : 7.0f, delta);
			if (!exhausted && strength_ < 0.003f) { strength_ = 0.0f; phase_ = 0.0f; return; }
			if (exhausted || strength_ > 0.0f)
				phase_ = std::fmod(phase_ + delta * (6.283185307f / 2.4f), 6.283185307f);
		}
		float Strength() const { return strength_; }
		float Alpha(float u, float v) const
		{
			if (strength_ <= 0.0f) return 0.0f;
			const float breath = std::sin(phase_);
			const float x = u * 2.0f - 1.0f - 0.025f * breath;
			const float y = v * 2.0f - 1.0f - 0.018f * std::cos(phase_);
			const float radius = std::sqrt(x*x + y*y);
			const float inner = 0.58f + 0.06f * breath;
			const float edge = HermiteSmoothing((radius - inner) / (1.32f - inner));
			return strength_ * (0.50f + 0.045f * breath) * edge;
		}
	private:
		float strength_ = 0.0f;
		float phase_ = 0.0f;
	};

	class StaminaBar
	{
	public:
		float visible = 0.0f;   // opacidad 0..1
		float mostrada = 1.0f;  // fracción mostrada 0..1
		ExhaustionVignette exhaustion;

		void Update(float deltaSinLimitar, float fraccionReal, bool sprintando)
		{
			const float delta = ClampDelta(deltaSinLimitar);
			mostrada = DollyIn(mostrada, fraccionReal, 10.0f, delta);
			const bool hayQueMostrar = sprintando || fraccionReal < 0.999f;
			visible = DollyIn(visible, hayQueMostrar ? 1.0f : 0.0f, hayQueMostrar ? 12.0f : 3.0f, delta);
		}
	};
}
