#pragma once

// Pase transparente de las manchas de sangre del puzzle 3 (obj_mancha_sangre).
// Dibuja un quad texturizado con alfa variable sin tocar los shaders de la escena: la mancha se
// desvanece al limpiarla. Necesita un contexto OpenGL activo y las cabeceras de OpenGL ya incluidas.

#include <glm/glm.hpp>

#include <string_view>
#include <vector>

namespace rendering
{
	struct BloodDecalDraw
	{
		glm::mat4 model{ 1.0f };   // el quad base mide 2 x 2 en el plano XY (normal +Z)
		unsigned int texture = 0;
		float opacity = 1.0f;      // 0..1
<<<<<<< HEAD
		bool inkMask = false;      // textura sin alfa (fondo blanco): la tinta pasa a ser el alfa
=======
		float shade = 0.62f;       // brillo sin iluminacion; las flechas del laberinto usan mas para leerse
>>>>>>> integration/presentation-prep
	};

	// La mancha y el codigo que hay debajo (obj_puzzle3_codigo, definido antes en la escena para dibujarse antes).
	inline bool IsBloodDecalObject(std::string_view id) { return id == "obj_mancha_sangre" || id == "obj_puzzle3_codigo"; }

	// El codigo es un PNG RGB opaco con fondo blanco: se dibuja como tinta, no como rectangulo.
	inline bool IsInkMaskDecal(std::string_view id) { return id == "obj_puzzle3_codigo"; }

	void DrawBloodDecals(const glm::mat4& projection, const glm::mat4& view, const std::vector<BloodDecalDraw>& decals);
	// Antes de destruir el contexto OpenGL.
	void ReleaseBloodDecals();
}
