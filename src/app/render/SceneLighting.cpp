#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/render/SceneLighting.h"
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/AmbientDust.h"
#include "src/rendering/SceneLightUniforms.h"
#include "src/rendering/ServerActivity.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/rendering/LightVisibilityCache.h"
#include "src/rendering/LightVisibilityBake.h"
#include "src/rendering/MenuStorm.h"
#include <string>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <future>

namespace
{
	rendering::menu_storm::Clock stormClock;
	float stormStrength = 0.0f;
	GLuint dustProgram = 0, dustVao = 0, dustVbo = 0;
	GLuint compileDustShader(GLenum type, const char* source)
	{
		GLuint shader = glCreateShader(type);
		glShaderSource(shader, 1, &source, nullptr);
		glCompileShader(shader);
		GLint ok = GL_FALSE;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
		if (!ok) { glDeleteShader(shader); return 0; }
		return shader;
	}
	void ensureDustRenderer()
	{
		if (dustProgram) return;
		static constexpr char vs[] = "#version 330 core\nlayout(location=0) in vec3 p; layout(location=1) in vec4 c; layout(location=2) in float s; uniform mat4 vp; out vec4 color; void main(){ gl_Position=vp*vec4(p,1.0); gl_PointSize=s; color=c; }";
		static constexpr char fs[] = "#version 330 core\nin vec4 color; out vec4 outColor; void main(){ vec2 q=gl_PointCoord*2.0-1.0; float r=dot(q,q); if(r>1.0) discard; outColor=vec4(color.rgb,color.a*(1.0-smoothstep(0.15,1.0,r))); }";
		GLuint v = compileDustShader(GL_VERTEX_SHADER, vs), f = compileDustShader(GL_FRAGMENT_SHADER, fs);
		if (!v || !f) { if(v) glDeleteShader(v); if(f) glDeleteShader(f); return; }
		dustProgram = glCreateProgram(); glAttachShader(dustProgram, v); glAttachShader(dustProgram, f); glLinkProgram(dustProgram);
		glDeleteShader(v); glDeleteShader(f);
		GLint linked = GL_FALSE; glGetProgramiv(dustProgram, GL_LINK_STATUS, &linked);
		if (!linked) { glDeleteProgram(dustProgram); dustProgram = 0; return; }
		glGenVertexArrays(1, &dustVao); glGenBuffers(1, &dustVbo);
		glBindVertexArray(dustVao); glBindBuffer(GL_ARRAY_BUFFER, dustVbo);
		glBufferData(GL_ARRAY_BUFFER, 256 * 8 * sizeof(float), nullptr, GL_STREAM_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), nullptr); glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float))); glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 8 * sizeof(float), reinterpret_cast<void*>(7 * sizeof(float))); glEnableVertexAttribArray(2);
		glBindVertexArray(0);
	}
}

