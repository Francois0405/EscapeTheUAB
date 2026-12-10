#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/render/MaterialTextures.h"
#include "src/rendering/GpuTextureCache.h"

GLuint materialTexture(const SceneMaterial& material)
{
	if (!material.presente || material.textura.empty() || !sceneSerializer.IsLoaded()) return 0;
	std::error_code ec;
	const auto absoluta = std::filesystem::absolute(sceneSerializer.Ruta().parent_path() / material.textura, ec).lexically_normal();
	if (ec) return 0;
	const std::string clave = absoluta.string();
	if (const auto it = sceneMaterialTextures.find(clave); it != sceneMaterialTextures.end()) return it->second;
	const GLuint id = gputexcache::AcquireMaterialFile(clave, loadIMA_SOIL).id;
	if (id == 0) return 0;
	sceneMaterialTextures.emplace(clave, static_cast<GLuint>(id));
	return static_cast<GLuint>(id);
}

GLuint materialNormalTexture(const SceneMaterial& material)
{
	if (!material.presente || material.texturaNormal.empty() || !sceneSerializer.IsLoaded()) return 0;
	std::error_code ec;
	const auto absoluta = std::filesystem::absolute(sceneSerializer.Ruta().parent_path() / material.texturaNormal, ec).lexically_normal();
	if (ec) return 0;
	const std::string clave = absoluta.string();
	if (const auto it = sceneMaterialTextures.find(clave); it != sceneMaterialTextures.end()) return it->second;
	const GLuint id = gputexcache::AcquireMaterialFile(clave, loadIMA_SOIL).id;
	if (id == 0) return 0;
	sceneMaterialTextures.emplace(clave, static_cast<GLuint>(id));
	return static_cast<GLuint>(id);
}

unsigned int editorTexture(const std::filesystem::path& ruta)
{
	std::error_code ec;
	const auto absoluta = std::filesystem::absolute(ruta, ec).lexically_normal();
	if (ec || !std::filesystem::is_regular_file(absoluta, ec)) return 0;
	const std::string clave = absoluta.string();
	if (const auto it = sceneMaterialTextures.find(clave); it != sceneMaterialTextures.end()) return it->second;
	const GLuint id = gputexcache::AcquireMaterialFile(clave, loadIMA_SOIL).id;
	if (id == 0) return 0;
	sceneMaterialTextures.emplace(clave, static_cast<GLuint>(id));
	return static_cast<unsigned int>(id);
}
