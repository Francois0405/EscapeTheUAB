#pragma once

// Direccion compartida de Hirity (escritorio y Quest): catalogo de dialogos con prioridades y cooldowns,
// secuencias de expresiones faciales, voces de eventos y avisos de comportamiento (despertar, recuperacion,
// perdido/reencuentro). Es logica portable: el estado lo presta quien la instancia, sin globals de src/app.
#include "src/audio/AudioManager.h"
#include "src/audio/SubtitleManager.h"
#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/gameplay/hirity/HiritiRuntime.h"

#include <functional>
#include <string>
#include <utility>

namespace game::hiriti
{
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
		bool TriggerSequence(const std::string& firstId, const std::string& nextId, bool force = false);
		// Voz de un evento ya existente (ruta de audio): la registra en el catalogo y reacciona con la cara.
		void PlayVoiceCue(const std::string& path, float volume);
		// Avanza subtitulos y la secuencia facial del dialogo activo. Sin `active` solo mantiene la ultima pose.
		void UpdateFaces(bool active, float delta);
		// Llama a UpdateHiriti y emite los dialogos de comportamiento.
		void UpdateBehaviour(const HiritiContext& context, bool canDiscover, bool canProcessCollisions, float delta);
		// Real distress events accepted since the last call (hurt/scared/disturbing/angry lines, damage cues).
		// Presentation-only consumers (server infection pulses) read this; it never affects gameplay.
		int ConsumeAnomalyEvents() { const int n = m_anomalyEvents; m_anomalyEvents = 0; return n; }
		void ResetBehaviour() { m_lostSeconds = 0.0f; m_wasLost = false; }
		void ResetFaceSequence() { m_faceSequenceActive = false; }

	private:
		subtitles::Manager& m_subtitles;
		AudioManager& m_audio;
		HiritiAnimator& m_animator;
		float m_voiceVolume = 1.0f;
		bool m_faceSequenceActive = false;
		std::string m_queuedDialogue;
		float m_lostSeconds = 0.0f;
		bool m_wasLost = false;
		int m_anomalyEvents = 0;
		std::function<void(const std::string&)> m_acceptedDialogue;
	};

	// Indice de variante facial local para una expresion del catalogo (10 = neutral).
	int FaceForExpression(const std::string& expression);
}
