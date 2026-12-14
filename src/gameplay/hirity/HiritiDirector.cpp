#include "src/gameplay/hirity/HiritiDirector.h"
#include "src/gameplay/hirity/BehindScare.h"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <cmath>
#include <vector>

namespace game::hiriti
{
	namespace
	{
		// Canciones, bromas y risas: comparten separacion con los efectos ambientales.
		bool IsFlourish(const std::string& id)
		{
			return id.rfind("hiro.joke.", 0) == 0 || id.rfind("hiro.song.", 0) == 0 || id == "hiro.reaction.45";
		}
	}

	int FaceForExpression(const std::string& expression)
	{
		// Los indices corresponden a las 13 variantes opcionales de captura local.
		if (expression == "happy" || expression == "talking") return 12;
		if (expression == "angry") return 0;
		if (expression == "sad") return 11;
		if (expression == "bored") return 9;
		if (expression == "scared" || expression == "pain") return 1;
		if (expression == "focused") return 2;
		if (expression == "disturbing") return 4;
		return 10;
	}

	bool HiritiDirector::Trigger(const std::string& id, bool force)
	{
		// La cinematica es la unica que puede hablar mientras esta activa; sus frases solo las lanza la autoridad
		// (o llegan replicadas del anfitrion con `force`), nunca una peticion de un cliente.
		const bool sequenceLine = IsHorrorSequenceId(id);
		if (sequenceLine ? !force : m_horror.Active()) return false;
		if (IsAmbientEffectId(id)) return false;   // los efectos no son voz: ver PlayEffect
		const unsigned int previous = m_lastPlayback;
		const bool triggered = m_subtitles.Trigger(id,
			[this](const std::string& path) {
				return m_lastPlayback = m_audio.playHirityVoice(path, m_voiceVolume * m_subtitles.GainForAudio(path)); },
			[this](unsigned int playback) { return m_audio.isPlaying(playback); },
			[this](unsigned int playback) { m_audio.stopOneShot(playback); }, force,
			[](const std::string& path) { std::error_code error; return std::filesystem::is_regular_file(path, error); });
		if (!triggered) return false;
		if (id == kBehindLineId && m_lastPlayback != previous && m_audio.isPlaying(m_lastPlayback)) m_behindPlayback = m_lastPlayback;
		m_sinceDialogue = 0.0f;
		if (IsFlourish(id)) m_effects.NoteFlourish();
		if (id.rfind("ambient.", 0) != 0 && id.rfind("hiro.ambient.", 0) != 0 && id.rfind("hiro.joke.", 0) != 0 &&
			id.rfind("hiro.song.", 0) != 0 && id.rfind("hiro.terror.", 0) != 0)
			m_sinceImportant = 0.0f;
		if (id == "terror.sequence_43") m_revealed = true;
		if (sequenceLine)
		{
			CancelQueuedDialogue(); m_horror.OnDialogue(id); m_horrorPlayback = m_lastPlayback;
			if (m_effectPlayback) m_audio.stopOneShot(m_effectPlayback);   // nada compite con la cinematica
		}
		if (m_acceptedDialogue) m_acceptedDialogue(id);
		m_faceSequenceActive = false;
		for (const auto& line : m_subtitles.DialogueLines())
		{
			if (line.id != id) continue;
			// A hint or story line does not compete with a knock or a whistle.
			if (line.priority >= 20 && m_effectPlayback) m_audio.stopOneShot(m_effectPlayback);
			if (line.expression == "scared" || line.expression == "pain" || line.expression == "disturbing" || line.expression == "angry")
				++m_anomalyEvents;
			if (!line.faceStages.empty()) break;
			m_animator.ReactFace(FaceForExpression(line.expression), line.silentDuration);
			break;
		}
		return true;
	}

	bool HiritiDirector::TriggerAfterCurrent(const std::string& id)
	{
		if (!m_subtitles.DialogueInProgress([this](unsigned int playback) { return m_audio.isPlaying(playback); }))
			return Trigger(id, true);
		m_queuedDialogue = id;
		return true;
	}

