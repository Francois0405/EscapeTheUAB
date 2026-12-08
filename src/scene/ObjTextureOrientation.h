#pragma once

#include <glm/vec2.hpp>

namespace scene
{
	// OBJ UVs use the image's bottom-left convention. STBI leaves decoded rows
	// top-down, so Quest maps OBJ V to the same orientation as desktop SOIL's
	// SOIL_FLAG_INVERT_Y texture upload.
	inline glm::vec2 ObjUvForOpenGL(glm::vec2 uv)
	{
		uv.y = 1.0f - uv.y;
		return uv;
	}
}
