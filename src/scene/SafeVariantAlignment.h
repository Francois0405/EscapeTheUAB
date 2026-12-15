#pragma once

// V7.5: la caja fuerte tiene dos variantes que nunca se ven a la vez: `lab_safe` (cerrada) y `lab_safe_open`
// (abierta). Si alguien mueve a mano solo una (p. ej. con F6, subiendola a una mesa), la otra se quedaba en su
// sitio y la apertura aparecia desplazada. Al cargar la escena la variante abierta adopta SIEMPRE la pose de la
// cerrada (posicion, rotacion, escala), y el vaso que seguia dentro de la abierta se mueve con la misma
// transformacion rigida. No se edita ningun modelo ni se toca el JSON en disco.
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>

#include <cmath>
#include <string_view>
#include <vector>

namespace scene
{
	inline constexpr std::string_view kSafeClosedId = "lab_safe";
	inline constexpr std::string_view kSafeOpenId = "lab_safe_open";
	inline constexpr std::string_view kSafeWaterId = "obj_water";

	// Devuelve true si cambio algo.
	inline bool AlignSafeVariants(std::vector<SceneObject>& objects)
	{
		SceneObject *closed = nullptr, *open = nullptr, *water = nullptr;
		for (SceneObject& o : objects) {
			if (o.id == kSafeClosedId) closed = &o;
			else if (o.id == kSafeOpenId) open = &o;
			else if (o.id == kSafeWaterId) water = &o;
		}
		if (!closed || !open) return false;
		const glm::vec3 oldPosition = open->position;
		const float yawDelta = glm::radians(closed->eulerRotation.z - open->eulerRotation.z);
		const bool same = glm::all(glm::lessThan(glm::abs(closed->position - open->position), glm::vec3(1.0e-4f))) &&
			glm::all(glm::lessThan(glm::abs(closed->eulerRotation - open->eulerRotation), glm::vec3(1.0e-3f))) &&
			glm::all(glm::lessThan(glm::abs(closed->escala - open->escala), glm::vec3(1.0e-5f)));
		if (same) return false;
		// El vaso solo acompana a la caja si seguia dentro de la variante abierta (no si tambien se movio a mano).
		if (water && glm::length(water->position - oldPosition) < 1.0f) {
			const float c = std::cos(yawDelta), s = std::sin(yawDelta);
			const glm::vec3 rel = water->position - oldPosition;
			water->position = closed->position + glm::vec3(c * rel.x - s * rel.y, s * rel.x + c * rel.y, rel.z);
		}
		open->position = closed->position;
		open->eulerRotation = closed->eulerRotation;
		open->escala = closed->escala;
		return true;
	}
}
