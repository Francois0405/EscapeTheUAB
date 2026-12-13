#pragma once

#include "VrWatch.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace vr::wrist
{
	// HUD fallback follows effective panel visibility. Brief tracking loss keeps
	// the current mode stable; facing the wrist away still exposes the HUD.
	inline bool HudPanelVisible(bool enabled, bool panelVisible, bool anchorTracked,
		float deltaSeconds, float& trackingGraceSeconds)
	{
		constexpr float kTrackingGraceSeconds = 0.30f;
		if (!enabled) { trackingGraceSeconds = 0.0f; return false; }
		if (panelVisible) { trackingGraceSeconds = kTrackingGraceSeconds; return true; }
		if (!anchorTracked) {
			trackingGraceSeconds = std::max(0.0f, trackingGraceSeconds -
				(std::isfinite(deltaSeconds) ? std::max(0.0f, deltaSeconds) : 0.0f));
			return trackingGraceSeconds > 0.0f;
		}
		trackingGraceSeconds = 0.0f;
		return false;
	}

	enum class Anchor { Controller, Joint };
	// A real hand has a defined dorsal axis (+Y) and proximal direction (+Z).
	// Grip space is only an approximation, so retain the legible controller panel.
	// Head-facing reading plane, gated by viewing angle, with a wider exit cone
	// to prevent visible chatter around the threshold. No eye tracking necessary.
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
		if (anchor == Anchor::Joint && glm::dot(normal, g * glm::vec3(0,1,0)) < (wasVisible ? .15f : .35f))
			return false; // rotate the back of the hand towards the eyes
		const auto right = glm::normalize(glm::cross(h * glm::vec3(0,1,0), normal));
		panel = glm::mat4(glm::vec4(right,0),glm::vec4(glm::cross(normal,right),0),
			glm::vec4(normal,0),glm::vec4(center,1));
		return true;
	}

	// One wrist in focus when they are held alongside one another, preventing
	// windows from stacking in stereo. Other wrist stays visible when separated.
	inline void Separate(const space::RigPose& head, const glm::mat4& left, const glm::mat4& right,
		bool& showLeft, bool& showRight)
	{
		if (!showLeft || !showRight) return;
		const auto a = glm::normalize(glm::vec3(left[3]) - head.position);
		const auto b = glm::normalize(glm::vec3(right[3]) - head.position);
		if (glm::dot(a,b) < .94f) return;
		const auto forward = glm::normalize(head.orientation) * glm::vec3(0,0,-1);
		if (glm::dot(a,forward) >= glm::dot(b,forward)) showRight = false;
		else showLeft = false;
	}

	enum class MissionStage { Explore, Puzzle, PuzzleOnly, Key, Labyrinth, SharedPuzzle, SharedExplore, FindPieces, SharedFindPieces };
	struct MissionState {
		bool puzzle{}, keyExists{}, solved{}, keyAvailable{}, keyCollected{}, online{};
		bool piecesMissing{};
	};
	inline MissionStage Stage(const MissionState& s)
	{
		if (s.online) return s.puzzle && !s.solved
			? (s.piecesMissing ? MissionStage::SharedFindPieces : MissionStage::SharedPuzzle) : MissionStage::SharedExplore;
		if (s.keyExists && s.keyCollected) return MissionStage::Labyrinth;
		if (s.keyExists && s.keyAvailable) return MissionStage::Key;
		if (s.puzzle && !s.solved && s.piecesMissing) return MissionStage::FindPieces;
		if (s.puzzle && !s.solved) return s.keyExists ? MissionStage::Puzzle : MissionStage::PuzzleOnly;
		return MissionStage::Explore;
	}
	struct Mission {
		const char* title; const char* detail; const char* hud;
		int completed; int tracked; bool shared;
	};
	inline Mission Current(MissionStage stage)
	{
		switch (stage) {
			case MissionStage::FindPieces: return {"Busca las piezas", "Hay 2 piezas del puzle escondidas.", "OBJETIVO: Encuentra las piezas escondidas", 0, 3, false};
			case MissionStage::SharedFindPieces: return {"Busca las piezas", "Encontrad las 2 piezas escondidas.", "OBJETIVO: Encontrad las piezas escondidas", 0, 0, true};
			case MissionStage::Puzzle: return {"Completa el puzle", "Ordena las piezas junto al hueco.", "OBJETIVO: Completa el puzle", 0, 3, false};
			case MissionStage::PuzzleOnly: return {"Completa el puzle", "Ordena las piezas junto al hueco.", "OBJETIVO: Completa el puzle", 0, 1, false};
			case MissionStage::Key: return {"Recoge la llave", "Gatillo derecho sobre la llave.", "OBJETIVO: Recoge la llave", 1, 3, false};
			case MissionStage::Labyrinth: return {"Explora el laberinto", "Busca una salida del laboratorio.", "LLAVE CONSEGUIDA: Explora", 2, 3, false};
			case MissionStage::SharedPuzzle: return {"Explora con tu equipo", "Busca pistas con tus compañeros.", "OBJETIVO: Explora con tu equipo", 0, 0, true};
			case MissionStage::SharedExplore: return {"Explora con tu equipo", "Busca la salida con tus compañeros.", "OBJETIVO: Explora con tu equipo", 0, 0, true};
			default: return {"Busca una salida", "Explora el escenario.", "OBJETIVO: Busca una salida", 0, 0, false};
		}
	}

	// Seven-segment glyph geometry, no texture/font dependency. Bit order:
	// top, upper right, lower right, bottom, lower left, upper left, middle.
	inline constexpr std::array<unsigned,10> Digits{0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
	struct Segment { float x0,y0,x1,y1; };
	inline constexpr std::array<Segment,7> Segments{{
		{4,0,22,4},{22,4,26,19},{22,23,26,38},{4,38,22,42},
		{0,23,4,38},{0,4,4,19},{4,19,22,23}
	}};
}