void drawAmbientDust(int budget, float timeSeconds)
{
	if (budget <= 0 || !std::isfinite(timeSeconds)) return;
	std::array<rendering::DustEmitter, NUM_MAX_LLUMS - 4> emitters{};
	std::size_t emitterCount = 0;
	const auto xyz = [](const CPunt3D& p) { return glm::vec3(p.x, p.y, p.z); };
	for (int slot = 4; slot < NUM_MAX_LLUMS; ++slot) {
		const auto& light = llumGL[slot];
		if (!light.encesa) continue;
		const glm::vec3 direction = xyz(light.spotdirection);
		glm::vec3 u = xyz(light.areaAxisU), v = xyz(light.areaAxisV);
		if (!light.areaSource) {
			const glm::vec3 helper = std::abs(direction.z) > 0.9f ? glm::vec3(0,1,0) : glm::vec3(0,0,1);
			if (glm::length(direction) < 0.01f) continue;
			u = glm::normalize(glm::cross(direction, helper));
			v = glm::normalize(glm::cross(direction, u));
		}
		emitters[emitterCount++] = {xyz(light.posicio), direction,
			glm::vec3(light.difusa.r,light.difusa.g,light.difusa.b), u,v,
			light.areaSource ? glm::vec2(light.areaHalfSizeU,light.areaHalfSizeV) : glm::vec2(0), slot};
	}
	const auto dust = rendering::BuildAmbientDust(emitters, emitterCount, glm::vec3(glm::inverse(ViewMatrix)[3]), budget, timeSeconds);
	if (!dust.count) return;
	GLint program = 0, vao = 0, buffer = 0;
	glGetIntegerv(GL_CURRENT_PROGRAM, &program);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
	ensureDustRenderer();
	if (!dustProgram || !dustVao || !dustVbo) {
		glBindVertexArray(static_cast<GLuint>(vao));
		glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
		return;
	}
	glUseProgram(dustProgram);
	const glm::mat4 vp = ProjectionMatrix * ViewMatrix;
	glUniformMatrix4fv(glGetUniformLocation(dustProgram, "vp"), 1, GL_FALSE, glm::value_ptr(vp));
	glBindBuffer(GL_ARRAY_BUFFER, dustVbo);
	glBufferSubData(GL_ARRAY_BUFFER, 0, dust.count * sizeof(rendering::DustParticle), dust.particles.data());
	glBindVertexArray(dustVao);
	const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND), depthTestWasEnabled = glIsEnabled(GL_DEPTH_TEST),
		programPointSizeWasEnabled = glIsEnabled(GL_PROGRAM_POINT_SIZE);
	GLboolean depthWriteWasEnabled = GL_TRUE;
	GLint srcRgb = GL_ONE, dstRgb = GL_ZERO, srcAlpha = GL_ONE, dstAlpha = GL_ZERO, eqRgb = GL_FUNC_ADD, eqAlpha = GL_FUNC_ADD;
	glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWriteWasEnabled);
	glGetIntegerv(GL_BLEND_SRC_RGB, &srcRgb); glGetIntegerv(GL_BLEND_DST_RGB, &dstRgb);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA, &dstAlpha);
	glGetIntegerv(GL_BLEND_EQUATION_RGB, &eqRgb); glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eqAlpha);
	glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
	glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);
	glEnable(GL_PROGRAM_POINT_SIZE);
	glDrawArrays(GL_POINTS, 0, dust.count);
	glDepthMask(depthWriteWasEnabled);
	glBlendEquationSeparate(eqRgb, eqAlpha);
	glBlendFuncSeparate(srcRgb, dstRgb, srcAlpha, dstAlpha);
	if (!blendWasEnabled) glDisable(GL_BLEND);
	if (!depthTestWasEnabled) glDisable(GL_DEPTH_TEST);
	if (!programPointSizeWasEnabled) glDisable(GL_PROGRAM_POINT_SIZE);
	glBindVertexArray(static_cast<GLuint>(vao));
	glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
	glUseProgram(static_cast<GLuint>(program));

}

void releaseAmbientDust()
{
	if (dustVbo) glDeleteBuffers(1, &dustVbo);
	if (dustVao) glDeleteVertexArrays(1, &dustVao);
	if (dustProgram) glDeleteProgram(dustProgram);
	dustVbo = dustVao = dustProgram = 0;
}

void updateMenuStorm(bool active, double deltaSeconds)
{
	stormStrength = stormClock.Step(active, deltaSeconds);
}

float menuStormStrength() { return stormStrength; }

// Lit scene lamps in shader-slot order. With more lamps than slots the approved look keeps scene order; set
// ENTORNVGI_LAMP_SLOTS=nearest to keep the lamps nearest to the camera instead (opt-in: lamps can pop in and out).
// Geometry keys of the lamps uploaded to slots 4.. by the last updateSceneLights(): the slot -> bake channel map is
// derived from exactly this list, never from a second selection (the view matrix can change between the two calls).
static std::vector<std::uint64_t> uploadedSlotKeys;

