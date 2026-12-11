#include "framework.h"
#include "src/rendering/NavSigns.h"
#include "src/rendering/BloodDecal.h"

#include <SOIL2.h>

#include <cmath>
#include <cstdio>
#include <filesystem>

namespace rendering
{
	namespace
	{
		std::vector<NavSignDraw> g_signs;
		GLuint g_arrow = 0, g_target = 0;
		bool g_attempted = false;

		GLuint Load(const char* relative)
		{
			std::error_code ec;
			const std::filesystem::path path = std::filesystem::absolute(relative, ec).lexically_normal();
			if (ec || !std::filesystem::is_regular_file(path, ec)) {
				std::fprintf(stderr, "No se encuentra %s; las flechas de pared no se dibujaran.\n", relative);
				return 0;
			}
			int w = 0, h = 0, channels = 0;
			unsigned char* pixels = SOIL_load_image(path.string().c_str(), &w, &h, &channels, SOIL_LOAD_RGBA);
			if (!pixels || w <= 0 || h <= 0) { if (pixels) SOIL_free_image_data(pixels); return 0; }
			GLuint texture = 0;
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
			glGenerateMipmap(GL_TEXTURE_2D);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glBindTexture(GL_TEXTURE_2D, 0);
			SOIL_free_image_data(pixels);
			return texture;
		}
	}

	void SetNavSigns(std::vector<NavSignDraw> signs) { g_signs = std::move(signs); }

	void DrawNavSigns(const glm::mat4& projection, const glm::mat4& view)
	{
		if (g_signs.empty()) return;
		if (!g_attempted) {
			g_attempted = true;
			g_arrow = Load("assets/textures/navigation/arrow.png");
			g_target = Load("assets/textures/navigation/arrow_target.png");
		}
		std::vector<BloodDecalDraw> draws;
		draws.reserve(g_signs.size());
		for (const NavSignDraw& s : g_signs) {
			const GLuint texture = s.destination ? g_target : g_arrow;
			if (texture == 0) continue;
			draws.push_back({ NavSignModel(s), texture, s.opacity });
		}
		DrawBloodDecals(projection, view, draws);
	}

	void ReleaseNavSigns()
	{
		if (g_arrow) glDeleteTextures(1, &g_arrow);
		if (g_target) glDeleteTextures(1, &g_target);
		g_arrow = g_target = 0;
		g_attempted = false;
		g_signs.clear();
	}
}
