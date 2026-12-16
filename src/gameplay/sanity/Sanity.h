#pragma once

// Cordura y latido: logica pura, local al cliente, sin GL, ImGui, audio, Bullet ni red.
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace sanity
{
	// Segundos que tarda la cordura en pasar de 100 % a 0 %.
	inline constexpr float SANITY_DEGRADATION_DURATION = 900.0f; // 15 minutos: queda un tercio al objetivo de 10 min

	// Mayor salto de tiempo que se acepta por fotograma (un tirón de ventana no consume cordura de golpe).
	inline constexpr float kMaxFrameDelta = 0.5f;

	struct Color { float r, g, b; };   // 0..1

	struct Settings
	{
		float degradationDuration = SANITY_DEGRADATION_DURATION;
		float tintMaxAlpha = 0.0f;           // efecto legado, desactivado
		float shakeMaxAngle = 0.0014f;        // 0,08 grados: desplazamiento visual imperceptible para la punteria
		float shakeSpeed = 1.0f;             // multiplicador de la velocidad del temblor
	};

	inline float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

	inline float SmoothStep(float t)
	{
		t = Clamp01(t);
		return t * t * (3.0f - 2.0f * t);
	}

	// Rosa sano -> rosa oscuro -> magenta -> rojo profundo. Interpolacion continua entre paradas.
	inline Color BarColor(float fraction)
	{
		struct Stop { float at; Color c; };
		static constexpr Stop stops[] = {
			{ 0.00f, { 0.47f, 0.00f, 0.05f } },   // rojo profundo y dañado
			{ 0.30f, { 0.78f, 0.04f, 0.20f } },   // rojo intenso
			{ 0.55f, { 0.74f, 0.10f, 0.52f } },   // magenta
			{ 0.78f, { 0.88f, 0.36f, 0.58f } },   // rosa oscuro
			{ 1.00f, { 0.98f, 0.70f, 0.78f } },   // rosa claro, cerebro sano
		};
		const float f = Clamp01(fraction);
		for (std::size_t i = 1; i < sizeof(stops) / sizeof(stops[0]); ++i)
		{
			if (f <= stops[i].at)
			{
				const Stop& a = stops[i - 1];
				const Stop& b = stops[i];
				const float t = (f - a.at) / (b.at - a.at);
				return { a.c.r + (b.c.r - a.c.r) * t, a.c.g + (b.c.g - a.c.g) * t, a.c.b + (b.c.b - a.c.b) * t };
			}
		}
		return stops[4].c;
	}

	// Ruido suave y determinista en [-1, 1]: suma de senos de frecuencias no multiplos entre si.
	inline float SmoothNoise(float t, float seed)
	{
		return (std::sin(1.30f * t + seed) + 0.60f * std::sin(2.90f * t + 1.7f + seed * 1.3f) +
			0.35f * std::sin(5.10f * t + 0.4f + seed * 2.1f) + 0.45f * std::sin(17.3f * t + 2.2f + seed * 0.7f) +
			0.25f * std::sin(31.1f * t + seed * 3.3f)) / 2.65f;
	}

	struct Shake { float yaw = 0.0f; float pitch = 0.0f; };   // radianes

	class SanitySystem
	{
	public:
		Settings settings;

		// Solo se llama durante el gameplay activo. Devuelve true al comenzar
		// un nuevo doble latido (el sonido contiene lub-dub en una sola muestra).
		bool Update(float delta, float deteriorationMultiplier = 0.0f)
		{
			if (!std::isfinite(delta) || !(delta > 0.0f)) return false;
			delta = std::min(delta, kMaxFrameDelta);
			shakeTime_ += delta;
			const float effectiveDelta = delta * std::clamp(std::isfinite(deteriorationMultiplier) ? deteriorationMultiplier : 0.0f, 0.0f, 8.0f);
			const float duration = std::max(settings.degradationDuration, 0.001f);
			elapsed_ = std::min(elapsed_ + effectiveDelta, duration);
			pulseAge_ = std::min(pulseAge_ + delta, pulseDuration_);
			if (!HeartbeatActive()) { SuspendHeartbeat(); return false; }
			beatAge_ += delta;
			beatRemaining_ -= delta;
			if (beatRemaining_ > 0.0f) return false;
			beatRemaining_ = 60.0f / HeartbeatBpm();
			beatAge_ = 0.0f;
			return true;
		}

		void SuspendHeartbeat() { beatRemaining_ = 0.0f; beatAge_ = 1.0f; }
		void UpdateCoreExposure(float delta, bool inside)
		{
			if (!std::isfinite(delta) || !(delta > 0.0f)) return;
			const float dt = std::min(delta, kMaxFrameDelta);
			const float target = inside ? 1.0f : 0.0f;
			const float seconds = inside ? 4.0f : 1.2f;
			exposure_ += (target - exposure_) * (1.0f - std::exp(-dt / seconds));
			exposure_ = Clamp01(exposure_);
		}
		void Reset() { elapsed_ = 0.0f; exposure_ = 0.0f; shakeTime_ = 0.0f; pulseAge_ = pulseDuration_; pulseStrength_ = 0.0f; SuspendHeartbeat(); }
		void TriggerPuzzleEffect(float intensity = 0.45f, float duration = 4.0f)
		{
			if (!std::isfinite(intensity) || !std::isfinite(duration) || duration <= 0.0f) return;
			pulseStrength_ = std::clamp(intensity, 0.0f, 0.65f);
			pulseDuration_ = std::clamp(duration, 3.0f, 5.0f);
			pulseAge_ = 0.0f;
		}
		float PuzzleEffect() const
		{
			if (pulseAge_ >= pulseDuration_) return 0.0f;
			constexpr float attackSeconds = 0.35f;
			if (pulseAge_ < attackSeconds) return pulseStrength_ * SmoothStep(pulseAge_ / attackSeconds);
			const float decay = (pulseAge_ - attackSeconds) / std::max(pulseDuration_ - attackSeconds, 0.001f);
			return pulseStrength_ * (1.0f - SmoothStep(decay));
		}

		bool HeartbeatActive() const { return Fraction() < 0.90f; }
		float HeartbeatStrength() const { return SmoothStep((0.90f - Fraction()) / 0.90f); }
		float HeartbeatBpm() const { return 58.0f + 34.0f * HeartbeatStrength(); }
		float HeartbeatVolume() const { return HeartbeatActive() ? 0.07f + 0.18f * HeartbeatStrength() : 0.0f; }
		float HeartbeatPulse() const
		{
			if (!HeartbeatActive() || beatAge_ > 0.43f) return 0.0f;
			const auto pulse = [](float t, float delay, float amplitude) {
				return t < delay ? 0.0f : amplitude * std::exp(-(t - delay) * 23.0f);
			};
			return Clamp01(pulse(beatAge_, 0.0f, 1.0f) + pulse(beatAge_, 0.17f, 0.65f));
		}

		// 1 = cuerdo, 0 = roto. Siempre en [0, 1].
		float Fraction() const
		{
			const float duration = std::max(settings.degradationDuration, 0.001f);
			return Clamp01(1.0f - elapsed_ / duration);
		}
		float Percent() const { return Fraction() * 100.0f; }

		// 0 con cordura plena, 1 con cordura nula.
		float Exposure() const { return exposure_; }
		float Insanity() const
		{
			const float permanent = 1.0f - Fraction();
			const float temporary = 0.20f * exposure_;
			return Clamp01(1.0f - (1.0f - permanent) * (1.0f - temporary));
		}

		// El tinte antiguo sigue desactivado; la oscilacion solo afecta al encuadre visual.
		float TintAlpha() const { return 0.0f; }
		Shake CameraShake() const
		{
			const float intensity = SmoothStep((Insanity() - 0.30f) / 0.70f);
			const float amplitude = std::max(settings.shakeMaxAngle, 0.0f) * intensity;
			const float t = shakeTime_ * std::max(settings.shakeSpeed, 0.0f);
			return { amplitude * SmoothNoise(t, 0.3f), amplitude * 0.7f * SmoothNoise(t, 2.1f) };
		}

	private:
		float elapsed_ = 0.0f;
		float exposure_ = 0.0f;
		float shakeTime_ = 0.0f;
		float beatRemaining_ = 0.0f;
		float beatAge_ = 1.0f;
		float pulseAge_ = 5.0f, pulseDuration_ = 4.0f, pulseStrength_ = 0.0f;
	};
}
