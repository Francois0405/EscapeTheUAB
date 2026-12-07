#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/render/SceneLighting.h"
#include "src/rendering/PhongOccluders.h"
#include "src/rendering/SceneLightUniforms.h"
#include <cstddef>

namespace
{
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
	ensureDustRenderer();
	if (!dustProgram || !dustVao || !dustVbo) return;
	struct Particle { float v[8]; };
	std::array<Particle, 256> particles{};
	int count = 0;
	const glm::vec3 cameraWorld(glm::inverse(ViewMatrix)[3]);
	for (int slot = 4; slot < NUM_MAX_LLUMS && count < budget; ++slot)
	{
		const auto& light = llumGL[slot];
		if (!light.encesa) continue;
		const glm::vec3 lightPosition(static_cast<float>(light.posicio.x), static_cast<float>(light.posicio.y), static_cast<float>(light.posicio.z));
		if (glm::distance(cameraWorld, lightPosition) > 8.0f) continue;
		const int n = (std::min)(24, budget - count);
		const glm::vec3 center = lightPosition;
		for (int i = 0; i < n; ++i, ++count)
		{
			const float seed = static_cast<float>(slot * 37 + i * 19);
			const float a = seed * 2.399963f + timeSeconds * (0.11f + 0.005f * (i % 7));
			const float radius = 0.22f + 0.055f * static_cast<float>(i % 5);
			const float lift = 0.20f + 0.12f * static_cast<float>(i % 9) + std::sin(timeSeconds * 0.35f + seed) * 0.08f;
			auto& p = particles[static_cast<std::size_t>(count)].v;
			p[0] = center.x + std::cos(a) * radius; p[1] = center.y + std::sin(a) * radius; p[2] = center.z - lift;
			p[3] = 0.78f; p[4] = 0.72f; p[5] = 0.55f; p[6] = 0.24f; p[7] = 2.0f + static_cast<float>(i % 3);
		}
	}
	if (!count) return;
	glUseProgram(dustProgram);
	const glm::mat4 vp = ProjectionMatrix * ViewMatrix;
	glUniformMatrix4fv(glGetUniformLocation(dustProgram, "vp"), 1, GL_FALSE, glm::value_ptr(vp));
	glBindBuffer(GL_ARRAY_BUFFER, dustVbo); glBufferSubData(GL_ARRAY_BUFFER, 0, count * sizeof(Particle), particles.data());
	glBindVertexArray(dustVao);
	GLboolean blendWasEnabled = GL_FALSE, depthWriteWasEnabled = GL_TRUE, programPointSizeWasEnabled = GL_FALSE;
	GLint blendSrcRgb = GL_ONE, blendDstRgb = GL_ZERO, blendSrcAlpha = GL_ONE, blendDstAlpha = GL_ZERO;
	glGetBooleanv(GL_BLEND, &blendWasEnabled); glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWriteWasEnabled);
	glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRgb); glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRgb);
	glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcAlpha); glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstAlpha);
	glGetBooleanv(GL_PROGRAM_POINT_SIZE, &programPointSizeWasEnabled);
	glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); glDepthMask(GL_FALSE);
	glEnable(GL_PROGRAM_POINT_SIZE);
	glDrawArrays(GL_POINTS, 0, count);
	glDepthMask(depthWriteWasEnabled); glBlendFuncSeparate(blendSrcRgb, blendDstRgb, blendSrcAlpha, blendDstAlpha);
	if (!blendWasEnabled) glDisable(GL_BLEND);
	if (!programPointSizeWasEnabled) glDisable(GL_PROGRAM_POINT_SIZE);
	glBindVertexArray(0); glUseProgram(0);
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
	if (!hayLucesDeEscena) return;

	if (!labLampsEnabled) return;

	// The parameters of every scene lamp come from src/rendering/SceneLightUniforms.h, shared with Quest.
	std::size_t lucesSinSlot = 0;
	const auto compartidas = rendering::BuildSceneLights(sceneObjects, true, &lucesSinSlot);
	int slot = primerSlot;
	for (const rendering::SceneLight& origen : compartidas)
	{
		auto& luz = llumGL[slot++];
		luz.posicio = { origen.position.x, origen.position.y, origen.position.z, origen.position.w };
		luz.difusa = { origen.diffuse.r, origen.diffuse.g, origen.diffuse.b, origen.diffuse.a };
		luz.especular = { origen.specular.r, origen.specular.g, origen.specular.b, origen.specular.a };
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
				<< " lamparas de escena; quedan " << lucesSinSlot << " sin slot.\n";
	}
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
	}
	constexpr GLuint bindingOclusores = 0;
	// Block layout shared with Quest and the Phong shader.
	using BloqueOclusoresGpu = rendering::OccluderBlock;
	// 4800 bytes, below the 16 KiB UBO minimum of GL 3.3.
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
	if (optimizedRendering && !phongOccludersDirty && firma == firmaAnterior && programaAnterior == shader_programID)
	{
		if (indiceBloqueOclusores != GL_INVALID_INDEX && (fallbackActive || hadFlashlightFallback))
		{
			glBindBuffer(GL_UNIFORM_BUFFER, bufferOclusores);
			glBufferSubData(GL_UNIFORM_BUFFER, offsetof(BloqueOclusoresGpu, flashlight),
				sizeof(flashlight), flashlight.data());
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
