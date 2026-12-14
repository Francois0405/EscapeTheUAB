#pragma once

#include "src/gameplay/interaction/DesktopObjectives.h"
#include "VrWatch.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace vr::wrist
{
	enum class Anchor { Controller, Joint };
	// A real hand has a defined dorsal axis (+Y) and proximal direction (+Z).
	// Grip space is only an approximation, so retain the legible controller panel.
	// Mission reader of the RIGHT wrist: a head-facing plane that exists only while the player turns the
	// back of that wrist to the eyes, with wider exit limits to prevent chatter. No eye tracking.
	inline bool Panel(const space::RigPose& head, const space::RigPose& hand,
		bool tracked, Anchor anchor, bool wasVisible, glm::mat4& panel)
	{
		if (!tracked || !space::IsUsablePose(head.position, head.orientation) ||
			!space::IsUsablePose(hand.position, hand.orientation)) return false;
		const auto h = glm::normalize(head.orientation), g = glm::normalize(hand.orientation);
		const glm::vec3 center = hand.position + g * (anchor == Anchor::Joint ?
			glm::vec3(0, .045f, .020f) : glm::vec3(0, .065f, .065f));
		const auto delta = center - head.position;
		const float distance = glm::length(delta);
		if (!std::isfinite(distance) || distance < .23f || distance > (wasVisible ? .96f : .85f)) return false;
		const auto normal = -delta / distance;
		if (glm::dot(-normal, h * glm::vec3(0,0,-1)) < (wasVisible ? .80f : .88f)) return false;
		// Back of the right hand: +Y for the tracked joint, +X for the grip pose (OpenXR). Without this a
		// controller held up to aim would open the panel over the target.
		const glm::vec3 dorsal = anchor == Anchor::Joint ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
		if (glm::dot(normal, g * dorsal) < (wasVisible ? .15f : .35f)) return false;
		const auto right = glm::normalize(glm::cross(h * glm::vec3(0,1,0), normal));
		panel = glm::mat4(glm::vec4(right,0),glm::vec4(glm::cross(normal,right),0),
			glm::vec4(normal,0),glm::vec4(center,1));
		return true;
	}

	// Only the active objective: never the list, never what comes next.
	struct Mission {
		const char* title; const char* detail;
		game::objectives::Id id;
		std::string progress;   // empty unless the objective is counted
	};
	inline Mission Current(const game::objectives::Snapshot& snapshot)
	{
		using Id = game::objectives::Id;
		const auto rows = game::objectives::Build(snapshot);
		if (rows.current >= rows.count) return {"Busca una salida", "Explora el escenario.", Id::Escape, {}};
		const Id id = rows.items[rows.current].id;
		switch (id) {
			case Id::Door: return {"Abre una puerta", "Gatillo derecho sobre una puerta.", id, {}};
			case Id::Pieces: return {"Busca las piezas", "Hay 2 piezas del puzle escondidas.", id,
				"Encontradas: " + std::to_string(std::clamp(snapshot.foundPieces, 0, snapshot.hiddenPieces)) + "/" +
				std::to_string(snapshot.hiddenPieces)};
			case Id::Puzzle: return {"Completa el puzle", "Ordena las piezas junto al hueco.", id, {}};
			case Id::Key: return {"Recoge la llave", "Gatillo derecho sobre la llave.", id, {}};
			case Id::Chemical: return {"Prepara la mezcla", "Entra en la sala cerrada con la llave.", id, {}};
			case Id::Keycard: return {"Recoge la tarjeta", "Gatillo derecho sobre la tarjeta verde.", id, {}};
			case Id::Broom: return {"Encuentra la escoba", "Busca la escoba en el laboratorio.", id, {}};
			case Id::Stain: return {"Limpia la mancha", "Pasa las cerdas de la escoba por la sangre.", id, {}};
			case Id::Code: return {"Introduce el codigo", "Usa el teclado del dispositivo junto a la mancha.", id, {}};
			default: return {"Busca una salida", "Explora el escenario.", id, {}};
		}
	}
}
