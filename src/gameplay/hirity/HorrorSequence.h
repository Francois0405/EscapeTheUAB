#pragma once

// Cinematica de terror de Hirity (audios 41, 42 y 43). Logica portable y sin estado de src/app: solo decide la fase,
// el progreso y la intensidad de cada efecto a partir de la reproduccion efectiva de la voz. Cada dispositivo aplica
// despues los efectos que le son compatibles (escritorio: mirada/FOV/temblor/vineta; Quest: vineta moderada y
// haptica; DualShock 4: vibracion y barra morada). Nunca toca fisica, reloj ni progresion de la infeccion.
#include <algorithm>
#include <cmath>
#include <string_view>

namespace game::hiriti
{
	inline bool IsHorrorSequenceId(std::string_view id) { return id.rfind("terror.sequence_", 0) == 0; }

	struct HorrorEffects
	{
		bool active = false;
		float lookBlend = 0.0f;   // 0..1 orientacion visual hacia Hirity (solo escritorio, nunca VR)
		float fovScale = 1.0f;    // <= 1: zoom progresivo (solo escritorio, nunca VR)
		float shake = 0.0f;       // 0..1 temblor de camara (solo escritorio, nunca VR)
		float vignette = 0.0f;    // 0..1 oscurecimiento de bordes
		float rumble = 0.0f;      // 0..1 vibracion progresiva (mando / hapticos)
		float tension = 0.0f;     // 0..1 tension sonora (reduccion del ambiente)
		bool lightbar = false;    // barra del DualShock 4 en morado
	};

	class HorrorSequence
	{
	public:
		enum class Phase { Idle, Congrats, Menace, Release };
		// Duraciones medidas de los OGG (s): 41, 42, 43.
		static constexpr float kDuration[3] = { 1.59f, 5.62f, 1.77f };
		static constexpr const char* kId[3] = { "terror.sequence_41", "terror.sequence_42", "terror.sequence_43" };

		// Solo una vez por partida. Devuelve true si la peticion queda pendiente de arrancar.
		bool Request()
		{
			if (m_done || m_requested || m_phase != Phase::Idle) return false;
			m_requested = true;
			m_waited = 0.0f;
			return true;
		}
		bool Pending() const { return m_requested; }
		bool Active() const { return m_phase != Phase::Idle; }
		bool Done() const { return m_done; }
		Phase CurrentPhase() const { return m_phase; }
		void Reset() { *this = HorrorSequence{}; }
		// Interrupcion (pausa larga, desconexion, fin de partida): todos los efectos vuelven a neutro de inmediato.
		// La secuencia no se repite en la misma partida aunque ya hubiera empezado.
		void Abort() { const bool done = m_done || Active(); Reset(); m_done = done; }

		// Tiempo que lleva esperando a que termine otra frase antes de arrancar.
		float Waited() const { return m_waited; }
		void AddWait(float seconds) { m_waited += seconds; }

		// El anfitrion o el cliente informan de que una de las tres frases se ha aceptado.
		void OnDialogue(std::string_view id)
		{
			for (int i = 0; i < 3; ++i)
				if (id == kId[i])
				{
					m_phase = static_cast<Phase>(i + 1);
					m_time = 0.0f;
					m_hold = 0.0f;
					m_sawPlaying = false;
					m_requested = false;
					m_done = true;
					return;
				}
		}

		// `playing`/`cursor`: estado real de la voz de la fase actual. `authority`: el anfitrion (o partida offline)
		// encadena las frases; un cliente solo sigue las que recibe y se recupera por tiempo si falta alguna.
		// Devuelve el id de la siguiente frase cuando la autoridad debe lanzarla.
		const char* Update(float delta, bool playing, float cursor, bool authority)
		{
			if (m_phase == Phase::Idle || !std::isfinite(delta) || delta <= 0.0f) return nullptr;
			const int index = static_cast<int>(m_phase) - 1;
			if (playing) { m_sawPlaying = true; if (std::isfinite(cursor) && cursor >= 0.0f) m_time = cursor; else m_time += delta; }
			else m_time += delta;
			bool finished = (m_sawPlaying && !playing) || m_time >= kDuration[index] + 0.75f;
			// La recuperacion termina con su efecto, no antes: evita un salto si el audio acaba unas milesimas antes.
			if (m_phase == Phase::Release && m_time < kDuration[index] * 0.97f) finished = false;
			if (!finished) return nullptr;
			if (m_phase == Phase::Release) { Finish(); return nullptr; }
			if (authority) return kId[index + 1];
			m_hold += delta;
			if (m_hold > 3.0f) Finish();   // el anfitrion no envio la siguiente frase: no dejar efectos colgados
			return nullptr;
		}

		HorrorEffects Effects() const
		{
			HorrorEffects e;
			if (m_phase == Phase::Idle) return e;
			const int index = static_cast<int>(m_phase) - 1;
			const float p = std::clamp(m_time / kDuration[index], 0.0f, 1.0f);
			const float s = p * p * (3.0f - 2.0f * p);
			e.active = true;
			switch (m_phase)
			{
			case Phase::Congrats:
				e.lookBlend = 0.45f * s; e.tension = 0.15f * s; e.vignette = 0.05f * s;
				break;
			case Phase::Menace:
				e.lookBlend = 0.45f + 0.55f * s; e.fovScale = 1.0f - 0.18f * s; e.shake = 0.75f * s;
				e.vignette = 0.05f + 0.65f * s; e.rumble = 0.12f + 0.88f * p; e.tension = 0.15f + 0.85f * s;
				e.lightbar = true;
				break;
			default:
			{
				const float k = 1.0f - s;
				e.lookBlend = k; e.fovScale = 1.0f - 0.18f * k; e.shake = 0.75f * k;
				e.vignette = 0.70f * k; e.rumble = 0.25f * k; e.tension = k;
				e.lightbar = p < 0.5f;
				break;
			}
			}
			return e;
		}

	private:
		void Finish() { m_phase = Phase::Idle; m_time = m_hold = 0.0f; m_sawPlaying = false; }

		Phase m_phase = Phase::Idle;
		float m_time = 0.0f;
		float m_hold = 0.0f;
		float m_waited = 0.0f;
		bool m_sawPlaying = false;
		bool m_requested = false;
		bool m_done = false;
	};
}
