// Headless generator of the SHIPPED light-visibility grid for the Quest APK (docs/lighting-hybrid-v2/QUEST.md).
// No window, no GL context: scene JSON -> static occluders + declared lamps -> BakeLightVisibility -> one file.
//
//   LightVisBake --scene assets/scenes/aula_informatica_calibrada.json --out assets/lightvis [--threads 8] [--print-key]
//
// The file is named lightvis_<key>.bin where <key> = ShippedGridKey(scene JSON bytes with CRLF normalised), i.e. it depends only
// on the bytes of the scene and the bake version/parameters, never on floats hashed on this CPU. Quest recomputes the same key
// from the scene it extracts and loads the file only when it matches.

#include "src/rendering/BakedLightingController.h"
#include "src/rendering/GlesPhongPatch.h"
#include "src/scene/SceneLoader.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

int main(int argc, char** argv)
{
	std::filesystem::path scenePath, outDirectory;
	unsigned threads = 8;
	bool printKeyOnly = false;
	for (int i = 1; i < argc; ++i)
	{
		const std::string arg = argv[i];
		if (arg == "--scene" && i + 1 < argc) scenePath = argv[++i];
		else if (arg == "--out" && i + 1 < argc) outDirectory = argv[++i];
		else if (arg == "--threads" && i + 1 < argc) threads = static_cast<unsigned>(std::max(1, std::atoi(argv[++i])));
		else if (arg == "--print-key") printKeyOnly = true;
		else { std::cerr << "unknown or incomplete argument: " << arg << "\n"; return 2; }
	}
	if (scenePath.empty() || (outDirectory.empty() && !printKeyOnly))
	{
		std::cerr << "usage: LightVisBake --scene <scene.json> --out <directory> [--threads N] [--print-key]\n";
		return 2;
	}
	std::ifstream sceneFile(scenePath, std::ios::binary);
	std::ostringstream bytes; bytes << sceneFile.rdbuf();
	if (!sceneFile || bytes.str().empty()) { std::cerr << "cannot read the scene file\n"; return 1; }
	const std::uint64_t key = rendering::ShippedGridKey(rendering::gles::NormalizeNewlines(bytes.str()));
	if (printKeyOnly) { std::printf("%016llx\n", static_cast<unsigned long long>(key)); return 0; }

	SceneData scene;
	std::string error;
	if (!LoadSceneDataJson(scenePath, scene, error)) { std::cerr << "scene load failed: " << error << "\n"; return 1; }
	const rendering::OccluderSet occluders = rendering::BuildOccluders(scene.objetos);
	const std::vector<rendering::SceneLight> lamps = rendering::BuildDeclaredLamps(scene.objetos);
	if (lamps.empty()) { std::cerr << "the scene declares no lamps: nothing to bake\n"; return 1; }
	const rendering::LightVisibilityGrid grid = rendering::BakeLightVisibility(occluders, lamps, rendering::kBakeVoxel, rendering::kBakeMaxVoxels, threads);
	if (!grid.valid) { std::cerr << "bake failed\n"; return 1; }
	if (!rendering::SaveLightVisibility(outDirectory, key, grid)) { std::cerr << "cannot write the grid file\n"; return 1; }
	// One grid per output folder: a stale 12 MB file must never ride along with a packager glob.
	{
		std::error_code ec;
		const std::string keep = rendering::LightVisibilityFileName(key);
		for (const auto& entry : std::filesystem::directory_iterator(outDirectory, ec))
		{
			const std::string name = entry.path().filename().string();
			if (name != keep && name.rfind("lightvis_", 0) == 0 && entry.path().extension() == ".bin") std::filesystem::remove(entry.path(), ec);
		}
	}
	const rendering::GridMemory memory = rendering::GridTextureBytes(grid.dim);
	const std::filesystem::path file = outDirectory / rendering::LightVisibilityFileName(key);
	std::printf("wrote %s\n", file.generic_string().c_str());
	std::printf("key %016llx  grid %dx%dx%d voxel %.3f m  lamps %d  file %llu bytes  GPU textures %zu bytes (%.2f MB)\n",
		static_cast<unsigned long long>(key), grid.dim.x, grid.dim.y, grid.dim.z, grid.voxel, grid.lampCount,
		static_cast<unsigned long long>(std::filesystem::file_size(file)), memory.total(), static_cast<double>(memory.total()) / (1024.0 * 1024.0));
	return 0;
}
