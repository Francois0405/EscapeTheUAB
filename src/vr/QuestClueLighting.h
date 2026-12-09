#pragma once

#include <filesystem>

namespace vr::clues
{
	// Gamma-space minimum retained albedo for the existing printed clue textures.
	// Match the exact asset paths/material names, not object names or all emissive materials.
	// The wooden frame, puzzle sides, glass, walls and lamp materials remain normally lit.
	inline float Readability(const std::filesystem::path& texture, const std::string& material)
	{
		const auto name = texture.filename();
		const auto directory = texture.parent_path();
		if (directory.filename() == "imatges") {
			if (material == "Material.005" && name == "Material.005_baseColor.png") return 0.28f;
			if (material == "Material.002" && name == "cuadro_puzle_1.png") return 0.48f;
		}
		if (material == "Material.001" && directory.filename() == "UAB-split" &&
			directory.parent_path().filename() == "imatges" && name.extension() == ".jpg") {
			const auto stem = name.stem().string();
			if (stem.size() == 1 && stem[0] >= '1' && stem[0] <= '9') return 0.90f;
			if (stem.size() == 2 && stem[0] == '1' && stem[1] >= '0' && stem[1] <= '6') return 0.90f;
		}
		return 0.0f;
	}
	inline float BrightnessLimit(const std::filesystem::path& texture, const std::string& material)
	{
		return material == "Material.002" && texture.filename() == "cuadro_puzle_1.png" &&
			texture.parent_path().filename() == "imatges" ? 0.68f : 0.0f;
	}
}
