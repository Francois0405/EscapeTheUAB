// Dialogue chaining (wake-up, then the phone line) on the shared director, with the real catalogue and no audio
// device: every line is timed by its subtitle duration.
#include "src/gameplay/hirity/HiritiDirector.h"
#include "src/scene/SceneLoader.h"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; }
	}

	using game::hiriti::AmbientEffects;

	void CheckSchedule()
	{
		AmbientEffects idle;
		bool silent = true;
		for (int i = 0; i < 2000; ++i)
			silent = silent && idle.Update(false, true, true, true, 1.0f) == AmbientEffects::Cue::None &&
				idle.Update(true, true, false, true, 1.0f) == AmbientEffects::Cue::None;
		Check(silent, "no effects while inactive or while someone is speaking");

		for (const bool terror : {false, true})
		{
			AmbientEffects schedule;
			float last = -1.0f, lastKnock = -1.0f, lastWhistle = -1.0f;
			int knocks = 0, whistles = 0;
			for (int second = 0; second < 3000; ++second)
			{
				const auto cue = schedule.Update(true, true, true, terror, 1.0f);
				if (cue == AmbientEffects::Cue::None) continue;
				const float now = static_cast<float>(second);
				Check(now >= 100.0f, "no effect right at the start");
				Check(last < 0.0f || now - last >= AmbientEffects::kSharedGap, "shared gap between effects");
				if (cue == AmbientEffects::Cue::Knock) {
					Check(lastKnock < 0.0f || now - lastKnock >= AmbientEffects::kKnockCooldown, "knock cooldown");
					lastKnock = now; ++knocks;
				} else {
					Check(lastWhistle < 0.0f || now - lastWhistle >= AmbientEffects::kWhistleCooldown, "whistle cooldown");
					lastWhistle = now; ++whistles;
				}
				last = now;
				schedule.Played(cue);
			}
			Check(whistles >= 3 && (terror ? knocks >= 3 : knocks == 0), "knocks belong to the revealed phase");
		}

		AmbientEffects flourish;
		for (int i = 0; i < 1000; ++i) flourish.Update(true, true, false, true, 1.0f);
		flourish.NoteFlourish();   // a song or a laugh has just played
		bool early = false;
		for (int i = 0; i < 80; ++i) early = early || flourish.Update(true, true, true, true, 1.0f) != AmbientEffects::Cue::None;
		Check(!early, "an effect does not follow a song or a laugh");

		AmbientEffects muted;
		muted.NoteFlourish();
		bool played = false;
		for (int i = 0; i < 1000; ++i) played = played || muted.Update(true, false, true, true, 1.0f) != AmbientEffects::Cue::None;
		Check(!played && muted.FlourishReady(), "with effects off, songs stay available");
	}

	// Real audio engine without a device, real catalogue and real scene.
	void CheckEffectsAndGain()
	{
		std::filesystem::current_path(std::filesystem::path(ENTORNVGI_SOURCE_ASSETS_DIR).parent_path());
		subtitles::Manager subtitles;
		std::string error;
		Check(subtitles.LoadFile("assets/subtitles/hirity.json", error), "catalogue reloads");
		for (const auto& line : subtitles.DialogueLines())
			Check(line.id != "hiro.joke.63" && line.audio.find("_63") == std::string::npos &&
				line.audio.find("_59") == std::string::npos, "discarded takes 59 and 63 are not catalogued");
		Check(!std::filesystem::exists("assets/audio/hirity/dialogue/ambient/joke_63.ogg"), "take 63 is not shipped");

		AudioManager audio;
		if (!audio.init(true, "assets/audio")) { Check(false, "audio engine without device"); return; }
		std::string playedPath;
		float playedVolume = -1.0f;
		audio.setPlaybackListener([&](const std::string& path, unsigned int playback, float volume) {
			playedPath = path; playedVolume = volume; subtitles.OnPlay(path, playback);
		});
		game::HiritiAnimator animator;
		game::hiriti::HiritiDirector director(subtitles, audio, animator);
		std::vector<std::string> published;
		director.SetAcceptedDialogueCallback([&](const std::string& id) { published.push_back(id); });

		Check(director.Trigger("hiro.song.62") && std::abs(playedVolume - 0.35f * 0.8f) < 1.0e-4f,
			"the sung take plays at 35 % of a normal voice");
		subtitles.ResetDialogue([&](unsigned int id) { audio.stopOneShot(id); });
		Check(director.Trigger("intro.phone") && std::abs(playedVolume - 0.8f) < 1.0e-4f, "other lines play at the 80 % voice level");
		subtitles.ResetDialogue([&](unsigned int id) { audio.stopOneShot(id); });
		published.clear();

		SceneData scene;
		if (!LoadSceneDataJson("assets/scenes/aula_informatica_calibrada.json", scene, error)) {
			Check(false, "real scene loads");
			return;
		}
		const glm::vec3 hirity(1.0f, 1.0f, -2.5f);
		const glm::vec3 feet(0.0f, -15.0f, -3.0f);
		std::mt19937 random(1);
		const int table = game::hiriti::PickKnockTable(scene.objetos, feet, random);
		Check(table >= 0 && game::hiriti::IsTable(scene.objetos[table]), "the classroom has a table to knock on");
		const std::string knock = game::hiriti::KnockId(scene.objetos[table]);
		for (const SceneObject& object : scene.objetos) {
			if (!game::hiriti::IsTable(object)) continue;
			const std::string id = game::hiriti::KnockId(object);
			glm::vec3 position;
			Check(netgame::IsValidHirityDialogueId(std::vector<uint8_t>(id.begin(), id.end())) &&
				game::hiriti::KnockPosition(id, scene.objetos, position) &&
				glm::length(position - object.position) < 1.0f, "every table has a valid, unambiguous network id");
		}
		// A device that lists the scene objects in another order finds the same table.
		std::vector<SceneObject> reordered(scene.objetos.rbegin(), scene.objetos.rend());
		glm::vec3 here(0.0f), there(1.0f);
		Check(game::hiriti::KnockPosition(knock, scene.objetos, here) &&
			game::hiriti::KnockPosition(knock, reordered, there) && here == there, "object order does not matter");
		const int face = animator.FaceVariant();
		Check(!director.Trigger(knock, true) && !director.Trigger("fx.whistle", true),
			"effects never enter the voice path");
		Check(director.PlayEffect(knock, scene.objetos, hirity) &&
			playedPath == game::hiriti::kKnockAudio, "a knock plays from a real table");
		subtitles::Visible caption;
		Check(subtitles.Current([&](unsigned int id) { return audio.isPlaying(id); },
			[&](unsigned int id) { return audio.playbackCursorSeconds(id); }, {true, true}, caption) &&
			caption.text == "[Tres golpes en una mesa]" && caption.speaker.empty(), "accessibility caption");
		director.UpdateFaces(true, 0.5f);
		Check(animator.FaceVariant() == face && published.empty() &&
			!subtitles.DialogueInProgress([&](unsigned int id) { return audio.isPlaying(id); }),
			"an effect is not dialogue: no face, no line in progress");
		for (const char* bad : {"fx.knock.99999999999", "fx.knock.x", "fx.knock.", "fx.other"})
			Check(!director.PlayEffect(bad, scene.objetos, hirity), "a malformed effect id is ignored");

		// The authoritative scheduler: nothing before discovery, knocks only after the reveal.
		const auto run = [&](int seconds) {
			std::vector<std::string> ids;
			for (int i = 0; i < seconds; ++i) {
				audio.advanceWithoutDevice(48000);
				director.UpdateFaces(true, 1.0f);
				const std::string id = director.UpdateEffects(true, true, 1.0f, scene.objetos, feet, hirity);
				if (!id.empty()) ids.push_back(id);
			}
			return ids;
		};
		Check(run(1000).empty(), "no effects before Hirity is discovered");
		animator.DiscoverByInteraction();
		director.ResetBehaviour();
		auto ids = run(900);
		Check(!ids.empty(), "whistles play once discovered");
		for (const auto& id : ids) Check(id == "fx.whistle", "no knocks before the reveal");
		director.Trigger("terror.sequence_43", true);
		director.AbortHorror();   // the reveal stays; the cinematic itself is over
		ids = run(900);
		bool knocked = false;
		for (const auto& id : ids) knocked = knocked || id.rfind("fx.knock.", 0) == 0;
		Check(knocked, "knocks play after the reveal");
		director.ResetHorror();   // the sequence runs once per game
		director.RequestHorrorSequence();
		Check(run(900).empty(), "nothing competes with the cinematic");
		audio.shutdown();
	}
}

