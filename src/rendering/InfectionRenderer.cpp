#include "framework.h"
#include "src/rendering/InfectionRenderer.h"
#include "src/rendering/InfectionData.h"
#include "src/rendering/InfectionShaders.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/rendering/RenderMetrics.h"

#include <SOIL2.h>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <array>
#include <cstdio>
#include <filesystem>
#include <unordered_set>
#include <vector>

namespace rendering::infection
{
	namespace
	{
		constexpr GLint kMaskUnit = 12;
		GLuint g_mask = 0;
		bool g_maskTried = false;
		GLuint g_uploadedProgram = 0;
		double g_seconds = 0.0;
		bool g_enabled = true;

		GLuint g_program = 0, g_vao = 0, g_vbo = 0, g_ibo = 0;
		bool g_rootsTried = false;
		RootsData g_roots;
		Stats g_stats;
		struct Locations { GLint vp, time, params, green, lilac, base, activity, camera, light, fog, growSeconds; } g_loc{};

		GLuint Compile(GLenum type, const char* source)
		{
			const GLuint shader = glCreateShader(type);
			glShaderSource(shader, 1, &source, nullptr);
			glCompileShader(shader);
			GLint ok = GL_FALSE;
			glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
			if (ok != GL_TRUE) {
				char log[512]{}; glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
				std::fprintf(stderr, "InfectionRenderer shader: %s\n", log);
				glDeleteShader(shader); return 0;
			}
			return shader;
		}

		GLuint LoadMask()
		{
			std::error_code ec;
			const auto path = std::filesystem::absolute(kMaskFile, ec).lexically_normal();
			if (ec || !std::filesystem::is_regular_file(path, ec)) { std::fprintf(stderr, "Falta %s; sin infeccion de superficie.\n", kMaskFile); return 0; }
			int w = 0, h = 0, ch = 0;
			unsigned char* pixels = SOIL_load_image(path.string().c_str(), &w, &h, &ch, SOIL_LOAD_RGBA);
			if (!pixels || w <= 0 || h <= 0) { if (pixels) SOIL_free_image_data(pixels); return 0; }
			GLuint t = 0;
			glGenTextures(1, &t);
			glActiveTexture(GL_TEXTURE0 + kMaskUnit);
			glBindTexture(GL_TEXTURE_2D, t);
			// Data texture: raw RGBA8, never sRGB. Islands are padded by 16 px, so four mip levels cannot bleed.
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
			glGenerateMipmap(GL_TEXTURE_2D);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glActiveTexture(GL_TEXTURE0);
			SOIL_free_image_data(pixels);
			return t;
		}

