// Identificacion de reproducciones, cursor, parada y fin de AudioManager con un motor sin
// dispositivo: el tiempo avanza a mano y no suena nada.
#include "src/audio/AudioManager.h"
#include "src/audio/SubtitleManager.h"

#include <cmath>
#include <iostream>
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
	const std::string audio = ENTORNVGI_SOURCE_ASSETS_DIR "/audio/hirity/";
	AudioManager manager;
	Check(manager.playOneShot(audio + "ambient/cough.ogg") == 0, "without engine there is no playback");
	if (!manager.init(true))
	{
		std::cerr << "FAIL: engine without device\n";
		return 1;
	}

	std::vector<unsigned int> avisos;
	manager.setPlaybackListener([&](const std::string&, unsigned int id, float) { avisos.push_back(id); });
	Check(manager.playOneShot(audio + "no_existe.ogg") == 0, "missing file returns 0");
	Check(manager.playOneShot(audio + "ambient/cough.ogg", -1.0f) == 0, "invalid volume returns 0");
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
	manager.setPlaybackListener([&](const std::string& path, unsigned int id, float) { subtitles.OnPlay(path, id); });
	const auto playing = [&](unsigned int id) { return manager.isPlaying(id); };
	const auto cursor = [&](unsigned int id) { return manager.playbackCursorSeconds(id); };
	const auto play = [&](const std::string& path) { return manager.playOneShot(path); };
	const auto stop = [&](unsigned int id) { manager.stopOneShot(id); };
	const auto exists = [&](const std::string& path) { return path != "absent.ogg"; };
	Check(subtitles.Trigger("recorded", play, playing, stop, false, exists), "recorded dialogue starts");
	manager.advanceWithoutDevice(48000);
	int face = -1;
	Check(subtitles.DialogueFace(playing, cursor, face) && face == 12, "real OGG cursor advances expression");
	Check(subtitles.Trigger("missing", play, playing, stop, false, exists), "missing dialogue interrupts recording");
	subtitles::Visible visible;
	Check(subtitles.Current(playing, cursor, {true, false}, visible) && visible.recordingPending && visible.text == "Sin grabar",
		"unrecorded dialogue remains visible without unverified transcripts");

	manager.shutdown();
	if (failures == 0) std::cout << "AudioPlaybackTests OK\n";
	return failures == 0 ? 0 : 1;
}