static std::vector<rendering::SceneLight> currentSceneLights(std::size_t* unslotted)
{
	static const bool nearest = [] { const char* v = std::getenv("ENTORNVGI_LAMP_SLOTS"); return v && std::string(v) == "nearest"; }();
	const glm::vec3 viewer = nearest ? glm::vec3(glm::inverse(ViewMatrix)[3]) : glm::vec3(0.0f);
	return rendering::BuildSceneLights(sceneObjects, labLampsEnabled, unslotted,
		nearest ? rendering::LampSlotPolicy::NearestToViewer : rendering::LampSlotPolicy::DeclarationOrder, viewer);
}

// Slots 4-16 pertenecen a las luces declaradas en JSON. Los slots 0-3 siguen
// reservados para las fuentes generales y la linterna móvil.
void updateSceneLights()
{
	constexpr int primerSlot = 4;
	const bool hayLucesDeEscena = std::any_of(sceneObjects.begin(), sceneObjects.end(),
		[](const SceneObject& objeto) { return objeto.luz.presente; });
	for (int slot = primerSlot; slot < NUM_MAX_LLUMS; ++slot)
	{
		llumGL[slot].encesa = false;
		llumGL[slot].areaSource = false;
		llumGL[slot].areaHalfSizeU = llumGL[slot].areaHalfSizeV = 0.0f;
	}
	uploadedSlotKeys.clear();
	if (!hayLucesDeEscena) return;

	if (!labLampsEnabled) return;

	// The parameters of every scene lamp come from src/rendering/SceneLightUniforms.h, shared with Quest.
	std::size_t lucesSinSlot = 0;
	const auto compartidas = currentSceneLights(&lucesSinSlot);
	int slot = primerSlot;
	for (const rendering::SceneLight& origen : compartidas)
	{
		uploadedSlotKeys.push_back(rendering::LampGeometryKey(origen));
		auto& luz = llumGL[slot++];
		luz.posicio = { origen.position.x, origen.position.y, origen.position.z, origen.position.w };
		const float serverLevel = rendering::server_activity::FixtureScale(origen.id, rendering::server_activity::Time());
		// Only hirity_core_violet_light changes hue (green -> lilac with the run clock); the baked visibility
		// and bounce grids are colour independent, so no re-bake is needed. Every other lamp keeps its colour.
		glm::vec3 tint(1.0f);
		if (origen.id == rendering::server_activity::FixtureId)
		{
			const auto t = rendering::infection::FixtureTint(rendering::infection::EffectiveSeconds(rendering::server_activity::Time()));
			const float peak = std::max({ origen.diffuse.r, origen.diffuse.g, origen.diffuse.b, 1e-4f });
			tint = glm::vec3(t[0], t[1], t[2]) * peak / glm::vec3(std::max(origen.diffuse.r, 1e-4f), std::max(origen.diffuse.g, 1e-4f), std::max(origen.diffuse.b, 1e-4f));
		}
		luz.difusa = { origen.diffuse.r * serverLevel * tint.r, origen.diffuse.g * serverLevel * tint.g, origen.diffuse.b * serverLevel * tint.b, origen.diffuse.a };
		luz.especular = { origen.specular.r * serverLevel * tint.r, origen.specular.g * serverLevel * tint.g, origen.specular.b * serverLevel * tint.b, origen.specular.a };
		luz.atenuacio.a = origen.attenuation.x;
		luz.atenuacio.b = origen.attenuation.y;
		luz.atenuacio.c = origen.attenuation.z;
		luz.restringida = origen.restricted;
		luz.spotdirection = { origen.spotDirection.x, origen.spotDirection.y, origen.spotDirection.z, 0.0 };
		luz.spotcoscutoff = origen.spotCosCutoff;
		luz.spotInnerCosCutoff = origen.spotInnerCosCutoff;
		luz.spotexponent = origen.spotExponent;
		luz.areaSource = origen.areaSource;
		luz.areaAxisU = { origen.areaAxisU.x, origen.areaAxisU.y, origen.areaAxisU.z, 0.0 };
		luz.areaAxisV = { origen.areaAxisV.x, origen.areaAxisV.y, origen.areaAxisV.z, 0.0 };
		luz.areaHalfSizeU = origen.areaHalfSize.x;
		luz.areaHalfSizeV = origen.areaHalfSize.y;
		luz.encesa = origen.on;
	}
	static std::size_t ultimoAviso = 0;
	if (lucesSinSlot != ultimoAviso)
	{
		ultimoAviso = lucesSinSlot;
		if (lucesSinSlot != 0)
			std::cerr << "Iluminacion Phong limitada a " << (NUM_MAX_LLUMS - primerSlot)
				<< " lamparas de escena; quedan " << lucesSinSlot << " sin slot (las dinamicas conservan slot; despues las mas intensas): " << [&] {
					std::string ids;
					for (const SceneObject& o : sceneObjects)
					{
						if (!o.luz.presente || !o.luz.encendida) continue;
						const std::uint64_t key = rendering::LampGeometryKey(rendering::MakeSceneLight(o));
						if (std::find(uploadedSlotKeys.begin(), uploadedSlotKeys.end(), key) == uploadedSlotKeys.end())
							ids += (ids.empty() ? "" : ", ") + o.id;
					}
					return ids; }() << ".\n";
	}
}

