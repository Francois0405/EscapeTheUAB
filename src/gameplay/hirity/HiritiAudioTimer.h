#ifndef ENTORNVGI_TEMPORIZADOR_AMBIENTE_H
#define ENTORNVGI_TEMPORIZADOR_AMBIENTE_H

#include <cmath>
#include <algorithm>

namespace game
{
	class HiritiAudioTimer
	{
	public:
		enum class AudioEvent
		{
			None,
			Ambient,
			Searching
		};

		static constexpr float IntervaloAmbiente = 135.0f;
		void SetInterval(float seconds) { if (std::isfinite(seconds)) m_intervalo = std::clamp(seconds, 90.0f, 180.0f); }

		AudioEvent Update(bool activo, float delta)
		{
			if (!activo)
			{
				m_tiempo = 0.0f;
				return AudioEvent::None;
			}
			if (!std::isfinite(delta) || delta <= 0.0f) return AudioEvent::None;

			m_tiempo += delta;
			const float intervalo = m_intervalo;
			if (m_tiempo < intervalo) return AudioEvent::None;

			m_tiempo = std::fmod(m_tiempo, intervalo);
			return AudioEvent::Ambient;
		}

	private:
		float m_tiempo = 0.0f;
		float m_intervalo = IntervaloAmbiente;
	};
}

#endif
