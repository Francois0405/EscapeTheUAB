#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>

class COBJModel;

namespace scene::hirity
{
	bool EnsureFaceModelLoaded(
		std::unordered_map<std::string, std::unique_ptr<COBJModel>>& models,
		std::array<bool, 13>& attempted,
		const std::filesystem::path& directory,
		int variant);
}
