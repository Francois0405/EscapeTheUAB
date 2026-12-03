#include "src/legacy_vgi/framework.h"
#include "src/scene/objLoader.h"
#include "src/scene/HirityFaceModelLoader.h"
#ifdef ENTORNVGI_LOAD_DIAGNOSTICS
#include "src/scene/LoadDiagnostics.h"
#endif

#include <cstdio>
#include <iostream>
#include <system_error>

namespace scene::hirity
{
	bool EnsureFaceModelLoaded(
		std::unordered_map<std::string, std::unique_ptr<COBJModel>>& models,
		std::array<bool, 13>& attempted,
		const std::filesystem::path& directory,
		int variant)
	{
		if (variant < 0 || variant >= static_cast<int>(attempted.size())) return false;
		const std::string key = "hirity/" + std::to_string(variant);
		if (models.contains(key)) return true;
		if (attempted[static_cast<std::size_t>(variant)]) return false;
		attempted[static_cast<std::size_t>(variant)] = true;
#ifdef ENTORNVGI_LOAD_DIAGNOSTICS
		load_diagnostics::ScopedHirityVariantLoad loadDiagnostics(variant);
#endif

		char name[32];
		std::snprintf(name, sizeof(name), "face_%02d.obj", variant);
		const auto path = directory / name;
		std::error_code ec;
		if (!std::filesystem::is_regular_file(path, ec))
		{
			std::cerr << "No existe la variante facial de Hirity " << variant << ": " << path << '\n';
			return false;
		}

		auto model = std::make_unique<COBJModel>();
		std::string mutablePath = path.string();
		if (model->LoadModel(mutablePath.data()) != 0)
		{
			model->netejaTextures_OBJ();
			std::cerr << "No se pudo cargar la variante facial de Hirity " << variant << ": " << path << '\n';
			return false;
		}
		models.emplace(key, std::move(model));
#ifdef ENTORNVGI_LOAD_DIAGNOSTICS
		loadDiagnostics.SetSucceeded();
#endif
		return true;
	}
}