	bool HiritiDirector::PlayVoiceCue(const std::string& path, float volume)
	{
		const auto id = m_subtitles.IdForAudio(path);
		if (id.empty() || m_horror.Active()) return false;
		const bool accepted = m_subtitles.Trigger(id,
			[this, volume](const std::string& file) {
				return m_lastPlayback = m_audio.playHirityVoice(file, volume * m_voiceVolume * m_subtitles.GainForAudio(file)); },
			[this](unsigned int playback) { return m_audio.isPlaying(playback); },
			[this](unsigned int playback) { m_audio.stopOneShot(playback); }, false,
			[](const std::string& file) { std::error_code error; return std::filesystem::is_regular_file(file, error); });
		if (!accepted) return false;
		if (id == kBehindLineId && m_lastPlayback && m_audio.isPlaying(m_lastPlayback)) m_behindPlayback = m_lastPlayback;
		// Coughs and footsteps are non-verbal ambience, so they do not count as
		// a spoken interruption of the silence timer.
		if (id != "ambient.cough" && id != "ambient.steps")
			m_sinceDialogue = m_sinceImportant = 0.0f;
		if (IsFlourish(id)) m_effects.NoteFlourish();
		if (m_acceptedDialogue) m_acceptedDialogue(id);
		if (m_faceSequenceActive) m_animator.SetFaceVariant(10);
		m_faceSequenceActive = false;
		if (id == "damage.short" || id == "damage.long") { m_animator.ReactFace(1, 2.0f); ++m_anomalyEvents; }
		return true;
	}

	void HiritiDirector::UpdateSilence(bool active, bool allowSongs, float delta)
	{
		if (!active || !m_animator.IsDiscovered() || !std::isfinite(delta) || delta <= 0.0f) return;
		if (HorrorActive()) { m_sinceDialogue = 0.0f; return; }   // ni comentarios ni canciones durante la cinematica
		m_sinceDialogue += delta;
		m_sinceImportant += delta;
		if (m_sinceDialogue < 45.0f) return;
		static const std::vector<std::string> comments{
			"hiro.ambient.11", "hiro.ambient.12", "hiro.ambient.14",
			"hiro.ambient.17", "hiro.ambient.18", "ambient.terror_heard"};
		static const std::vector<std::string> unsettling{
			"hiro.ambient.18", "hiro.terror.40", "hiro.terror.44", "ambient.terror_heard"};
		static const std::vector<std::string> jokes{
			"hiro.joke.01", "hiro.joke.61", "hiro.song.62", "hiro.song.64"};
		const bool joke = allowSongs && m_sinceImportant >= 75.0f && m_effects.FlourishReady() &&
			std::uniform_int_distribution<int>(0, 3)(m_random) == 0;
		const bool scary = m_revealed && std::uniform_int_distribution<int>(0, 2)(m_random) != 0;
		const auto& pool = joke ? jokes : scary ? unsettling : comments;
		std::vector<std::string> choices;
		for (const auto& id : pool) if (id != m_lastSilenceId) choices.push_back(id);
		if (choices.empty()) return;
		const auto& id = choices[std::uniform_int_distribution<size_t>(0, choices.size() - 1)(m_random)];
		if (Trigger(id)) m_lastSilenceId = id;
	}

	std::string HiritiDirector::UpdateEffects(bool active, bool allowed, float delta,
		const std::vector<SceneObject>& objects, const glm::vec3& playerFeet, const glm::vec3& hirity)
	{
		const bool quiet = m_queuedDialogue.empty() &&
			!m_subtitles.DialogueInProgress([this](unsigned int id) { return m_audio.isPlaying(id); });
		const auto cue = m_effects.Update(active, allowed && m_animator.IsDiscovered() && !HorrorActive(),
			quiet, m_revealed, delta);
		if (cue == AmbientEffects::Cue::None) return {};
		std::string id(kWhistleId);
		if (cue == AmbientEffects::Cue::Knock)
		{
			const int table = PickKnockTable(objects, playerFeet, m_random);
			if (table < 0) return {};
			id = KnockId(objects[table]);
		}
		if (!PlayEffect(id, objects, hirity)) return {};
		m_effects.Played(cue);
		return id;
	}

	bool HiritiDirector::PlayEffect(const std::string& id, const std::vector<SceneObject>& objects,
		const glm::vec3& hirity)
	{
		if (m_horror.Active()) return false;
		glm::vec3 position = hirity;
		const bool whistle = id == kWhistleId;
		if (!whistle && !KnockPosition(id, objects, position)) return false;
		const float volume = (whistle ? 0.7f : 1.0f) * m_audio.editorSettings().effects;
		m_effectPlayback = m_audio.playSpatialOneShot(whistle ? kWhistleAudio : kKnockAudio, volume,
			position.x, position.y, position.z);
		return true;
	}