// ---- Baked lamp visibility (desktop). Texture units 4..7 hold visibility, 8..11 the half-resolution bounce.
// Only geometry is baked, on a worker thread, through a content-keyed disk cache. Lamp state (on/off, colour,
// intensity, flicker) never touches it. A lamp whose id+geometry no longer matches a baked channel (new, moved,
// edited in the editor) takes the exact per-fragment path until the next bake lands; a change of the static
// occluders drops the whole grid the same way. The scene can therefore change at any time without a stale grid.
namespace
{
	constexpr GLint kBakedFirstUnit = 4;
	std::array<GLuint, 8> bakedTextures{};
	rendering::LightVisibilityGrid bakedGrid;          // what the GPU holds; valid == the shader may use it
	std::size_t bakedStaticSignature = 0;              // static occluder signature the grid was baked for
	std::size_t currentSignature = 0, attemptedSignature = 0;
	bool signatureKnown = false;

	struct BakeResult { rendering::LightVisibilityGrid grid; std::size_t signature = 0, staticSignature = 0; bool fromCache = false; double ms = 0.0; };
	std::future<BakeResult> pendingBake;

	// ENTORNVGI_LIGHT_CACHE_DIR overrides the folder; "off" disables the disk cache. Default: next to retro_settings.ini.
	std::filesystem::path lightCacheDirectory()
	{
		const char* value = std::getenv("ENTORNVGI_LIGHT_CACHE_DIR");
		if (value && std::string(value) == "off") return {};
		return value && *value ? std::filesystem::path(value) : std::filesystem::path("cache") / "lightvis";
	}

	// Cheap per-frame change detector over geometry only (the authoritative content key is computed by the worker).
	std::size_t bakeSignature(const std::vector<rendering::SceneLight>& declared, std::size_t staticOccluders)
	{
		std::size_t sig = staticOccluders ^ 0x9e3779b97f4a7c15ull;
		const std::size_t count = std::min<std::size_t>(declared.size(), rendering::kBakedLampChannels);
		sig ^= count + 0x9e3779b97f4a7c15ull + (sig << 6) + (sig >> 2);
		for (std::size_t k = 0; k < count; ++k)
			sig ^= static_cast<std::size_t>(rendering::LampGeometryKey(declared[k])) + 0x9e3779b97f4a7c15ull + (sig << 6) + (sig >> 2);
		return sig;
	}

