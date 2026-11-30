#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/render/SceneLighting.h"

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

	int slot = primerSlot;
	std::size_t lucesSinSlot = 0;
	for (const SceneObject& objeto : sceneObjects)
	{
		if (!objeto.luz.presente || !objeto.luz.encendida) continue;
		if (slot >= NUM_MAX_LLUMS) { ++lucesSinSlot; continue; }

		auto& luz = llumGL[slot++];
		const glm::mat4 modelo = physics::ObjectMatrix(objeto);
		const glm::vec3 ejeU = glm::normalize(glm::vec3(modelo[0]));
		const glm::vec3 ejeV = glm::normalize(glm::vec3(modelo[2]));
		const glm::vec3 direccion = glm::normalize(glm::mat3(modelo) * glm::vec3(0.0f, -1.0f, 0.0f));
		const glm::vec3 position(modelo * glm::vec4(objeto.luz.desplazamiento, 1.0f));
		luz.posicio = { position.x, position.y, position.z, 1.0 };
		// Una luminaria del corredor aporta un acento cálido localizado; las demás
		// conservan el tinte frío definido por la escena.
		const bool acentoCalido = objeto.id == "obj_Prop_Light_Wide_mesa_copy_copy_copy";
		const glm::vec3 tinte = acentoCalido ? glm::vec3(1.0f, 0.55f, 0.32f) : objeto.luz.color;
		const float intensidad = objeto.luz.intensidad * (acentoCalido ? 0.42f : 1.0f);
		luz.difusa = { tinte.r * intensidad,
			tinte.g * intensidad,
			tinte.b * intensidad, 1.0f };
		luz.especular = { 0.14f, 0.16f, 0.16f, 1.0f };
		luz.atenuacio.a = 0.018;
		luz.atenuacio.b = 0.08;
		luz.atenuacio.c = 1.0;
		luz.restringida = true;
		luz.spotdirection = { direccion.x, direccion.y, direccion.z, 0.0 };
		luz.spotcoscutoff = std::cos(glm::radians(68.0f));
		luz.spotInnerCosCutoff = std::cos(glm::radians(48.0f));
		luz.spotexponent = 1.0f;
		luz.areaSource = objeto.luz.areaSize.x > 0.0f && objeto.luz.areaSize.y > 0.0f;
		luz.areaAxisU = { ejeU.x, ejeU.y, ejeU.z, 0.0 };
		luz.areaAxisV = { ejeV.x, ejeV.y, ejeV.z, 0.0 };
		luz.areaHalfSizeU = objeto.luz.areaSize.x * glm::length(glm::vec3(modelo[0])) * 0.5f;
		luz.areaHalfSizeV = objeto.luz.areaSize.y * glm::length(glm::vec3(modelo[2])) * 0.5f;
		luz.encesa = true;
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

void updatePhongOccluders()
{
	const auto inicio = std::chrono::steady_clock::now();
	static std::size_t firmaAnterior = 0;
	static GLuint programaAnterior = 0;
	static GLuint programaBloqueAnterior = 0;
	static GLuint indiceBloqueOclusores = GL_INVALID_INDEX;
	static GLuint bufferOclusores = 0;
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
	constexpr int maxOclusores = 12;
	constexpr int maxOclusoresIndirectos = 24;
	struct alignas(16) OclusorGpu
	{
		GLfloat mundoALocal[16]{};
		GLfloat mitad[4]{};
	};
	struct alignas(16) BloqueOclusoresGpu
	{
		std::array<OclusorGpu, maxOclusores> directos{};
		std::array<OclusorGpu, maxOclusoresIndirectos> indirectos{};
	};
	static_assert(sizeof(OclusorGpu) == 80, "std140: mat4 + vec4 ocupan 80 bytes");
	static_assert(sizeof(BloqueOclusoresGpu) == 2880, "12+24 oclusores std140 ocupan 2880 bytes");
	// GL 3.3 garantiza 16 KiB por UBO: quedan 13504 bytes.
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
	if (optimizedRendering && !phongOccludersDirty && firma == firmaAnterior && programaAnterior == shader_programID)
	{
		if (renderMetrics::enabled) renderMetrics::oclusoresMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
		return;
	}
	BloqueOclusoresGpu bloque{};
	int cantidad = 0;
	int cantidadIndirecta = 0;
	for (const SceneObject& objeto : sceneObjects)
	{
		if (!objeto.fisica.presente ||
			objeto.fisica.tipo != physics::BodyType::Static) continue;
		const glm::mat4 matrizObjeto = physics::ObjectMatrix(objeto);
		glm::mat4 giro(1.0f);
		giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.z), glm::vec3(0, 0, 1));
		giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.y), glm::vec3(0, 1, 0));
		giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.x), glm::vec3(1, 0, 0));
		const glm::vec3 centro = glm::vec3(matrizObjeto * glm::vec4(objeto.fisica.desplazamiento, 1.0f));
		const glm::mat4 mundoCollider = glm::translate(glm::mat4(1.0f), centro) * giro;
		const glm::vec3 mitad = glm::abs(objeto.escala) * objeto.fisica.halfExtents;
		if (cantidad < maxOclusores)
		{
			const auto indice = static_cast<std::size_t>(cantidad);
			const auto matriz = glm::inverse(mundoCollider);
			std::copy_n(glm::value_ptr(matriz), 16, bloque.directos[indice].mundoALocal);
			for (int eje = 0; eje < 3; ++eje) bloque.directos[indice].mitad[eje] = mitad[eje];
			++cantidad;
		}
		// El rebote se bloquea por arquitectura, no por mesas/sillas: así una silla bajo
		// una mesa recibe relleno local sin que la luz pueda saltar a otra habitación.
		if (objeto.categoria == "architecture" && cantidadIndirecta < maxOclusoresIndirectos)
		{
			const auto matriz = glm::inverse(mundoCollider);
			std::copy_n(glm::value_ptr(matriz), 16,
				bloque.indirectos[static_cast<std::size_t>(cantidadIndirecta)].mundoALocal);
			for (int eje = 0; eje < 3; ++eje)
				bloque.indirectos[static_cast<std::size_t>(cantidadIndirecta)].mitad[eje] = mitad[eje];
			++cantidadIndirecta;
		}
	}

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
	if ((cantidad > 0 || cantidadIndirecta > 0) && indiceBloqueOclusores != GL_INVALID_INDEX)
	{
		glBindBuffer(GL_UNIFORM_BUFFER, bufferOclusores);
		glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(BloqueOclusoresGpu), &bloque);
	}
	firmaAnterior = firma; programaAnterior = shader_programID; phongOccludersDirty = false;
	if (renderMetrics::enabled) renderMetrics::oclusoresMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count();
}