		bool EnsureRoots()
		{
			if (g_program != 0) return true;
			if (g_rootsTried) return false;
			g_rootsTried = true;
			std::string error;
			std::error_code ec;
			const auto path = std::filesystem::absolute(kRootsFile, ec).lexically_normal();
			if (!LoadRoots(path, g_roots, error)) { std::fprintf(stderr, "Infeccion 3D desactivada: %s\n", error.c_str()); return false; }
			const GLuint vs = Compile(GL_VERTEX_SHADER, kRootsVertexGl), fs = Compile(GL_FRAGMENT_SHADER, kRootsFragmentGl);
			if (!vs || !fs) { glDeleteShader(vs); glDeleteShader(fs); return false; }
			const GLuint prog = glCreateProgram();
			glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
			glDeleteShader(vs); glDeleteShader(fs);
			GLint ok = GL_FALSE; glGetProgramiv(prog, GL_LINK_STATUS, &ok);
			if (ok != GL_TRUE) { glDeleteProgram(prog); return false; }
			g_program = prog;
			auto U = [&](const char* n) { return glGetUniformLocation(prog, n); };
			g_loc = { U("uVP"), U("uTime"), U("uParams"), U("uGreen"), U("uLilac"), U("uBase"), U("uActivity"), U("uCamera"), U("uLight"), U("uFog"), U("uGrowSeconds") };
			glGenVertexArrays(1, &g_vao); glGenBuffers(1, &g_vbo); glGenBuffers(1, &g_ibo);
			glBindVertexArray(g_vao);
			glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
			glBufferData(GL_ARRAY_BUFFER, g_roots.vertices.size() * sizeof(RootVertex), g_roots.vertices.data(), GL_STATIC_DRAW);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ibo);
			glBufferData(GL_ELEMENT_ARRAY_BUFFER, g_roots.indices.size() * 4, g_roots.indices.data(), GL_STATIC_DRAW);
			const GLsizei stride = sizeof(RootVertex);
			glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(RootVertex, center));
			glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(RootVertex, direction));
			glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(RootVertex, radius));
			glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(RootVertex, angle));
			glBindVertexArray(0);
			return true;
		}

		void UploadTables(GLuint program)
		{
			std::array<float, kRegionCount * 4> a{}, b{}, c{};
			for (int i = 0; i < kRegionCount; ++i) {
				const Region& r = kRegions[i];
				a[i * 4 + 0] = r.uMin; a[i * 4 + 1] = r.uMax; a[i * 4 + 2] = r.vMin; a[i * 4 + 3] = r.vMax;
				b[i * 4 + 0] = r.plane; b[i * 4 + 1] = r.sign * static_cast<float>(r.axis + 1); b[i * 4 + 2] = r.tolerance;
				c[i * 4 + 0] = r.atlasX; c[i * 4 + 1] = r.atlasY; c[i * 4 + 2] = r.atlasW; c[i * 4 + 3] = r.atlasH;
			}
			glUniform4fv(glGetUniformLocation(program, "uInfRegA"), kRegionCount, a.data());
			glUniform4fv(glGetUniformLocation(program, "uInfRegB"), kRegionCount, b.data());
			glUniform4fv(glGetUniformLocation(program, "uInfRegC"), kRegionCount, c.data());
			glUniform1i(glGetUniformLocation(program, "uInfectionMask"), kMaskUnit);
			glUniform1f(glGetUniformLocation(program, "uInfectionMaskSeconds"), kMaskSeconds);
			glUniform3f(glGetUniformLocation(program, "uInfectionGreen"), kGreenSrgb[0], kGreenSrgb[1], kGreenSrgb[2]);
			glUniform3f(glGetUniformLocation(program, "uInfectionLilac"), kLilacSrgb[0], kLilacSrgb[1], kLilacSrgb[2]);
			glUniform3f(glGetUniformLocation(program, "uInfectionBase"), kBaseSrgb[0], kBaseSrgb[1], kBaseSrgb[2]);
			glUniform4f(glGetUniformLocation(program, "uInfectionParams"), kTransitionStart, kTransitionEnd, kSpatialSpreadSeconds, kRevealSoftSeconds);
		}

		bool Visible(const std::array<glm::vec4, 6>& planes, const RootSector& s)
		{
			for (const auto& p : planes)
				if (p.x * s.center[0] + p.y * s.center[1] + p.z * s.center[2] + p.w < -s.radius) return false;
			return true;
		}
	}

	bool IsReceiver(std::string_view id)
	{
		static const std::unordered_set<std::string_view> set = [] {
			std::unordered_set<std::string_view> s;
			for (int i = 0; i < kReceiverCount; ++i) s.insert(kReceivers[i]);
			return s;
		}();
		return set.find(id) != set.end();
	}

	void BeginFrame(GLuint program, const FrameInput& in)
	{
		g_seconds = EffectiveSeconds(in.runSeconds);
		g_enabled = in.enabled;
		if (program == 0) return;
		// Las ubicaciones solo cambian si cambia el programa: no se consultan al driver en cada fotograma.
		static GLuint cachedProgram = 0; static GLint timeLoc = -1, activityLoc = -1;
		if (cachedProgram != program) {
			timeLoc = glGetUniformLocation(program, "uInfectionTime");
			activityLoc = glGetUniformLocation(program, "uInfectionActivity");
			cachedProgram = program;
		}
		const GLint loc = timeLoc;
		if (loc < 0) return;
		if (!g_maskTried) { g_maskTried = true; g_mask = LoadMask(); }
		glUseProgram(program);
		if (g_uploadedProgram != program) { UploadTables(program); g_uploadedProgram = program; }
		glUniform1f(loc, 0.0f);
		glUniform1f(activityLoc, in.enabled ? in.activity : 0.0f);
		glActiveTexture(GL_TEXTURE0 + kMaskUnit);
		glBindTexture(GL_TEXTURE_2D, g_mask);
		glActiveTexture(GL_TEXTURE0);
	}

	void SetObjectActive(GLuint program, bool active)
	{
		// The seconds are cached in a static so per-object calls do not need the input again.
		static GLint loc = -1; static GLuint cachedProgram = 0;
		if (cachedProgram != program) { loc = glGetUniformLocation(program, "uInfectionTime"); cachedProgram = program; }
		if (loc < 0) return;
		glUniform1f(loc, active && g_enabled && g_mask != 0 ? std::max(SanitiseSeconds(g_seconds), 0.001f) : 0.0f);
	}

	void DrawRoots(const glm::mat4& projection, const glm::mat4& view, const FrameInput& in)
	{
		g_stats = {};
		if (!in.enabled || !EnsureRoots()) return;
		const double seconds = EffectiveSeconds(in.runSeconds);
		if (seconds <= 0.0) return;   // nothing has appeared yet: skip every draw call
		const glm::mat4 vp = projection * view;
		std::array<glm::vec4, 6> planes;
		const glm::mat4 t = glm::transpose(vp);
		planes[0] = t[3] + t[0]; planes[1] = t[3] - t[0]; planes[2] = t[3] + t[1];
		planes[3] = t[3] - t[1]; planes[4] = t[3] + t[2]; planes[5] = t[3] - t[2];
		for (auto& p : planes) { const float l = glm::length(glm::vec3(p)); if (l > 0) p /= l; }
		const glm::vec3 camera = glm::vec3(glm::inverse(view)[3]);
		GLint prevProgram = 0, prevVao = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
		const GLboolean cull = glIsEnabled(GL_CULL_FACE);
		glDisable(GL_CULL_FACE);
		glUseProgram(g_program);
		glUniformMatrix4fv(g_loc.vp, 1, GL_FALSE, glm::value_ptr(vp));
		glUniform1f(g_loc.time, SanitiseSeconds(seconds));
		glUniform1f(g_loc.growSeconds, kRootGrowSeconds);
		glUniform4f(g_loc.params, kTransitionStart, kTransitionEnd, kSpatialSpreadSeconds, 0.0f);
		glUniform3f(g_loc.green, kGreenSrgb[0], kGreenSrgb[1], kGreenSrgb[2]);
		glUniform3f(g_loc.lilac, kLilacSrgb[0], kLilacSrgb[1], kLilacSrgb[2]);
		glUniform3f(g_loc.base, kBaseSrgb[0], kBaseSrgb[1], kBaseSrgb[2]);
		glUniform1f(g_loc.activity, in.activity);
		glUniform3f(g_loc.camera, camera.x, camera.y, camera.z);
		glUniform3f(g_loc.light, 4.16f, -4.95f, -0.40f);   // the room fixture; only used to shade the roots
		glUniform1f(g_loc.fog, in.fogDensity);
		glBindVertexArray(g_vao);
		for (const RootSector& s : g_roots.sectors) {
			if (!Visible(planes, s)) continue;
			glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(s.indexCount), GL_UNSIGNED_INT,
				reinterpret_cast<const void*>(static_cast<std::uintptr_t>(s.firstIndex) * 4));
			++g_stats.drawCalls; g_stats.triangles += static_cast<int>(s.indexCount / 3);
		}
		glBindVertexArray(prevVao);
		if (cull) glEnable(GL_CULL_FACE);
		glUseProgram(prevProgram);
	}

	void Release()
	{
		if (g_mask) { glDeleteTextures(1, &g_mask); g_mask = 0; }
		if (g_program) { glDeleteProgram(g_program); g_program = 0; }
		if (g_vao) { glDeleteVertexArrays(1, &g_vao); g_vao = 0; }
		if (g_vbo) { glDeleteBuffers(1, &g_vbo); g_vbo = 0; }
		if (g_ibo) { glDeleteBuffers(1, &g_ibo); g_ibo = 0; }
		g_maskTried = g_rootsTried = false; g_uploadedProgram = 0;
	}

	Stats LastStats() { return g_stats; }
}