int main()
{
	CheckSchedule();
	subtitles::Manager subtitles;
	std::string error;
	if (!subtitles.LoadFile(ENTORNVGI_SOURCE_ASSETS_DIR "/subtitles/hirity.json", error)) {
		std::cerr << "catalogue: " << error << '\n';
		return 1;
	}
	AudioManager audio;   // never initialised: playback ids are 0
	game::HiritiAnimator animator;
	game::hiriti::HiritiDirector director(subtitles, audio, animator);
	std::vector<std::string> accepted;
	director.SetAcceptedDialogueCallback([&](const std::string& id) { accepted.push_back(id); });
	const auto advance = [&](float seconds) { director.UpdateFaces(true, seconds); };
	const auto restart = [&] { subtitles.ResetDialogue(); director.ResetHorror(); accepted.clear(); };
	const std::vector<std::string> wakeOnly{"intro.awake_new"};
	const std::vector<std::string> wakeThenPhone{"intro.awake_new", "intro.phone"};

	Check(director.TriggerAfterCurrent("intro.phone") && accepted == std::vector<std::string>{"intro.phone"},
		"an idle director plays the chained line at once");

	restart();
	Check(director.Trigger("intro.awake_new"), "the wake-up line plays");
	Check(director.TriggerAfterCurrent("intro.phone") && accepted == wakeOnly, "the phone line waits");
	advance(1.0f);
	Check(accepted == wakeOnly, "the wake-up line is not cut off");
	advance(3.0f);
	Check(accepted == wakeThenPhone, "the phone line follows the wake-up line");
	advance(10.0f);
	Check(accepted == wakeThenPhone, "the queued line plays once");
	Check(!director.Trigger("intro.awake_new"), "one wake-up voice per run");

	for (const auto& cancel : {+[](game::hiriti::HiritiDirector& d) { d.CancelQueuedDialogue(); },
		+[](game::hiriti::HiritiDirector& d) { d.ResetHorror(); },
		+[](game::hiriti::HiritiDirector& d) { d.AbortHorror(); },
		+[](game::hiriti::HiritiDirector& d) { d.ResetBehaviour(); }})
	{
		restart();
		director.Trigger("intro.awake_new");
		director.TriggerAfterCurrent("intro.phone");
		cancel(director);
		advance(10.0f);
		Check(accepted == wakeOnly, "a cancelled or reset run drops the queued line");
	}

	restart();
	director.Trigger("intro.awake_new");
	director.TriggerAfterCurrent("intro.phone");
	director.RequestHorrorSequence();
	director.Trigger("terror.sequence_41", true);
	advance(20.0f);
	director.AbortHorror();
	advance(20.0f);
	for (const auto& id : accepted) Check(id != "intro.phone", "the cinematic drops the queued line");

	CheckEffectsAndGain();

	if (failures == 0) std::cout << "HirityDialogueTests OK\n";
	return failures == 0 ? 0 : 1;
}
