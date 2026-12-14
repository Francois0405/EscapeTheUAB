#pragma once

// Subtitulos ligados a las reproducciones reales de AudioManager. Logica pura: sin ImGui,
// miniaudio ni OpenGL; quien dibuja le pregunta que linea sigue sonando y por donde va.
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <unordered_set>

namespace subtitles
{
	struct FaceStage
	{
		float at = 0.0f;
		float interval = 0.6f;
		std::vector<int> variants;
	};
	struct Segment
	{
		float start = 0.0f;   // segundos del propio audio
		float end = 0.0f;
		std::string text;
	};

	struct Line
	{
		std::string id;
		std::string speaker;   // vacio si no se puede atribuir
		std::string audio;     // ruta relativa "assets/audio/..."
		std::string text;
		std::string language;
		std::vector<Segment> segments;   // opcional; si hay, sustituye a text
		int priority = 0;
		bool caption = false;    // descripcion de un sonido no verbal
		bool verified = false;   // false hasta que una persona la compare con el audio
		std::string event;
		std::string expression;
		float cooldown = 0.0f;
		float silentDuration = 4.0f;
		bool once = false;
		std::vector<FaceStage> faceStages;
		int faceFinal = 10;
		float faceReturnDelay = 0.0f;
		float gain = 1.0f;       // volumen respecto a una voz normal (clave "gain", ajustable)
	};

	struct Visible
	{
		std::string speaker;
		std::string text;
		bool verified = false;
		bool recordingPending = false;
	};

	struct Filter
	{
		bool captions = true;
		bool unverified = true;
	};

	class Manager
	{
	public:
		// Sustituye el catalogo. Si el JSON no es valido devuelve false y no cambia nada.
		bool LoadJson(const std::string& json, std::string& error);
		bool LoadFile(const std::string& path, std::string& error);

		// Aviso de que playback (id distinto de 0) ha empezado a reproducir ese archivo.
		void OnPlay(const std::string& audioPath, unsigned int playback);
		// Dispara una entrada del catalogo. La reproduccion fallida se presenta sin audio.
		bool Trigger(const std::string& id, const std::function<unsigned int(const std::string&)>& play,
			const std::function<bool(unsigned int)>& isPlaying,
			const std::function<void(unsigned int)>& stop, bool force = false,
			const std::function<bool(const std::string&)>& recordingExists = {});
		bool DialogueInProgress(const std::function<bool(unsigned int)>& isPlaying) const;
		void Advance(float delta);
		std::vector<Line> DialogueLines() const;
		std::string IdForAudio(const std::string& path) const;
		float GainForAudio(const std::string& path) const;
		bool DialogueFace(const std::function<bool(unsigned int)>& isPlaying,
			const std::function<float(unsigned int)>& cursorSeconds, int& face);
		void ResetDialogue(const std::function<void(unsigned int)>& stop = {});
		void ResetDialoguePrefix(const std::string& prefix);

		// Olvida lo que ya no suena y devuelve la linea de mayor prioridad (a igualdad, la mas
		// reciente) que tenga texto en la posicion actual de su audio.
		bool Current(const std::function<bool(unsigned int)>& isPlaying,
			const std::function<float(unsigned int)>& cursorSeconds, Filter filter, Visible& out);

		void Clear() { active.clear(); }
		std::size_t LineCount() const { return lines.size(); }

	private:
		struct Active { std::string key; unsigned int playback; float remaining = 0.0f; bool recordingPending = false; };
		std::unordered_map<std::string, Line> lines;   // por ruta de audio normalizada
		std::vector<Active> active;
		float elapsed = 0.0f;
		std::unordered_map<std::string, float> lastPlayed;
		std::unordered_set<std::string> playedOnce;
		std::string lastId;
		unsigned int dialoguePlayback = 0;
		int dialoguePriority = 0;
		std::string dialogueKey;
		float dialogueStarted = 0.0f;
		float dialogueEnded = -1.0f;
	};
}
