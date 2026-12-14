// Identificacion de reproducciones, cursor, parada y fin de AudioManager con un motor sin
// dispositivo: el tiempo avanza a mano y no suena nada.
#include "src/audio/AudioManager.h"
#include "src/audio/CeilingLampMix.h"
#include "src/audio/HirityDucking.h"
#include "src/audio/EnvironmentAudio.h"
#include "src/audio/SubtitleManager.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace
{
	int failures = 0;

	void Check(bool condition, const char* what)
	{
		if (condition) return;
		std::cerr << "FAIL: " << what << '\n';
		++failures;
	}
}

int main()
{
	float duck = 1.0f;
	for (int i = 0; i < 4; ++i) duck = audio::hirity_mix::Approach(duck, true, 0.05f);
	Check(duck < 0.50f && duck > audio::hirity_mix::DialogueDuckGain,
		"Hirity dialogue smoothly ducks ambience by about 7.5 dB over the attack interval");
	for (int i = 0; i < 6; ++i) duck = audio::hirity_mix::Approach(duck, false, 0.1f);
	Check(duck > audio::hirity_mix::DialogueDuckGain && duck < 1.0f,
		"ambient duck recovers softly after dialogue instead of jumping");
	const std::string audio = ENTORNVGI_SOURCE_ASSETS_DIR "/audio/hirity/";
	AudioManager manager;
	Check(std::abs(manager.masterVolume() - 0.5f) < 0.0001f, "initial game master volume is 50 percent");
	Check(manager.playOneShot(audio + "ambient/cough.ogg") == 0, "without engine there is no playback");
	if (!manager.init(true, ENTORNVGI_SOURCE_ASSETS_DIR "/audio"))
	{
		std::cerr << "FAIL: engine without device\n";
		return 1;
	}

	std::vector<unsigned int> avisos;
	manager.setPlaybackListener([&](const std::string&, unsigned int id, float) { avisos.push_back(id); });
	Check(manager.playOneShot(audio + "no_existe.ogg") == 0, "missing file returns 0");
	Check(manager.playOneShot(audio + "ambient/cough.ogg", -1.0f) == 0, "invalid volume returns 0");
	Check(manager.playOneShot(audio + "ambient/cough.ogg", 1.0f, 0.0f) == 0, "invalid pitch returns 0");
	Check(avisos.empty(), "failed playbacks are not announced");

	const unsigned int tos = manager.playOneShot(audio + "ambient/cough.ogg");     // 2.4 s
	const unsigned int pasos = manager.playOneShot(audio + "ambient/pasosfuertes.ogg");   // 6.2 s
	Check(tos != 0 && pasos != 0 && tos != pasos, "each playback has its own id");
	Check(avisos.size() == 2 && avisos[0] == tos && avisos[1] == pasos, "listener receives each start");
	Check(manager.isPlaying(tos) && manager.isPlaying(pasos), "simultaneous playbacks");

	manager.advanceWithoutDevice(48000);   // 1 s
	Check(std::abs(manager.playbackCursorSeconds(tos) - 1.0f) < 0.1f, "cursor follows real playback");

	manager.advanceWithoutDevice(2 * 48000);   // 3 s: la tos ha terminado
	Check(!manager.isPlaying(tos) && manager.isPlaying(pasos), "finished sound stops reporting");

	manager.stopOneShot(pasos);
	Check(!manager.isPlaying(pasos), "interrupted sound stops reporting");

	manager.playOneShot(audio + "ambient/cough.ogg");   // libera las reproducciones terminadas
	Check(!manager.isPlaying(tos) && manager.playbackCursorSeconds(tos) == 0.0f, "released ids stay safe");
	Check(!manager.isPlaying(12345), "unknown id");
	const unsigned int pitched = manager.playOneShot(audio + "ambient/cough.ogg", 1.0f, 1.03f);
	Check(pitched != 0 && manager.isPlaying(pitched), "one-shot accepts a pitch-adjusted playback");
	manager.advanceWithoutDevice(48000);
	Check(manager.playbackCursorSeconds(pitched) > 1.02f &&
		manager.playbackCursorSeconds(pitched) < 1.05f, "pitch adjustment changes playback rate");
	manager.stopOneShot(pitched);

	// Real decoder and scheduler together: a real OGG uses its cursor; a missing
	// recording still has a timed subtitle without attempting playback.
	subtitles::Manager subtitles;
	std::string error;
	const std::string catalog = "{\"lines\":[{\"id\":\"recorded\",\"audio\":\"" + audio +
		"ambient/cough.ogg\",\"text\":\"Hola\",\"priority\":10,\"verified\":false,"
		"\"face_sequence\":{\"stages\":[{\"at\":0,\"variants\":[10,12],\"interval\":0.7}]}},"
		"{\"id\":\"missing\",\"audio\":\"absent.ogg\",\"text\":\"Sin grabar\",\"priority\":20,"
		"\"subtitle_duration_seconds\":3,\"face_sequence\":{\"stages\":[{\"at\":0,\"variants\":[10,12],\"interval\":0.7}]}}]}";
	Check(subtitles.LoadJson(catalog, error), "test dialogue catalogue loads");
	// The real Hiro entries must parse through the runtime loader and resolve to
	// shipped Ogg files. This does not claim that anyone has listened to them.
	subtitles::Manager hiroCatalog;
	error.clear();
	Check(hiroCatalog.LoadFile(ENTORNVGI_SOURCE_ASSETS_DIR "/subtitles/hirity.json", error),
		"real Hirity subtitle catalogue loads");
	const auto realLines = hiroCatalog.DialogueLines();
	std::set<std::string> runtimeAudioPaths;
	for (const auto& line : realLines)
	{
		Check(runtimeAudioPaths.insert(line.audio).second, "one catalogue line per runtime voice file");
		Check(line.audio.find("AudiosNuevosHirity") == std::string::npos, "original WAV archive is not used at runtime");
		Check(line.audio.find("heehee.ogg") == std::string::npos &&
			line.audio.find("rickroll.ogg") == std::string::npos, "retired appearance voices are not catalogued");
	}
	for (const auto& expected : std::vector<std::pair<std::string, std::string>>{
		{"story.hello", "story/hello_51.ogg"},
		{"story.grab_me", "story/grab_me_keyboard_52.ogg"},
		{"story.well_done", "story/well_done_53.ogg"},
		{"search.where", "search/where_54.ogg"},
		{"search.come", "search/come_55.ogg"},
		{"damage.short", "interaction/damage_short_56.ogg"},
		{"appear.voice", "appear/anotop_50.ogg"},
		{"tutorial.complete", "intro/lets_go.ogg"},
		{"progress.puzzle_complete", "progress/success_36.ogg"}})
	{
		const auto found = std::find_if(realLines.begin(), realLines.end(),
			[&](const subtitles::Line& line) { return line.id == expected.first; });
		Check(found != realLines.end(), "replacement keeps the established dialogue ID");
		if (found == realLines.end()) continue;
		Check(found->audio.find(expected.second) != std::string::npos && !found->verified,
			"new Hiro recording replaces the old voice without inherited human verification");
	}
	// Only transcriptions a person confirmed by listening may be verified among the newer takes.
	const std::set<std::string> humanVerified{"ambient.terror_heard", "terror.sequence_41", "hiro.reaction.45"};
	for (const auto& line : realLines)
	{
		if (line.id.rfind("hiro.", 0) != 0) continue;
		Check(line.verified == (humanVerified.count(line.id) != 0), "new Hiro line is verified only after listening");
		std::ifstream ogg(std::string(ENTORNVGI_SOURCE_ASSETS_DIR "/../") + line.audio, std::ios::binary);
		char magic[4]{};
		ogg.read(magic, 4);
		Check(ogg.gcount() == 4 && std::string(magic, 4) == "OggS",
			"new Hiro ambient line resolves to an Ogg container");
	}
	for (const char* id : {"intro.awake_new", "intro.phone", "intro.phone_reminder2",
		"intro.phone_reminder3", "intro.flashlight_generic", "interaction.grab",
		"interaction.throw", "search.lost", "search.follow", "terror.sequence_41",
		"terror.sequence_42", "terror.sequence_43"})
	{
		const auto found = std::find_if(realLines.begin(), realLines.end(),
			[id](const subtitles::Line& line) { return line.id == id; });
		Check(found != realLines.end(), "Hiro dialogue ID is present");
		if (found == realLines.end()) continue;
		Check(found->verified == (humanVerified.count(found->id) != 0) && !found->text.empty(),
			"Hiro subtitle is verified only after listening and stays readable");
		std::ifstream ogg(std::string(ENTORNVGI_SOURCE_ASSETS_DIR "/../") + found->audio, std::ios::binary);
		char magic[4]{};
		ogg.read(magic, 4);
		Check(ogg.gcount() == 4 && std::string(magic, 4) == "OggS", "Hiro dialogue points to an Ogg file");
	}
	manager.setPlaybackListener([&](const std::string& path, unsigned int id, float) { subtitles.OnPlay(path, id); });
	const auto playing = [&](unsigned int id) { return manager.isPlaying(id); };
	const auto cursor = [&](unsigned int id) { return manager.playbackCursorSeconds(id); };
	const auto play = [&](const std::string& path) { return manager.playOneShot(path); };
	const auto stop = [&](unsigned int id) { manager.stopOneShot(id); };
	const auto exists = [&](const std::string& path) { return path != "absent.ogg"; };
	Check(subtitles.Trigger("recorded", play, playing, stop, false, exists), "recorded dialogue starts");
	Check(subtitles.DialogueInProgress(playing), "dialogue reports active while its recording plays");
	manager.advanceWithoutDevice(48000);
	int face = -1;
	Check(subtitles.DialogueFace(playing, cursor, face) && face == 12, "real OGG cursor advances expression");
	manager.advanceWithoutDevice(2 * 48000);
	Check(!subtitles.DialogueInProgress(playing), "dialogue reports finished when its recording ends");
	Check(subtitles.Trigger("missing", play, playing, stop, false, exists), "missing dialogue interrupts recording");
	Check(subtitles.DialogueInProgress(playing), "missing recording still waits for its subtitle duration");
	subtitles::Visible visible;
	Check(subtitles.Current(playing, cursor, {true, false}, visible) && visible.recordingPending && visible.text == "Sin grabar",
		"unrecorded dialogue remains visible without unverified transcripts");
	subtitles.Advance(3.1f);
	Check(!subtitles.DialogueInProgress(playing), "missing recording sequence can continue after its subtitle duration");


	// Real WAV decoder and world-events routing with the same no-device mixer.
	audio::EnvironmentAudio environment;
	glb::AnimatedScene doors;
	doors.objetos.emplace_back();
	doors.objetos.back().id = "test_door";
	const auto step = [&](float x, bool active, fps::StepState state = fps::StepState::Walking, bool grounded = true) {
		environment.Update(manager, doors, 0.05f, active, grounded, state, {x,0,0});
	};
	const auto walkingSound = [&] {
		return manager.isSoundPlaying("paso_0") || manager.isSoundPlaying("paso_1") || manager.isSoundPlaying("paso_2");
	};
	step(0, false);
	Check(!manager.isSoundPlaying("wind") && !walkingSound(), "no ambience in menu");
	step(0, true);
	Check(manager.isSoundPlaying("wind"), "wind starts once when playing");
	manager.advanceWithoutDevice(48000 * 12);
	Check(manager.isSoundPlaying("wind"), "wind loops beyond WAV duration");
	for (int i=0;i<20;++i) step(0,true);
	Check(!walkingSound(), "standing still or blocked by wall never plays steps");
	for (int i=1;i<=7;++i) step(i*0.15f,true);
	Check(walkingSound(), "grounded walking plays footsteps from actual distance");
	manager.advanceWithoutDevice(48000);
	Check(!walkingSound(), "step finishes");
	step(10.0f,true);
	Check(!walkingSound(), "teleport never produces footsteps");
	for (int i=1;i<=10;++i) step(10.0f+i*0.12f,true,fps::StepState::Walking,false);
	Check(!walkingSound(), "airborne player does not produce footsteps");
	doors.objetos.back().estado = glb::DoorState::Opening;
	step(11.2f,true,fps::StepState::Idle);
	Check(manager.isSoundPlaying("door_open_0"), "accepted opening starts spatial door sound");
	step(11.2f,true,fps::StepState::Idle);
	Check(!manager.isSoundPlaying("door_open_1"), "opening does not retrigger each frame");
	doors.objetos.back().estado = glb::DoorState::Closing;
	step(11.2f,true,fps::StepState::Idle);
	Check(manager.isSoundPlaying("door_close_0"), "reversal plays closing sound");
	step(11.2f,false);
	Check(!manager.isSoundPlaying("wind") && !manager.isSoundPlaying("door_open_0") &&
		!manager.isSoundPlaying("door_close_0"), "pause stops local ambience and door cues");
	step(11.2f,true,fps::StepState::Idle);
	Check(manager.isSoundPlaying("wind") && !manager.isSoundPlaying("door_close_0"), "resume does not replay a stale door event");
	environment.Suspend(manager);
	Check(!manager.isSoundPlaying("wind"), "XR session suspension stops ambience");
	step(11.2f, true, fps::StepState::Idle);
	const std::string effects = ENTORNVGI_SOURCE_ASSETS_DIR "/audio/sfx/";
	const auto denied = manager.playOneShot(effects + "door_locked.wav");
	Check(manager.isPlaying(denied), "the denial cue decodes and plays");
	manager.advanceWithoutDevice(48000 / 4);
	Check(!manager.isPlaying(denied), "the denial cue is short");
	const auto unlock = manager.playOneShot(effects + "door_unlock.wav");
	doors.objetos.back().estado = glb::DoorState::Opening;
	environment.Update(manager, doors, 0.05f, true, true, fps::StepState::Idle,
		{11.2f, 0.0f, 0.0f}, "test_door", unlock);
	manager.advanceWithoutDevice(48000 / 10);
	Check(manager.isPlaying(unlock) && !manager.isSoundPlaying("door_open_0"), "the unlock plays before the opening cue");
	manager.advanceWithoutDevice(48000 / 10);
	Check(!manager.isPlaying(unlock) && manager.isSoundPlaying("door_open_0"), "the opening plays when the unlock cue ends");
	environment.Suspend(manager);


    // Lamp mixer regression: one actual looping voice, even for coincident fixtures.
    {
        const std::vector<CeilingLampSource> lamps{{"left", {-0.6f, 0.0f, 1.5f}},
            {"right", {0.6f, 0.0f, 1.5f}}};
        const glm::vec3 midpoint(0.0f);
        const auto both = audio::lamp::ComputeTarget(lamps, midpoint);
        const auto single = audio::lamp::ComputeTarget(std::vector<CeilingLampSource>{lamps[0]}, midpoint);
        Check(std::abs(audio::lamp::kMaxGain - 0.260f * std::pow(10.0f, -15.0f / 20.0f)) < 2e-4f,
            "lamp loop starts 15 dB below its previous dedicated ceiling");
        Check(std::abs(both.gain - single.gain) < 1e-6f && std::abs(both.x) < 1e-6f,
            "overlapping lamps do not add gain; their spatial position is blended");
        const auto edge = audio::lamp::ComputeTarget(std::vector<CeilingLampSource>{lamps[0]},
            glm::vec3(lamps[0].position.x + audio::lamp::kRange - 0.001f, 0.0f, 0.0f));
        Check(edge.gain < 1e-5f, "proximity gain approaches zero at boundary");
        Check(audio::lamp::ComputeTarget(lamps, glm::vec3(10.0f, 0.0f, 0.0f)).gain == 0.0f,
            "outside lamp field is silent");
        float g30 = 0.0f, g60 = 0.0f;
        for (int i = 0; i < 30; ++i) g30 = audio::lamp::ApproachGain(g30, both.gain, 1.0f/30.0f);
        for (int i = 0; i < 60; ++i) g60 = audio::lamp::ApproachGain(g60, both.gain, 1.0f/60.0f);
        Check(std::abs(g30-g60) < 1e-5f && g60 > 0.0f && g60 <= both.gain,
            "lamp gain smoothing is frame-rate independent");
        const auto previousMix = manager.editorSettings();
        manager.setMix(previousMix.effects, 1.0f, previousMix.musicGain);
        manager.setEnvironmentActive(true);
        Check(manager.hasSound("ceiling_lamp_hum_0") && !manager.hasSound("ceiling_lamp_hum_1") &&
            !manager.hasSound("ceiling_lamp_hum_2") && !manager.hasSound("ceiling_lamp_hum_3"),
            "exactly one lamp waveform loaded");
        manager.updateLampHum(lamps, glm::vec3(10.0f, 0.0f, 0.0f), 0.1f, true);
        Check(!manager.isSoundPlaying("ceiling_lamp_hum_0"), "no lamp playback outside zone");
        for (int i = 0; i < 12; ++i) {
            manager.updateLampHum(lamps, midpoint, 0.1f, true);
            manager.advanceWithoutDevice(4800);
        }
        Check(manager.isSoundPlaying("ceiling_lamp_hum_0"), "overlap plays one loop");
        manager.updateLampHum(lamps, glm::vec3(0.6f, 0.0f, 0.0f), 0.1f, true);
        Check(manager.isSoundPlaying("ceiling_lamp_hum_0"), "lamp handoff keeps the active loop");
        manager.updateLampHum(lamps, glm::vec3(10.0f, 0.0f, 0.0f), 0.1f, true);
        Check(manager.isSoundPlaying("ceiling_lamp_hum_0"), "leaving lamp field starts a release, not a cut");
        for (int i = 0; i < 40; ++i) {
            manager.updateLampHum(lamps, glm::vec3(10.0f, 0.0f, 0.0f), 0.1f, true);
            manager.advanceWithoutDevice(4800);
        }
        Check(!manager.isSoundPlaying("ceiling_lamp_hum_0"), "lamp voice stops after its release");
        manager.updateLampHum(lamps, midpoint, 0.1f, true);
        manager.setEnvironmentActive(false);
        Check(!manager.isSoundPlaying("ceiling_lamp_hum_0"), "pause immediately suspends lamp audio");
        manager.setMix(previousMix.effects, previousMix.ambience, previousMix.musicGain);
    }

    // SERVER ambience regression: same single voice throughout the room and door transitions.
    {
        using namespace audio::server;
        const Room room{.85f,7.67f,-6.85f,-3.85f,5.2f,-3.75f,-3.05f,-.15f,true};
        Check(std::abs(Target(room,3,-6.2f,-1.5f,false)-.105f)<1e-6f,"hum next to the racks is -12 dB from the old 0.42");
        float previousGain=0;
        for (const float y : {-3.9f,-4.5f,-5.2f,-6.2f}) {
            const float gain=Target(room,5.2f,y,-1.5f,true);
            Check(gain>previousGain,"hum grows from the door towards the racks"); previousGain=gain;
        }
        Check(std::abs(Target(room,5.2f,-3.84f,-1.5f,true)-Target(room,5.2f,-3.86f,-1.5f,true))<.002f,
            "no level step at the open doorway");
        Check(Target(room,5.2f,0,-1.5f,true)<Target(room,5.2f,-2,-1.5f,true),"hum grows while approaching from outside");
        const float closed=Target(room,5.2f,-3,-1.5f,false), opened=Target(room,5.2f,-3,-1.5f,true);
        Check(closed>0 && opened>closed && opened<RoomGain,"door transmission varies");
        Check(Target(room,3,-7.2f,-1.5f,true)==0 && Target(room,0,-5,-1.5f,true)==0,
            "no audio through adjacent walls");
        Check(Target(room,5.2f,1,-1.5f,true)==0,"far listener silent");
        float a=0,b=0; for(int i=0;i<30;++i) a=Approach(a,.42f,1.f/30);
        for(int i=0;i<60;++i) b=Approach(b,.42f,1.f/60);
        Check(std::abs(a-b)<1e-5f,"server gain is frame-rate independent");
        const auto previous=manager.editorSettings();
        manager.setMix(previous.effects,1.0f,previous.musicGain);
        manager.setEnvironmentActive(true);
        const glm::vec3 source(4,-6.2f,-1.95f);
        Check(manager.hasSound("server_room_fans"),"server loop asset loaded");
        manager.updateServerHum(source,.42f,.1f,true);
        manager.advanceWithoutDevice(4800);
        Check(manager.isSoundPlaying("server_room_fans"),"one server loop starts");
        manager.updateServerHum(source,closed,.1f,true);
        manager.updateServerHum(source,opened,.1f,true);
        Check(manager.isSoundPlaying("server_room_fans"),"door does not restart loop");
        for(int i=0;i<50;++i) { manager.updateServerHum(source,0,.1f,true); manager.advanceWithoutDevice(4800); }
        Check(!manager.isSoundPlaying("server_room_fans"),"outside zone fades to silence");
        manager.updateServerHum(source,.42f,.1f,true);
        manager.setEnvironmentActive(false);
        Check(!manager.isSoundPlaying("server_room_fans"),"pause stops server audio");
        manager.setMix(previous.effects,previous.ambience,previous.musicGain);
    }

    // Editor: inspect a real clip, apply new music without a sound device, and
    // reject a broken replacement without losing the previous valid assignment.
    std::vector<float> peaks;
    float seconds = 0.0f;
    Check(AudioManager::readWaveform(audio + "ambient/cough.ogg", peaks, seconds) &&
        peaks.size() == 512 && seconds > 0.0f, "editor waveform decodes OGG");
    auto settings = manager.editorSettings();
    // This block covers the single-loop mix; the project mix now ships the three music sections.
    settings.musicStart.clear(); settings.musicMiddle.clear(); settings.musicEnd.clear();
    settings.music = "hirity/ambient/cough.ogg";
    settings.musicGain = 0.25f;
    Check(manager.configureAudio(ENTORNVGI_SOURCE_ASSETS_DIR "/audio", settings), "editor music assignment");
    manager.setEnvironmentActive(true);
    Check(manager.isSoundPlaying("editor_music"), "assigned music loops during play");
    manager.advanceWithoutDevice(48000 * 4);
    Check(manager.isSoundPlaying("editor_music"), "music plays beyond original duration");
    auto invalid = settings; invalid.music = "not-a-file.wav";
    Check(!manager.configureAudio(ENTORNVGI_SOURCE_ASSETS_DIR "/audio", invalid) &&
        manager.editorSettings().music == settings.music && manager.isSoundPlaying("editor_music"),
        "failed import preserves valid audio");
    manager.setEnvironmentActive(false);
    Check(!manager.isSoundPlaying("editor_music"), "pause stops music");

    settings.music.clear();
    settings.musicStart = "hirity/ambient/cough.ogg";
    settings.musicMiddle = "hirity/ambient/pasosfuertes.ogg";
    settings.musicEnd = "hirity/ambient/cough.ogg";
    Check(manager.configureAudio(ENTORNVGI_SOURCE_ASSETS_DIR "/audio", settings), "segmented music assignment");
    manager.resetMusicCursor();
    Check(!manager.isSoundPlaying("editor_music_start"), "a rewind stays silent while the game is paused");
    manager.setEnvironmentActive(true);
    Check(manager.isSoundPlaying("editor_music_start") && !manager.isSoundPlaying("editor_music_middle"),
        "music begins with its one-shot start section");
    manager.setEnvironmentActive(false);
    manager.advanceWithoutDevice(48000 * 3);
    manager.updateMusic();
    Check(!manager.isSoundPlaying("editor_music_start") && !manager.isSoundPlaying("editor_music_middle"),
        "a paused opening section does not advance");
    manager.setEnvironmentActive(true);
    Check(manager.isSoundPlaying("editor_music_start"), "resuming continues the opening section");
    manager.advanceWithoutDevice(48000 * 3);
    manager.updateMusic();
    Check(!manager.isSoundPlaying("editor_music_start") && manager.isSoundPlaying("editor_music_middle"),
        "music enters its looping middle section when the start ends");
    manager.advanceWithoutDevice(48000 * 7);
    manager.updateMusic();
    Check(manager.isSoundPlaying("editor_music_middle"), "middle section continues looping");
    manager.finishMusic();
    Check(!manager.isSoundPlaying("editor_music_middle") && manager.isSoundPlaying("editor_music_end"),
        "game result switches from the loop to the ending section");
    manager.setEnvironmentActive(false);
    Check(manager.isSoundPlaying("editor_music_end"), "the ending survives the result screen pausing the world");
    manager.advanceWithoutDevice(48000 * 3);
    manager.updateMusic();
    Check(!manager.isSoundPlaying("editor_music_end"), "ending section plays once");
    manager.setEnvironmentActive(true);
    Check(!manager.isSoundPlaying("editor_music_start") && !manager.isSoundPlaying("editor_music_middle"),
        "a finished run does not restart the music by itself");
    manager.resetMusicCursor();
    Check(manager.isSoundPlaying("editor_music_start"), "a new run restarts from the opening section");
    manager.shutdown();
	if (failures == 0) std::cout << "AudioPlaybackTests OK\n";
	return failures == 0 ? 0 : 1;
}