	void uploadPlane(GLuint& texture, const glm::ivec3& dim, const std::vector<std::uint8_t>& texels)
	{
		if (texture == 0) glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_3D, texture);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, dim.x, dim.y, dim.z, 0, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
		glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
	}

	void uploadBakedGrid()
	{
		if (!bakedGrid.valid) return;
		for (std::size_t i = 0; i < 4; ++i)
		{
			uploadPlane(bakedTextures[i], bakedGrid.dim, bakedGrid.texels[i]);
			uploadPlane(bakedTextures[4 + i], bakedGrid.bounceDim(), bakedGrid.bounce[i]);
		}
		glBindTexture(GL_TEXTURE_3D, 0);
	}

	void startBake(std::size_t signature, std::size_t staticSignature, std::vector<rendering::SceneLight> declared)
	{
		attemptedSignature = signature;
		// Occluders are built here (once per change); the worker only reads its own copies.
		rendering::OccluderSet occluders = rendering::BuildOccluders(sceneObjects);
		const std::filesystem::path directory = lightCacheDirectory();
		pendingBake = std::async(std::launch::async, [signature, staticSignature, declared = std::move(declared), occluders = std::move(occluders), directory]
		{
			const auto start = std::chrono::steady_clock::now();
			BakeResult result;
			result.signature = signature; result.staticSignature = staticSignature;
			if (declared.empty()) return result;
			const std::uint64_t key = rendering::LightVisibilityKey(occluders, declared);
			if (!directory.empty() && rendering::LoadLightVisibility(directory, key, result.grid)) result.fromCache = true;
			else
			{
				// Deja libres 2 nucleos (hilo de render y audio/red): con los 8 por defecto, en un portatil de 4-8
				// nucleos el horneado compite con el render y baja los FPS mientras dura. El resultado es identico.
				const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
				const unsigned bakeWorkers = cores > 2 ? cores - 2 : 1;
				result.grid = rendering::BakeLightVisibility(occluders, declared, 0.2f, 1500000, bakeWorkers);
				if (result.grid.valid && !directory.empty()) rendering::SaveLightVisibility(directory, key, result.grid);
			}
			result.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
			return result;
		});
	}
}

// Publishes the grid and the slot->channel map to the current Phong program and keeps the bake in sync with the scene.
void updateBakedLightVisibility(std::size_t staticOccluderSignature)
{
	if (shader_programID == 0) return;
	const GLint enabledLocation = glcache::UniformLocation(shader_programID, "uBakedLighting");
	if (enabledLocation < 0) return; // shader built without the baked path (or the uniform was optimised away)

	const auto declared = rendering::BuildDeclaredLamps(sceneObjects);
	const std::size_t signature = bakeSignature(declared, staticOccluderSignature);
	if (!signatureKnown || signature != currentSignature) { currentSignature = signature; signatureKnown = true; }
	if (bakedGrid.valid && bakedStaticSignature != staticOccluderSignature) bakedGrid.valid = false;   // geometry changed

	if (pendingBake.valid() && pendingBake.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
	{
		BakeResult result = pendingBake.get();
		if (result.signature == currentSignature && result.grid.valid)
		{
			bakedGrid = std::move(result.grid);
			bakedStaticSignature = result.staticSignature;
			uploadBakedGrid();
			std::cerr << "Iluminacion horneada: rejilla " << bakedGrid.dim.x << 'x' << bakedGrid.dim.y << 'x' << bakedGrid.dim.z
				<< " (voxel " << bakedGrid.voxel << " m), " << bakedGrid.lampCount << " lamparas, "
				<< (result.fromCache ? "cargada de cache" : "calculada") << " en " << result.ms << " ms\n";
		}
	}
	if (!pendingBake.valid() && currentSignature != attemptedSignature) startBake(currentSignature, staticOccluderSignature, declared);

	// Slot -> bake channel (-1 = dynamic). Slot order is exactly the one updateSceneLights uploaded.
	std::array<GLint, rendering::kMaxLights> channels{};
	channels.fill(-1);
	if (bakedGrid.valid)
	{
		for (std::size_t j = 0; j < uploadedSlotKeys.size() && rendering::kFirstSceneLightSlot + j < channels.size(); ++j)
			channels[rendering::kFirstSceneLightSlot + j] = bakedGrid.ChannelOf(uploadedSlotKeys[j]);
	}

	GLint previousProgram = 0, previousActive = GL_TEXTURE0;
	glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActive);
	glUseProgram(shader_programID);
	glUniform1i(enabledLocation, bakedGrid.valid ? GL_TRUE : GL_FALSE);
	if (bakedGrid.valid)
	{
		const glm::vec3 invSize = 1.0f / bakedGrid.size();
		glUniform3f(glcache::UniformLocation(shader_programID, "uLightVisOrigin"), bakedGrid.origin.x, bakedGrid.origin.y, bakedGrid.origin.z);
		glUniform3f(glcache::UniformLocation(shader_programID, "uLightVisInvSize"), invSize.x, invSize.y, invSize.z);
		glUniform1f(glcache::UniformLocation(shader_programID, "uLightVisVoxel"), bakedGrid.voxel);
		glUniform1iv(glcache::UniformLocation(shader_programID, "uLightVisChannel"), static_cast<GLsizei>(channels.size()), channels.data());
		for (int i = 0; i < 8; ++i)
		{
			glActiveTexture(GL_TEXTURE0 + kBakedFirstUnit + i);
			glBindTexture(GL_TEXTURE_3D, bakedTextures[static_cast<std::size_t>(i)]);
		}
		glActiveTexture(static_cast<GLenum>(previousActive));
	}
	glUseProgram(static_cast<GLuint>(previousProgram));
}

