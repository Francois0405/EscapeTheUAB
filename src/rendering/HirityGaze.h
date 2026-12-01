#pragma once

// Mezcla visual de la mirada de Hirity con la rotacion fisica. Solo es presentacion: no toca Bullet.
// La cara del modelo local importado mira hacia +Y local y Z es "arriba" del juego.
#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace rendering
{
	inline glm::mat4 BlendHirityGaze(const glm::mat4& physical, const glm::quat& gaze, float weight)
	{
		const glm::vec3 scale(glm::length(glm::vec3(physical[0])), glm::length(glm::vec3(physical[1])), glm::length(glm::vec3(physical[2])));
		if (!(weight > 0.0f) || scale.x < 1.0e-6f || scale.y < 1.0e-6f || scale.z < 1.0e-6f) return physical;
		const glm::quat physicalRotation = glm::normalize(glm::quat_cast(glm::mat3(
			glm::vec3(physical[0]) / scale.x, glm::vec3(physical[1]) / scale.y, glm::vec3(physical[2]) / scale.z)));
		const glm::quat rotation = glm::normalize(glm::slerp(physicalRotation, gaze, std::clamp(weight, 0.0f, 1.0f)));
		return glm::translate(glm::mat4(1.0f), glm::vec3(physical[3])) * glm::mat4_cast(rotation) * glm::scale(glm::mat4(1.0f), scale);
	}
}
