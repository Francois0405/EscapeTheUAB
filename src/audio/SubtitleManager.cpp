#include "src/audio/SubtitleManager.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <cmath>

namespace subtitles
{
	namespace
	{
		// En Windows las rutas enumeradas del disco llegan con '\'.
		std::string Normalize(std::string path)
		{
			std::replace(path.begin(), path.end(), '\\', '/');
			if (path.rfind("./", 0) == 0) path.erase(0, 2);
			return path;
		}
	}

	bool Manager::LoadJson(const std::string& json, std::string& error)
	{
		try
		{
			const nlohmann::json raiz = nlohmann::json::parse(json);
			std::unordered_map<std::string, Line> nuevas;
			for (const auto& e : raiz.at("lines"))
			{
				Line l;
				l.audio = Normalize(e.at("audio").get<std::string>());
				l.text = e.at("text").get<std::string>();
				l.id = e.value("id", l.audio);
				l.speaker = e.value("speaker", std::string());
				l.language = e.value("language", std::string("es"));
				l.priority = e.value("priority", 0);
				l.caption = e.value("category", std::string("dialogue")) == "caption";
				l.verified = e.value("verified", false);
				l.event = e.value("event", std::string());
				l.expression = e.value("expression", std::string("normal"));
				l.cooldown = e.value("cooldown_seconds", 0.0f);
				l.silentDuration = e.value("subtitle_duration_seconds", 4.0f);
				l.once = e.value("once", false);
				if (!std::isfinite(l.cooldown) || l.cooldown < 0 || !std::isfinite(l.silentDuration) || l.silentDuration <= 0)
				{ error = "duracion o cooldown no valido en " + l.id; return false; }
				if (e.contains("segments"))
					for (const auto& s : e.at("segments"))
					{
						Segment segmento{ s.at("start").get<float>(), s.at("end").get<float>(), s.at("text").get<std::string>() };
						if (!(segmento.end > segmento.start) || segmento.start < 0.0f)
						{
							error = "segmento no valido en " + l.audio;
							return false;
						}
						l.segments.push_back(std::move(segmento));
					}
				const std::string clave = l.audio;
				if (!nuevas.emplace(clave, std::move(l)).second)
				{
					error = "audio repetido: " + clave;
					return false;
				}
			}
			lines = std::move(nuevas);
			active.clear();
			ResetDialogue();
			return true;
		}
		catch (const nlohmann::json::exception& e)
		{
			error = e.what();
			return false;
		}
	}

	bool Manager::LoadFile(const std::string& path, std::string& error)
	{
		std::ifstream archivo(path, std::ios::binary);
		if (!archivo)
		{
			error = "no se puede abrir " + path;
			return false;
		}
		return LoadJson(std::string((std::istreambuf_iterator<char>(archivo)), std::istreambuf_iterator<char>()), error);
	}

	void Manager::OnPlay(const std::string& audioPath, unsigned int playback)
	{
		const std::string clave = Normalize(audioPath);
		if (playback == 0 || lines.find(clave) == lines.end()) return;
		active.push_back({ clave, playback });
	}

	std::vector<Line> Manager::DialogueLines() const
	{
		std::vector<Line> result;
		for (const auto& entry : lines) result.push_back(entry.second);
		std::sort(result.begin(), result.end(), [](const Line& a, const Line& b) { return a.id < b.id; });
		return result;
	}
	std::string Manager::IdForAudio(const std::string& path) const
	{
		const auto found = lines.find(Normalize(path));
		return found == lines.end() ? std::string() : found->second.id;
	}

	void Manager::Advance(float delta)
	{
		if (!std::isfinite(delta) || delta <= 0) return;
		elapsed += delta;
		for (auto& a : active) if (!a.playback) a.remaining -= delta;
	}

	void Manager::ResetDialogue(const std::function<void(unsigned int)>& stop)
	{
		const unsigned int previous = dialoguePlayback;
		if (previous && stop) stop(previous);
		elapsed = 0; lastPlayed.clear(); playedOnce.clear(); lastId.clear(); dialoguePlayback = 0; dialoguePriority = 0;
		active.erase(std::remove_if(active.begin(), active.end(), [previous](const Active& a)
			{ return !a.playback || (previous && a.playback == previous); }), active.end());
	}

	bool Manager::Trigger(const std::string& id, const std::function<unsigned int(const std::string&)>& play,
		const std::function<bool(unsigned int)>& isPlaying, const std::function<void(unsigned int)>& stop, bool force,
		const std::function<bool(const std::string&)>& recordingExists)
	{
		const Line* line = nullptr;
		for (const auto& entry : lines) if (entry.second.id == id) { line = &entry.second; break; }
		if (!line) return false;
		const auto last = lastPlayed.find(id);
		if (!force && ((line->once && playedOnce.count(id)) || id == lastId ||
			(last != lastPlayed.end() && elapsed - last->second < line->cooldown))) return false;
		const bool busy = (dialoguePlayback && isPlaying(dialoguePlayback)) ||
			std::any_of(active.begin(), active.end(), [](const Active& a) { return !a.playback && a.remaining > 0; });
		if (!force && busy && line->priority <= dialoguePriority) return false;
		if (dialoguePlayback && isPlaying(dialoguePlayback)) stop(dialoguePlayback);
		active.erase(std::remove_if(active.begin(), active.end(), [](const Active& a) { return !a.playback; }), active.end());
		const bool missing = recordingExists && !recordingExists(line->audio);
		dialoguePlayback = missing ? 0u : play(line->audio);
		if (!dialoguePlayback) active.push_back({line->audio, 0, line->silentDuration, missing});
		dialoguePriority = line->priority;
		lastPlayed[id] = elapsed; playedOnce.insert(id); lastId = id;
		return true;
	}

	bool Manager::Current(const std::function<bool(unsigned int)>& isPlaying,
		const std::function<float(unsigned int)>& cursorSeconds, Filter filter, Visible& out)
	{
		active.erase(std::remove_if(active.begin(), active.end(),
			[&](const Active& a) { return a.playback ? !isPlaying(a.playback) : a.remaining <= 0; }), active.end());
		const Line* mejor = nullptr;
		const std::string* texto = nullptr;
		bool pending = false;
		for (const Active& a : active)
		{
			const auto it = lines.find(a.key);
			if (it == lines.end()) continue;
			const Line& linea = it->second;
			if ((linea.caption && !filter.captions) || (!linea.verified && !filter.unverified && !a.recordingPending)) continue;
			if (mejor && linea.priority < mejor->priority) continue;
			const std::string* candidato = &linea.text;
			if (a.playback && !linea.segments.empty())
			{
				candidato = nullptr;
				const float t = cursorSeconds(a.playback);
				for (const Segment& s : linea.segments)
					if (t >= s.start && t < s.end) { candidato = &s.text; break; }
			}
			if (!candidato || candidato->empty()) continue;
			mejor = &linea;
			texto = candidato;
			pending = a.recordingPending;
		}
		if (!mejor) return false;
		out = { mejor->speaker, *texto, mejor->verified, pending };
		return true;
	}
}
