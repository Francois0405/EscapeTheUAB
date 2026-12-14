#pragma once

// Efectos ambientales de terror sin voz: tres golpes en una mesa y silbidos. Logica portable (escritorio y
// Quest): horario con cooldowns, eleccion de la mesa e identificadores que el anfitrion replica por el canal de
// dialogos ("fx.knock.<hash del id de la mesa>", "fx.whistle"). No pasan por la voz de Hirity: ni cara, ni
// subtitulos de dialogo, ni altavoz del DualShock 4.
#include "src/networking/replication/NetGameLogic.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace game::hiriti
{
	inline constexpr std::string_view kKnockPrefix = "fx.knock.";
	inline constexpr std::string_view kWhistleId = "fx.whistle";
	inline constexpr const char* kKnockAudio = "assets/audio/sfx/knock_table_58.ogg";
	inline constexpr const char* kWhistleAudio = "assets/audio/sfx/whistle_60.ogg";

	inline bool IsAmbientEffectId(std::string_view id) { return id.rfind("fx.", 0) == 0; }

	// Muebles con tablero; se reconocen por el modelo porque varios ids con "mesa" son lamparas o sillas.
	inline bool IsTable(const SceneObject& object)
	{
		static constexpr std::array<std::string_view, 6> models{"table.obj", "table_01.obj", "desk.obj",
			"counter_counter.obj", "sidetable.obj", "sidetabledrawers.obj"};
		const auto slash = object.modelo.find_last_of("/\\");
		const std::string_view file = std::string_view(object.modelo).substr(slash == std::string::npos ? 0 : slash + 1);
		return std::find(models.begin(), models.end(), file) != models.end();
	}

	inline std::string KnockId(const SceneObject& table)
	{
		return std::string(kKnockPrefix) + std::to_string(netgame::HashId(table.id));
	}

	// Punto de emision de los golpes: el tablero. Devuelve false si el id no designa una mesa de la escena.
	inline bool KnockPosition(std::string_view id, const std::vector<SceneObject>& objects, glm::vec3& out)
	{
		if (id.rfind(kKnockPrefix, 0) != 0) return false;
		const std::string_view digits = id.substr(kKnockPrefix.size());
		if (digits.empty() || digits.size() > 10 ||
			!std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) return false;
		const auto table = std::find_if(objects.begin(), objects.end(), [&](const SceneObject& object) {
			return IsTable(object) && KnockId(object) == id;
		});
		if (table == objects.end()) return false;
		out = table->position + glm::vec3(0.0f, 0.0f, 0.8f);
		return true;
	}

	// Una mesa de la misma planta a distancia media del oyente; si no la hay, la mas cercana. -1 si ninguna.
	template <class Random>
	int PickKnockTable(const std::vector<SceneObject>& objects, const glm::vec3& feet, Random& random)
	{
		std::vector<int> medium;
		int nearest = -1;
		float nearestDistance = 14.0f;
		for (std::size_t i = 0; i < objects.size(); ++i)
		{
			if (!IsTable(objects[i]) || std::abs(objects[i].position.z - feet.z) > 1.5f) continue;
			const float distance = glm::length(glm::vec2(objects[i].position) - glm::vec2(feet));
			if (distance >= 2.5f && distance <= 9.0f) medium.push_back(static_cast<int>(i));
			if (distance < nearestDistance) { nearestDistance = distance; nearest = static_cast<int>(i); }
		}
		if (medium.empty()) return nearest;
		return medium[std::uniform_int_distribution<std::size_t>(0, medium.size() - 1)(random)];
	}

	// Horario, solo para la autoridad. Los tiempos cuentan juego activo.
	class AmbientEffects
	{
	public:
		enum class Cue { None, Knock, Whistle };
		static constexpr float kSharedGap = 90.0f;        // entre canciones, risas y efectos
		static constexpr float kQuietBeforeEffect = 12.0f;
		static constexpr float kKnockCooldown = 420.0f;
		static constexpr float kWhistleCooldown = 300.0f;

		void Reset() { *this = AmbientEffects{}; }
		// Ha sonado una cancion, una risa o un efecto.
		void NoteFlourish() { m_sinceFlourish = 0.0f; }
		bool FlourishReady() const { return m_sinceFlourish >= kSharedGap; }

		// `running`: hay partida en curso (la separacion comun avanza tambien con los efectos apagados, o las
		// canciones se quedarian bloqueadas). `allowed`: los efectos pueden sonar. `quiet`: no hay ninguna frase
		// sonando ni en cola. `terror`: Hirity ya se ha revelado.
		Cue Update(bool running, bool allowed, bool quiet, bool terror, float delta)
		{
			if (!running || !std::isfinite(delta) || delta <= 0.0f) return Cue::None;
			m_sinceFlourish += delta;
			if (!allowed) { m_quiet = 0.0f; return Cue::None; }
			m_sinceKnock += delta;
			m_sinceWhistle += delta;
			m_quiet = quiet ? m_quiet + delta : 0.0f;
			if (m_quiet < kQuietBeforeEffect || !FlourishReady()) return Cue::None;
			const bool knock = terror && m_sinceKnock >= kKnockCooldown;
			const bool whistle = m_sinceWhistle >= kWhistleCooldown;
			if (!knock && !whistle) return Cue::None;
			// El que lleva mas tiempo sin sonar respecto a su cooldown.
			if (knock && (!whistle || m_sinceKnock - kKnockCooldown >= m_sinceWhistle - kWhistleCooldown))
				return Cue::Knock;
			return Cue::Whistle;
		}
		// El efecto ha sonado de verdad.
		void Played(Cue cue)
		{
			if (cue == Cue::Knock) m_sinceKnock = 0.0f;
			if (cue == Cue::Whistle) m_sinceWhistle = 0.0f;
			NoteFlourish();
			m_quiet = 0.0f;
		}

	private:
		float m_quiet = 0.0f;
		float m_sinceFlourish = 0.0f;
		// Primeras apariciones: golpes a los 2 min y silbidos a los 2 min y medio de juego tranquilo.
		float m_sinceKnock = kKnockCooldown - 120.0f;
		float m_sinceWhistle = kWhistleCooldown - 150.0f;
	};
}