	void HiritiDirector::UpdateHorror(bool authority, bool canStart, float delta)
	{
		if (!std::isfinite(delta) || delta <= 0.0f) return;
		if (m_horror.Pending() && !m_horror.Active())
		{
			// Solo arranca la autoridad, con Hirity presente y sin menus; deja terminar la frase que ya suena.
			if (!authority) { m_horror.Reset(); return; }
			if (!canStart || !m_animator.IsDiscovered()) return;
			const bool busy = m_lastPlayback != 0 && m_audio.isPlaying(m_lastPlayback);
			m_horror.AddWait(delta);
			if (busy && m_horror.Waited() < 6.0f) return;
			if (!Trigger(HorrorSequence::kId[0], true)) m_horror.AddWait(delta);
			return;
		}
		if (!m_horror.Active()) return;
		const bool playing = m_horrorPlayback != 0 && m_audio.isPlaying(m_horrorPlayback);
		const float cursor = playing ? m_audio.playbackCursorSeconds(m_horrorPlayback) : 0.0f;
		if (const char* next = m_horror.Update(delta, playing, cursor, authority)) Trigger(next, true);
	}

	void HiritiDirector::UpdateFaces(bool active, float delta)
	{
		if (!active) return;
		m_subtitles.Advance(delta);
		if (!m_queuedDialogue.empty() && !m_subtitles.DialogueInProgress(
			[this](unsigned int id) { return m_audio.isPlaying(id); }))
		{
			const std::string next = std::move(m_queuedDialogue);
			m_queuedDialogue.clear();
			Trigger(next, true);
		}
		m_animator.AdvanceFace(delta);
		int face = 10;
		if (!m_animator.AutomaticExpressions()) m_faceSequenceActive = false;
		else if (m_subtitles.DialogueFace([this](unsigned int id) { return m_audio.isPlaying(id); },
			[this](unsigned int id) { return m_audio.playbackCursorSeconds(id); }, face))
		{
			m_animator.SetFaceVariant(face);
			m_faceSequenceActive = true;
		}
		else if (m_faceSequenceActive) { m_animator.SetFaceVariant(10); m_faceSequenceActive = false; }
	}

	void HiritiDirector::UpdateBehaviour(const HiritiContext& context, bool canDiscover, bool canProcessCollisions, float delta)
	{
		const bool wasDiscovered = m_animator.IsDiscovered();
		if (!wasDiscovered) ResetBehaviour();
		const bool wasSuspended = m_animator.IsFollowSuspended();
		UpdateHiriti(context, canDiscover, canProcessCollisions, delta);
		// One wake-up voice per run: the scripted intro plays the same line, which is `once`.
		if (!wasDiscovered && m_animator.IsDiscovered()) Trigger("intro.awake_new");
		if (wasSuspended && !m_animator.IsFollowSuspended() && m_animator.IsDiscovered()) Trigger("interaction.recovery");
		if (!(canProcessCollisions && m_animator.IsDiscovered() && context.physicsWorld.HasPlayerBody() && delta > 0.0f)) return;
		const auto it = std::find_if(context.sceneObjects.begin(), context.sceneObjects.end(),
			[](const SceneObject& obj) { return obj.id == "hiriti"; });
		if (it == context.sceneObjects.end()) return;
		const int index = static_cast<int>(std::distance(context.sceneObjects.begin(), it));
		glm::vec3 pos = it->position;
		context.physicsScene->DynamicObjectPosition(index, pos);
		const glm::vec3 feet = context.physicsWorld.PlayerFeetPosition();
		const float distance = glm::length(glm::vec2(pos.x - feet.x, pos.y - feet.y));
		if (distance > 8.0f && !m_animator.IsFollowSuspended())
		{
			m_lostSeconds += delta;
			if (m_lostSeconds >= 60.0f && !m_wasLost) { m_wasLost = true; Trigger("search.lost"); }
		}
		else if (distance < 4.0f)
		{
			if (m_wasLost) Trigger("search.follow");
			m_wasLost = false; m_lostSeconds = 0.0f;
		}
		else if (!m_wasLost) m_lostSeconds = 0.0f;
	}
}
