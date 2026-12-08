#pragma once

#include "src/platform/platform_compat.h"

namespace rendering
{
	// Complete 2D fallback for shaders whose sampler remains active on draws without albedo.
	// The application has one desktop GL context; its lifetime owns this small texture.
	inline GLuint WhiteTexture2D()
	{
		static GLuint texture = 0;
		if (texture != 0) return texture;
		constexpr unsigned char white[4] = { 255, 255, 255, 255 };
		glGenTextures(1, &texture);
		if (texture == 0) return 0;
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		return texture;
	}
}
