#include "src/gameplay/hirity/HiritiDirector.h"

#include <algorithm>
#include <filesystem>
#include <iterator>

namespace game::hiriti
{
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
		const bool triggered = m_subtitles.Trigger(id,
			[this](const std::string& path) { return m_audio.playHirityVoice(path, m_voiceVolume); },
			[this](unsigned int playback) { return m_audio.isPlaying(playback); },
			[this](unsigned int playback) { m_audio.stopOneShot(playback); }, force,
			[](const std::string& path) { std::error_code error; return std::filesystem::is_regular_file(path, error); });
		if (!triggered) return false;
		if (m_acceptedDialogue) m_acceptedDialogue(id);
		m_faceSequenceActive = false;
		for (const auto& line : m_subtitles.DialogueLines())
		{
			if (line.id != id) continue;
			if (line.expression == "scared" || line.expression == "pain" || line.expression == "disturbing" || line.expression == "angry")
				++m_anomalyEvents;
			if (!line.faceStages.empty()) break;
			m_animator.ReactFace(FaceForExpression(line.expression), line.silentDuration);
			break;
		}
		return true;
	}

	bool HiritiDirector::TriggerSequence(const std::string& firstId, const std::string& nextId, bool force)
	{
		if (!m_queuedDialogue.empty() || !Trigger(firstId, force)) return false;
		m_queuedDialogue = nextId;
		return true;
	}

	void HiritiDirector::PlayVoiceCue(const std::string& path, float volume)
	{
		const auto id = m_subtitles.IdForAudio(path);
		if (id.empty()) return;
		const bool accepted = m_subtitles.Trigger(id,
			[this, volume](const std::string& file) { return m_audio.playHirityVoice(file, volume * m_voiceVolume); },
			[this](unsigned int playback) { return m_audio.isPlaying(playback); },
			[this](unsigned int playback) { m_audio.stopOneShot(playback); }, false,
			[](const std::string& file) { std::error_code error; return std::filesystem::is_regular_file(file, error); });
		if (!accepted) return;
		if (m_acceptedDialogue) m_acceptedDialogue(id);
		if (m_faceSequenceActive) m_animator.SetFaceVariant(10);
		m_faceSequenceActive = false;
		if (id == "damage.short" || id == "damage.long") { m_animator.ReactFace(1, 2.0f); ++m_anomalyEvents; }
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
		if (!wasDiscovered && m_animator.IsDiscovered()) Trigger("intro.wakeup");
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
