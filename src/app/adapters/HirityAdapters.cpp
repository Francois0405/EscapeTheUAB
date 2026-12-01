#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/adapters/GrabTrace.h"
#include <filesystem>

// State used only by this file.
namespace
{
	game::HiritiAudioTimer hiritiAudioTimer;
	bool ambientEnabled = true;
	float voiceVolume = 1.0f;
	float ambientInterval = 135.0f;
	bool faceSequenceActive = false;
	float lostSeconds = 0.0f;
	bool wasLost = false;
}

bool& hirityAmbientEnabled() { return ambientEnabled; }
float& hirityVoiceVolume() { return voiceVolume; }
float& hirityAmbientInterval() { return ambientInterval; }

// Contexto prestado a src/gameplay/hirity: el estado sigue siendo de src/app.
const game::hiriti::HiritiContext& hiritiBindings()
{
	static const game::hiriti::HiritiContext contexto{
		audioManager, hiritiAnimator, hiritiAudioTimer, sceneObjects, physicsScene, physicsWorld,
		networkGame, hiritiFollowPlayerEnabled, hiritiFollowStopDistance, hiritiFollowMaxSpeed,
		[](glm::vec3& origen, glm::vec3& direccion) { gazeOriginAndDirection(origen, direccion); },
		[] { return glm::vec2(static_cast<float>(n[0] - opvN.x), static_cast<float>(n[1] - opvN.y)); },
		[] { return glfwGetTime(); },
		[] { return grabTraceEnabled(); },
		[](const std::string& registro) { emitGrabTrace(registro); },
		[](const char* evento, uint32_t id, net::PeerId peer, net::PeerId propietario,
			const glm::vec3& position, const glm::vec3& punto, const char* detalle)
			{ traceGrab(evento, id, peer, propietario, position, punto, detalle); },
		[](const std::string& path, float volume) {
			const auto id = subtitleManager.IdForAudio(path);
			if (id.empty()) return;
			const bool accepted = subtitleManager.Trigger(id, [volume](const std::string& file) { return audioManager.playOneShot(file, volume * voiceVolume); },
				[](unsigned int playback) { return audioManager.isPlaying(playback); },
				[](unsigned int playback) { audioManager.stopOneShot(playback); }, false,
				[](const std::string& file) { std::error_code e; return std::filesystem::is_regular_file(file, e); });
			if (accepted)
			{
				if (faceSequenceActive) hiritiAnimator.SetFaceVariant(10);
				faceSequenceActive = false;
				if (id == "damage.short" || id == "damage.long") hiritiAnimator.ReactFace(1, 2.0f);
			}
		}
	};
	return contexto;
}

void playHiritiSoundCue(const std::string& ruta, float volumenBase)
{
	game::hiriti::PlayHiritiSound(hiritiBindings(), ruta, volumenBase);
}

void updateHiritiBehaviour(bool puedeDescubrir, bool puedeProcesarColisiones, float delta)
{
	const bool descubierto = hiritiAnimator.IsDiscovered();
	if (!descubierto) { lostSeconds = 0.0f; wasLost = false; }
	const bool seguimientoSuspendido = hiritiAnimator.IsFollowSuspended();
	game::hiriti::UpdateHiriti(hiritiBindings(), puedeDescubrir, puedeProcesarColisiones, delta);
	if (!descubierto && hiritiAnimator.IsDiscovered()) triggerHirityDialogue("intro.wakeup");
	if (seguimientoSuspendido && !hiritiAnimator.IsFollowSuspended() && hiritiAnimator.IsDiscovered())
		triggerHirityDialogue("interaction.recovery");
	if (puedeProcesarColisiones && hiritiAnimator.IsDiscovered() && physicsWorld.HasPlayerBody() && delta > 0.0f)
	{
		const auto it = std::find_if(sceneObjects.begin(), sceneObjects.end(), [](const SceneObject& obj) { return obj.id == "hiriti"; });
		if (it != sceneObjects.end())
		{
			const int index = static_cast<int>(std::distance(sceneObjects.begin(), it));
			glm::vec3 pos = it->position;
			physicsScene->DynamicObjectPosition(index, pos);
			const glm::vec3 feet = physicsWorld.PlayerFeetPosition();
			const float distance = glm::length(glm::vec2(pos.x - feet.x, pos.y - feet.y));
			if (distance > 8.0f && !hiritiAnimator.IsFollowSuspended())
			{
				lostSeconds += delta;
				if (lostSeconds >= 60.0f && !wasLost) { wasLost = true; triggerHirityDialogue("search.lost"); }
			}
			else if (distance < 4.0f)
			{
				if (wasLost) triggerHirityDialogue("search.follow");
				wasLost = false; lostSeconds = 0.0f;
			}
			else if (!wasLost) lostSeconds = 0.0f;
		}
	}
}

bool triggerHirityDialogue(const std::string& id, bool force)
{
	const bool triggered = subtitleManager.Trigger(id, [](const std::string& path) { return audioManager.playOneShot(path, voiceVolume); },
		[](unsigned int playback) { return audioManager.isPlaying(playback); },
		[](unsigned int playback) { audioManager.stopOneShot(playback); }, force,
		[](const std::string& path) { std::error_code error; return std::filesystem::is_regular_file(path, error); });
	if (triggered)
	{
		faceSequenceActive = false;
		for (const auto& line : subtitleManager.DialogueLines())
		{
			if (line.id != id) continue;
			if (!line.faceStages.empty()) break;
			// Local indices correspond to the 13 opt-in capture variants.
			int face = 10;
			if (line.expression == "happy") face = 12;
			else if (line.expression == "talking") face = 12;
			else if (line.expression == "angry") face = 0;
			else if (line.expression == "sad") face = 11;
			else if (line.expression == "bored") face = 9;
			else if (line.expression == "scared" || line.expression == "pain") face = 1;
			else if (line.expression == "focused") face = 2;
			else if (line.expression == "disturbing") face = 4;
			hiritiAnimator.ReactFace(face, line.silentDuration);
			break;
		}
	}
	return triggered;
}

void updateAmbientSound(bool activo, float delta)
{
	hiritiAudioTimer.SetInterval(ambientInterval);
	if (activo)
	{
		subtitleManager.Advance(delta);
		hiritiAnimator.AdvanceFace(delta);
		int face = 10;
		if (!hiritiAnimator.AutomaticExpressions()) faceSequenceActive = false;
		else if (subtitleManager.DialogueFace([](unsigned int id) { return audioManager.isPlaying(id); },
			[](unsigned int id) { return audioManager.playbackCursorSeconds(id); }, face))
		{
			hiritiAnimator.SetFaceVariant(face);
			faceSequenceActive = true;
		}
		else if (faceSequenceActive) { hiritiAnimator.SetFaceVariant(10); faceSequenceActive = false; }
	}
	game::hiriti::UpdateAmbientAudio(hiritiBindings(), activo && ambientEnabled, delta);
}