void updatePhongOccluders(bool useFlashlightFallback)
{
	const auto inicio = std::chrono::steady_clock::now();
	static std::size_t firmaAnterior = 0;
	static GLuint programaAnterior = 0;
	static GLuint programaBloqueAnterior = 0;
	static GLuint indiceBloqueOclusores = GL_INVALID_INDEX;
	static GLuint bufferOclusores = 0;
	static bool hadFlashlightFallback = false;
	size_t firma = 1469598103934665603ull;
	auto mezclar = [&firma](size_t valor) { firma ^= valor; firma *= 1099511628211ull; };
	for (const SceneObject& objeto : sceneObjects)
	{
		if (!objeto.fisica.presente || objeto.fisica.tipo != physics::BodyType::Static) continue;
		for (int eje = 0; eje < 3; ++eje)
		{
			mezclar(std::hash<float>{}(objeto.position[eje])); mezclar(std::hash<float>{}(objeto.eulerRotation[eje]));
			mezclar(std::hash<float>{}(objeto.escala[eje])); mezclar(std::hash<float>{}(objeto.fisica.halfExtents[eje]));
			mezclar(std::hash<float>{}(objeto.fisica.desplazamiento[eje]));
		}
		mezclar(std::hash<std::string>{}(objeto.categoria));
		mezclar(objeto.pared.presente);
		mezclar(objeto.pared.aperturas.size());
		for (const auto& apertura : objeto.pared.aperturas) {
			mezclar(std::hash<float>{}(apertura.centerU)); mezclar(std::hash<float>{}(apertura.ancho));
			mezclar(std::hash<float>{}(apertura.alto)); mezclar(std::hash<float>{}(apertura.base));
		}
	}
	updateBakedLightVisibility(firma);
	constexpr GLuint bindingOclusores = 0;
	// Block layout shared with Quest and the Phong shader.
	using BloqueOclusoresGpu = rendering::OccluderBlock;
	// 9280 bytes, below the guaranteed 16 KiB UBO minimum.
	// En uniforms default activos del fragment shader: 17*32 + (16 view + 17 material + 4 ambient +
	// 21 escalares/bool/int + 6 colores) = 608; sampler/matrices no usadas no cuentan; margen 416/1024.
	// El GLuint static vive con el contexto principal, que OpenGL libera al destruirse.
	if (bufferOclusores == 0)
	{
		glGenBuffers(1, &bufferOclusores);
		if (bufferOclusores != 0)
		{
			glBindBuffer(GL_UNIFORM_BUFFER, bufferOclusores);
			glBufferData(GL_UNIFORM_BUFFER, sizeof(BloqueOclusoresGpu), nullptr, GL_DYNAMIC_DRAW);
		}
	}
	if (bufferOclusores == 0)
	{
		static bool avisoBuffer = false;
		if (!avisoBuffer) { std::cerr << "No se pudo crear el UBO de oclusores Phong.\n"; avisoBuffer = true; }
		if (renderMetrics::enabled) renderMetrics::oclusoresMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
		return;
	}
	// El binding point pertenece al contexto y se reafirma incluso si la firma de escena no cambió.
	glBindBufferBase(GL_UNIFORM_BUFFER, bindingOclusores, bufferOclusores);
	// Update the handheld list every frame (including a clear on switch-off),
	// without invalidating the cached room lights and bounce occluders.
	std::array<rendering::OccluderGpu, rendering::kMaxFlashlightOccluders> flashlight{};
	const auto& luzMovil = llumGL[3]; // still in world coordinates
	const bool fallbackActive = useFlashlightFallback && luzMovil.encesa;
	if (fallbackActive)
		flashlight = rendering::BuildFlashlightOccluders(physicsWorld.CollisionBoxes(),
			glm::vec3(luzMovil.posicio.x, luzMovil.posicio.y, luzMovil.posicio.z),
			glm::vec3(luzMovil.spotdirection.x, luzMovil.spotdirection.y, luzMovil.spotdirection.z));
	const auto animatedOccluders = rendering::BuildAnimatedOccluders(sceneAnimatedData, animatedObjects);
	if (optimizedRendering && !phongOccludersDirty && firma == firmaAnterior && programaAnterior == shader_programID)
	{
		if (indiceBloqueOclusores != GL_INVALID_INDEX && (fallbackActive || hadFlashlightFallback))
		{
			glBindBuffer(GL_UNIFORM_BUFFER, bufferOclusores);
			glBufferSubData(GL_UNIFORM_BUFFER, offsetof(BloqueOclusoresGpu, flashlight),
				sizeof(flashlight), flashlight.data());
		}
		if (indiceBloqueOclusores != GL_INVALID_INDEX)
		{
			glBindBuffer(GL_UNIFORM_BUFFER, bufferOclusores);
			glBufferSubData(GL_UNIFORM_BUFFER, offsetof(BloqueOclusoresGpu, animated),
				sizeof(animatedOccluders), animatedOccluders.data());
		}
		hadFlashlightFallback = fallbackActive;
		if (renderMetrics::enabled) renderMetrics::oclusoresMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
		return;
	}
	// Shared with the Quest renderer (src/rendering/PhongOccluders.h): one implementation, identical bytes.
	const rendering::OccluderSet oclusoresCompartidos = rendering::BuildOccluders(sceneObjects);
	static_assert(sizeof(BloqueOclusoresGpu) == sizeof(rendering::OccluderBlock), "desktop and shared occluder blocks must match");
	BloqueOclusoresGpu bloque = oclusoresCompartidos.block;
	bloque.flashlight = flashlight;
	bloque.animated = animatedOccluders;
	const int cantidad = oclusoresCompartidos.direct;
	const int cantidadIndirecta = oclusoresCompartidos.indirect;

	glUseProgram(shader_programID);
	if (shader_programID != 0 && (programaBloqueAnterior != shader_programID || phongOccludersDirty))
	{
		indiceBloqueOclusores = glGetUniformBlockIndex(shader_programID, "PhongOccludersBlock");
		if (indiceBloqueOclusores != GL_INVALID_INDEX)
			glUniformBlockBinding(shader_programID, indiceBloqueOclusores, bindingOclusores);
		programaBloqueAnterior = shader_programID;
	}
	glUniform1i(glcache::UniformLocation(shader_programID, "uOccluderCount"), cantidad);
	glUniform1i(glcache::UniformLocation(shader_programID, "uIndirectOccluderCount"), cantidadIndirecta);
	if (indiceBloqueOclusores != GL_INVALID_INDEX)
	{
		glBindBuffer(GL_UNIFORM_BUFFER, bufferOclusores);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(BloqueOclusoresGpu), &bloque);
	}
	hadFlashlightFallback = fallbackActive;
	firmaAnterior = firma; programaAnterior = shader_programID; phongOccludersDirty = false;
	if (renderMetrics::enabled) renderMetrics::oclusoresMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
}
