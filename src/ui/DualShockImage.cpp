#include "framework.h"
#include "src/ui/DualShockImage.h"

#include <SOIL2.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>

namespace ui {
namespace {
DualShockImage image;
bool attempted = false;
GLuint glTexture = 0;
}

const DualShockImage& GetDualShockImage()
{
	if (attempted) return image;
	attempted = true;
	std::error_code ec;
	const std::filesystem::path path = std::filesystem::absolute("assets/ui/ds4_front.png", ec).lexically_normal();
	if (ec || !std::filesystem::is_regular_file(path, ec)) {
		std::fprintf(stderr, "No se encuentra assets/ui/ds4_front.png; la guia del mando usara una placa simple.\n");
		return image;
	}
	int w = 0, h = 0, channels = 0;
	unsigned char* pixels = SOIL_load_image(path.string().c_str(), &w, &h, &channels, SOIL_LOAD_RGBA);
	if (!pixels || w <= 0 || h <= 0) {
		std::fprintf(stderr, "No se pudo cargar la imagen del DualShock 4: %s\n", SOIL_last_result());
		if (pixels) SOIL_free_image_data(pixels);
		return image;
	}
	glGenTextures(1, &glTexture);
	if (glTexture != 0) {
		glBindTexture(GL_TEXTURE_2D, glTexture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
		glGenerateMipmap(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);
		image.texture = reinterpret_cast<ImTextureID>(static_cast<std::uintptr_t>(glTexture));
		image.width = w; image.height = h;
	}
	SOIL_free_image_data(pixels);
	return image;
}

void ReleaseDualShockImage()
{
	if (glTexture != 0) { glDeleteTextures(1, &glTexture); glTexture = 0; }
	image = DualShockImage{};
	attempted = false;
}
}
