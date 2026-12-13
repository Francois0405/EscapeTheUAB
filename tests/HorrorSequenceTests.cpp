// Logica portable de la cinematica de terror de Hirity (audios 41-43): activacion unica, fases ligadas a la
// reproduccion efectiva, continuidad de los efectos, clientes tardios, interrupcion y restauracion.
#include "src/gameplay/hirity/HorrorSequence.h"
#include <cmath>
#include <iostream>
#include <string>

using game::hiriti::HorrorEffects;
using game::hiriti::HorrorSequence;

namespace
{
	int failures = 0;
	void Check(bool ok, const char* message) { if (!ok) { std::cerr << "FAIL: " << message << '\n'; ++failures; } }
	bool Neutral(const HorrorEffects& e)
	{
		return !e.active && e.lookBlend == 0 && e.fovScale == 1 && e.shake == 0 && e.vignette == 0 && e.rumble == 0 &&
			e.tension == 0 && !e.lightbar;
	}

	// Simula la reproduccion de una frase de `seconds`: devuelve el id solicitado al terminar (autoridad) o nullptr.
	const char* Play(HorrorSequence& s, float seconds, bool authority, float step = 1.0f / 60.0f)
	{
		float cursor = 0.0f;
		for (float t = 0.0f; t < seconds + 2.0f; t += step)
		{
			const bool playing = t < seconds;
			cursor = playing ? t : 0.0f;
			if (const char* next = s.Update(step, playing, cursor, authority)) return next;
			if (!s.Active()) return nullptr;
		}
		return nullptr;
	}
}

int main()
{
	// Una sola vez por partida: la peticion se acepta una vez y, tras empezar, no se repite.
	{
		HorrorSequence s;
		Check(Neutral(s.Effects()), "idle sequence has no effects");
		Check(s.Request() && s.Pending(), "first request is accepted");
		Check(!s.Request(), "second request while pending is ignored");
		s.OnDialogue("terror.sequence_41");
		Check(s.Active() && !s.Pending() && s.Done(), "line 41 starts the sequence");
		Check(!s.Request(), "cannot request again once started");
	}

	// Cadena completa con autoridad: 41 -> 42 -> 43 -> fin, cada frase se deja terminar.
	{
		HorrorSequence s;
		s.Request();
		s.OnDialogue("terror.sequence_41");
		const char* next = Play(s, 1.59f, true);
		Check(next && std::string(next) == "terror.sequence_42", "authority chains 42 after 41");
		s.OnDialogue(next);
		Check(s.CurrentPhase() == HorrorSequence::Phase::Menace, "42 enters the menace phase");
		next = Play(s, 5.62f, true);
		Check(next && std::string(next) == "terror.sequence_43", "authority chains 43 after 42");
		const HorrorEffects peak = s.Effects();
		Check(peak.fovScale < 0.83f && peak.vignette > 0.6f && peak.shake > 0.6f && peak.rumble > 0.9f && peak.lightbar,
			"menace ends at the peak of every effect");
		s.OnDialogue(next);
		const HorrorEffects start = s.Effects();
		Check(std::abs(start.fovScale - peak.fovScale) < 0.02f && std::abs(start.vignette - peak.vignette) < 0.02f,
			"release starts exactly where menace ended (no jump)");
		Check(Play(s, 1.77f, true) == nullptr, "43 requests nothing further");
		Check(!s.Active() && Neutral(s.Effects()), "everything is restored after 43");
		Check(!s.Request(), "no repetition after finishing");
	}

	// Progresion monotona durante el audio 42 y limites de seguridad (zoom, temblor y vineta moderados).
	{
		HorrorSequence s;
		s.Request();
		s.OnDialogue("terror.sequence_42");
		float lastFov = 1.0f, lastVignette = 0.0f, lastRumble = 0.0f;
		bool monotone = true, bounded = true;
		for (float t = 0.0f; t < 5.6f; t += 0.05f)
		{
			s.Update(0.05f, true, t, true);
			const HorrorEffects e = s.Effects();
			if (e.fovScale > lastFov + 1e-5f || e.vignette < lastVignette - 1e-5f || e.rumble < lastRumble - 1e-5f) monotone = false;
			if (e.fovScale < 0.8f || e.shake > 0.8f || e.vignette > 0.75f) bounded = false;
			lastFov = e.fovScale; lastVignette = e.vignette; lastRumble = e.rumble;
		}
		Check(monotone, "zoom, vignette and rumble progress monotonically while 42 plays");
		Check(bounded, "zoom, shake and vignette stay moderate");
	}

	// La fase sigue el cursor real del audio, no un reloj propio.
	{
		HorrorSequence s;
		s.OnDialogue("terror.sequence_42");
		s.Update(0.016f, true, 2.81f, true);
		const HorrorEffects e = s.Effects();
		Check(e.vignette > 0.3f && e.vignette < 0.5f, "effects follow the audio cursor (half of 42)");
	}

	// Cliente: no encadena, sigue las frases recibidas y se recupera si el anfitrion no envia la siguiente.
	{
		HorrorSequence s;
		s.OnDialogue("terror.sequence_41");
		Check(Play(s, 1.59f, false) == nullptr, "client never chains lines itself");
		Check(s.Active(), "client waits for the host's next line");
		for (int i = 0; i < 400; ++i) s.Update(1.0f / 60.0f, false, 0.0f, false);
		Check(!s.Active() && Neutral(s.Effects()), "client recovers when the host never sends the next line");
	}

	// Silencio sin audio (archivo ausente): la fase termina por tiempo y no queda colgada.
	{
		HorrorSequence s;
		s.OnDialogue("terror.sequence_42");
		const char* next = nullptr;
		for (int i = 0; i < 60 * 8 && !next; ++i) next = s.Update(1.0f / 60.0f, false, 0.0f, true);
		Check(next && std::string(next) == "terror.sequence_43", "silent fallback still advances");
	}

	// Interrupcion y reinicio.
	{
		HorrorSequence s;
		s.OnDialogue("terror.sequence_42");
		s.Update(0.1f, true, 3.0f, true);
		Check(!Neutral(s.Effects()), "effects active mid-sequence");
		s.Abort();
		Check(Neutral(s.Effects()) && !s.Active(), "abort restores every effect at once");
		Check(!s.Request(), "an interrupted sequence is not replayed in the same run");
		s.Reset();
		Check(s.Request(), "a new run can play the sequence again");
	}
	{
		HorrorSequence s;
		s.Request();
		s.Abort();
		Check(!s.Pending(), "abort drops a pending request");
	}

	// Ruido o NaN no rompen el estado.
	{
		HorrorSequence s;
		s.OnDialogue("terror.sequence_42");
		s.Update(std::nanf(""), true, 1.0f, true);
		s.Update(0.016f, true, std::nanf(""), true);
		const HorrorEffects e = s.Effects();
		Check(std::isfinite(e.fovScale) && std::isfinite(e.vignette), "non-finite input keeps effects finite");
		Check(!game::hiriti::IsHorrorSequenceId("terror.sequence") && game::hiriti::IsHorrorSequenceId("terror.sequence_41"),
			"sequence id predicate");
	}

	if (failures) return 1;
	std::cout << "HorrorSequenceTests passed\n";
	return 0;
}
