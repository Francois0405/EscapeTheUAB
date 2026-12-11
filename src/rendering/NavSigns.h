#pragma once

// Senales de orientacion sobre las paredes (flechas de Hirity). La logica decide cuales y donde (src/gameplay/navigation);
// aqui solo se guardan los cuadros que hay que dibujar este fotograma y se pintan con el pase de decals existente
// (blend alfa, sin escribir profundidad, con test de profundidad: las paredes las tapan, no se ven a traves).
#include <glm/glm.hpp>

#include <cmath>

#include <vector>
#include <cstdint>

namespace rendering
{
	struct NavSignDraw
	{
		glm::vec3 position{ 0.0f };   // centro del cuadro, ya separado de la pared
		glm::vec3 right{ 1.0f, 0.0f, 0.0f };
		glm::vec3 normal{ 0.0f, 1.0f, 0.0f };   // hacia el pasillo
		float arrowAngle = 0.0f;                // sobre el plano de la senal desde +right
		float halfSize = 0.5f;
		float opacity = 1.0f;
		bool destination = false;
		uint8_t variant = 0;
	};

	// Sustituye la lista de senales a dibujar (vacia = ninguna). No hace nada de OpenGL.
	void SetNavSigns(std::vector<NavSignDraw> signs);
	// Matriz de modelo del cuadro base de 2 x 2 (plano XY, normal +Z) para una senal. Funcion pura (probada).
	inline glm::mat4 NavSignModel(const NavSignDraw& s)
	{
		const glm::vec3 up = glm::normalize(glm::cross(s.normal, s.right));   // x = right, y = up, z = normal
		const float c = std::cos(s.arrowAngle), si = std::sin(s.arrowAngle);
		// El cuadro se gira en su plano: la flecha de la textura apunta a +X local.
		const glm::vec3 x = (s.right * c + up * si) * s.halfSize;
		const glm::vec3 y = (up * c - s.right * si) * s.halfSize;
		glm::mat4 m(1.0f);
		m[0] = glm::vec4(x, 0.0f);
		m[1] = glm::vec4(y, 0.0f);
		m[2] = glm::vec4(s.normal, 0.0f);
		m[3] = glm::vec4(s.position, 1.0f);
		return m;
	}
	// Necesita contexto OpenGL; carga las texturas la primera vez.
	void DrawNavSigns(const glm::mat4& projection, const glm::mat4& view);
	void ReleaseNavSigns();
}
