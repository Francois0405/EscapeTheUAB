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
	// Mission reader of the RIGHT wrist. V7.2: the panel is fixed to the wrist pose, exactly like the watch on
	// the left: it lies parallel to the back of the hand, floats above the forearm (clear of knuckles, fingers
	// and palm) and turns with the wrist. It used to be a billboard turned to the head, 4.5 cm above the joint:
	// raising the hand about 30 degrees pushed the fingers through it. It exists only while the back of the
	// wrist faces the eyes (wider exit limits against chatter). No eye tracking, nothing when tracking is lost.
	inline constexpr float kPanelDorsalOffset = 0.095f;    // above the back of the hand
	inline constexpr float kPanelProximalOffset = 0.0f;    // centred over the wrist joint (the forearm axis passes under it)
	inline constexpr float kGripToWrist = 0.085f;          // palm centre to wrist (same as the watch)
	inline bool Panel(const space::RigPose& head, const space::RigPose& hand,
		bool tracked, Anchor anchor, bool wasVisible, glm::mat4& panel)
	{
		if (!tracked || !space::IsUsablePose(head.position, head.orientation) ||
			!space::IsUsablePose(hand.position, hand.orientation)) return false;
		const auto h = glm::normalize(head.orientation), g = glm::normalize(hand.orientation);
		// Back of the right hand: +Y for the tracked joint, +X for the grip pose (OpenXR: +X points into the
		// right palm). Without this a controller held up to aim would open the panel over the target.
		const bool joint = anchor == Anchor::Joint;
		const glm::vec3 dorsalLocal = joint ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
		const glm::vec3 proximalLocal = joint ? glm::vec3(0, 0, 1) : glm::normalize(glm::vec3(0.0f, 0.8f, 0.6f));
		const glm::vec3 dorsal = g * dorsalLocal, proximal = g * proximalLocal;
		const glm::vec3 center = hand.position + proximal * (kPanelProximalOffset + (joint ? 0.0f : kGripToWrist)) +
			dorsal * kPanelDorsalOffset;
		const auto delta = center - head.position;
		const float distance = glm::length(delta);
		if (!std::isfinite(distance) || distance < .23f || distance > (wasVisible ? .96f : .85f)) return false;
		const auto towardsHead = -delta / distance;
		if (glm::dot(-towardsHead, h * glm::vec3(0,0,-1)) < (wasVisible ? .80f : .88f)) return false;
		if (glm::dot(towardsHead, dorsal) < (wasVisible ? .30f : .50f)) return false;
		// Text runs towards the fingers, like the watch face: up = away from the elbow.
		const glm::vec3 up = -proximal;
		const glm::vec3 right = glm::normalize(glm::cross(up, dorsal));
		panel = glm::mat4(glm::vec4(right,0), glm::vec4(glm::cross(dorsal,right),0),
			glm::vec4(dorsal,0), glm::vec4(center,1));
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
			case Id::Chemical: return {"Prepara la mezcla", "Usa los seis frascos de colores. Lleva el recipiente al escáner.", id, {}};
			case Id::Keycard: return {"Recoge la tarjeta", "Recoge la tarjeta verde del laboratorio.", id, {}};
			case Id::Broom: return {"Encuentra la escoba", "Abre la puerta y busca la escoba.", id, {}};
			case Id::Stain: return {"Limpia la mancha", "Pasa las cerdas de la escoba sobre la mancha de sangre.", id, {}};
			case Id::Code: return {"Introduce el código", "Usa el teclado de la caja fuerte con el código revelado.", id, {}};
			case Id::Water: return {"Recoge el vaso de agua", "Está en la caja fuerte. Cógelo con Grip derecho: se guarda solo y tienes las manos libres.", id, {}};
			case Id::Servers: return {"Lleva el vaso a los servidores", "Ya lo llevas guardado. En la zona de servidores, apunta a un rack y usa Grip o gatillo derecho.", id, {}};
			default: return {"Busca una salida", "Explora el escenario.", id, {}};
		}
	}
}
