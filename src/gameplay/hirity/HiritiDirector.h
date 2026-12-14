#pragma once

// Direccion compartida de Hirity (escritorio y Quest): catalogo de dialogos con prioridades y cooldowns,
// secuencias de expresiones faciales, voces de eventos y avisos de comportamiento (despertar, recuperacion,
// perdido/reencuentro). Es logica portable: el estado lo presta quien la instancia, sin globals de src/app.
#include "src/audio/AudioManager.h"
#include "src/audio/SubtitleManager.h"
#include "src/gameplay/hirity/AmbientEffects.h"
#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/gameplay/hirity/HiritiRuntime.h"
#include "src/gameplay/hirity/HorrorSequence.h"

#include <functional>
#include <random>
#include <string>
#include <string_view>
#include <utility>

namespace game::hiriti
{
	inline bool IsKeyboardOnlyDialogue(std::string_view id)
	{
		return id == "story.grab_me" || id == "hiro.keyboard.08" || id == "hiro.keyboard.09";
	}

	class HiritiDirector
	{
	public:
		HiritiDirector(subtitles::Manager& subtitles, AudioManager& audio, HiritiAnimator& animator)
			: m_subtitles(subtitles), m_audio(audio), m_animator(animator) {}

		float& VoiceVolume() { return m_voiceVolume; }
		void SetAcceptedDialogueCallback(std::function<void(const std::string&)> callback)
		{ m_acceptedDialogue = std::move(callback); }

		// Dispara una entrada del catalogo (voz + subtitulos + expresion). Devuelve si fue aceptada.
		bool Trigger(const std::string& id, bool force = false);
		// Encadenado: `id` suena al terminar la frase actual (o ya, si no hay ninguna). Solo la autoridad.
		bool TriggerAfterCurrent(const std::string& id);
		void CancelQueuedDialogue() { m_queuedDialogue.clear(); }
		// Voz de un evento ya existente (ruta de audio): la registra en el catalogo y reacciona con la cara.
		bool PlayVoiceCue(const std::string& path, float volume);
		// Avanza subtitulos y la secuencia facial del dialogo activo. Sin `active` solo mantiene la ultima pose.
		void UpdateFaces(bool active, float delta);
		// Only the authoritative host/offline game calls this during active play.
		void UpdateSilence(bool active, bool allowSongs, float delta);
		// Golpes y silbidos. Solo la autoridad: devuelve el id del efecto que ha empezado ("" si ninguno) para
		// replicarlo. `active` usa las mismas condiciones que el silencio; `allowed` exige el tutorial completado.
		std::string UpdateEffects(bool active, bool allowed, float delta, const std::vector<SceneObject>& objects,
			const glm::vec3& playerFeet, const glm::vec3& hirity);
		// Reproduce un efecto decidido (aqui o por el anfitrion). No toca voz, cara ni subtitulos de dialogo.
		bool PlayEffect(const std::string& id, const std::vector<SceneObject>& objects, const glm::vec3& hirity);
		// Llama a UpdateHiriti y emite los dialogos de comportamiento.
		void UpdateBehaviour(const HiritiContext& context, bool canDiscover, bool canProcessCollisions, float delta);
		// Real distress events accepted since the last call (hurt/scared/disturbing/angry lines, damage cues).
		// Presentation-only consumers (server infection pulses) read this; it never affects gameplay.
		// Playback of an accepted «No mires detrás de ti» not yet consumed (0 = none), on every device that hears it.
		unsigned int TakeBehindWarning() { const unsigned int p = m_behindPlayback; m_behindPlayback = 0; return p; }
		int ConsumeAnomalyEvents() { const int n = m_anomalyEvents; m_anomalyEvents = 0; return n; }
		// Cinematica de terror (41-43). `RequestHorrorSequence` es idempotente y solo la autoridad la invoca;
		// `UpdateHorror` espera a que acabe la frase en curso, encadena las tres tomas y, en clientes, solo sigue.
		bool RequestHorrorSequence() { return m_horror.Request(); }
		void UpdateHorror(bool authority, bool canStart, float delta);
		HorrorEffects HorrorState() const { return m_horror.Effects(); }
		bool HorrorActive() const { return m_horror.Active() || m_horror.Pending(); }
		void AbortHorror() { m_horror.Abort(); CancelQueuedDialogue(); }
		void ResetHorror() { m_horror.Reset(); CancelQueuedDialogue(); }
		void ResetBehaviour() { m_lostSeconds = 0.0f; m_wasLost = false;
			m_sinceDialogue = m_sinceImportant = 0.0f; m_lastSilenceId.clear(); m_revealed = false;
			CancelQueuedDialogue(); m_effects.Reset(); }
		void ResetFaceSequence() { m_faceSequenceActive = false; }

	private:
		subtitles::Manager& m_subtitles;
		AudioManager& m_audio;
		HiritiAnimator& m_animator;
		float m_voiceVolume = 0.8f;
		bool m_faceSequenceActive = false;
		std::string m_queuedDialogue;
		float m_lostSeconds = 0.0f;
		bool m_wasLost = false;
		int m_anomalyEvents = 0;
		float m_sinceDialogue = 0.0f;
		float m_sinceImportant = 0.0f;
		bool m_revealed = false;
		unsigned int m_lastPlayback = 0;
		unsigned int m_behindPlayback = 0;
		unsigned int m_horrorPlayback = 0;
		HorrorSequence m_horror;
		AmbientEffects m_effects;
		unsigned int m_effectPlayback = 0;
		std::string m_lastSilenceId;
		std::mt19937 m_random{std::random_device{}()};
		std::function<void(const std::string&)> m_acceptedDialogue;
	};

	// Indice de variante facial local para una expresion del catalogo (10 = neutral).
	int FaceForExpression(const std::string& expression);
}
