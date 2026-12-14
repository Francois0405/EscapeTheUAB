#include "framework.h"
#include "src/rendering/AccentFixtures.h"
#include "src/rendering/SignGlow.h"
#include "src/rendering/SpecimenGlass.h"

#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <functional>
#include <vector>

namespace rendering::accent
{
	namespace
	{
		unsigned int Compile(GLenum type, const std::string& source)
		{
			const GLuint shader = glCreateShader(type);
			const char* text = source.c_str();
			glShaderSource(shader, 1, &text, nullptr);
			glCompileShader(shader);
			GLint ok = GL_FALSE;
			glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
			if (ok) return shader;
			char log[1024]{};
			glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
			std::fprintf(stderr, "Luminarias: %s\n", log);
			glDeleteShader(shader);
			return 0;
		}

		unsigned int Link(const std::string& vertexSource, const std::string& fragmentSource)
		{
			const GLuint vertex = Compile(GL_VERTEX_SHADER, vertexSource);
			const GLuint fragment = Compile(GL_FRAGMENT_SHADER, fragmentSource);
			GLuint program = 0;
			if (vertex && fragment) {
				program = glCreateProgram();
				glAttachShader(program, vertex);
				glAttachShader(program, fragment);
				glLinkProgram(program);
				GLint ok = GL_FALSE;
				glGetProgramiv(program, GL_LINK_STATUS, &ok);
				if (!ok) { glDeleteProgram(program); program = 0; }
			}
			if (vertex) glDeleteShader(vertex);
			if (fragment) glDeleteShader(fragment);
			return program;
		}

		std::size_t Mix(std::size_t seed, const glm::mat4& m)
		{
			for (int c = 0; c < 4; ++c)
				for (int r = 0; r < 4; ++r) seed = seed * 1099511628211ull ^ std::hash<float>{}(m[c][r]);
			return seed;
		}
	}

	void DesktopFixtures::Update(const glb::AnimatedScene& doors, const glm::mat4* board, const glm::vec3& boardLo,
		const glm::vec3& boardHi, double seconds)
	{
		boardIntensity_ = vr::accent::BoardIntensity(seconds);
		std::size_t signature = 1469598103934665603ull;
		for (const auto& door : doors.objetos) signature = Mix(signature ^ std::hash<std::string>{}(door.id), glb::ObjectBaseMatrix(door));
		if (board) signature = Mix(signature, *board);
		if (signature == signature_) return;
		signature_ = signature;
		std::vector<vr::accent::FixtureVertex> vertices;
		const auto append = [&vertices](const vr::accent::Surface& surface) {
			Range range{static_cast<int>(vertices.size()), 0, surface};
			vr::accent::AppendFixtures(vertices, surface);
			range.count = static_cast<int>(vertices.size()) - range.first;
			return range;
		};
		doors_.clear();
		board_ = {};
		for (const auto& door : doors.objetos) {
			const auto surface = DoorSurface(door);
			if (surface.Valid()) doors_.emplace(door.id, append(surface));
		}
		if (board) {
			vr::accent::Bounds bounds(glm::mat3(*board) * glm::vec3(-1, 0, 0));
			for (int i = 0; i < 8; ++i)
				bounds.Include(glm::vec3(*board * glm::vec4((i & 1) ? boardHi.x : boardLo.x,
					(i & 2) ? boardHi.y : boardLo.y, (i & 4) ? boardHi.z : boardLo.z, 1.0f)));
			const auto surface = bounds.Finish(false);
			if (surface.Valid()) board_ = append(surface);
		}
		// Desktop works in gamma space, with the same fog colour as the scene shader.
		if (!program_) program_ = Link(std::string("#version 330 core\n") + kFixtureVertexBody,
			std::string("#version 330 core\n"
				"vec4 FixtureColor(vec3 lit, float clear) { return vec4(mix(vec3(0.045,0.055,0.080), lit, clear),1.0); }\n")
				+ kFixtureFragmentBody);
		if (!vao_) { glGenVertexArrays(1, &vao_); glGenBuffers(1, &vbo_); }
		GLint previous = 0;
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previous);
		glBindVertexArray(vao_);
		glBindBuffer(GL_ARRAY_BUFFER, vbo_);
		using Vertex = vr::accent::FixtureVertex;
		glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
		glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, board)));
		glEnableVertexAttribArray(0);
		glEnableVertexAttribArray(1);
		glEnableVertexAttribArray(2);
		glBindVertexArray(static_cast<GLuint>(previous));
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}

	void DesktopFixtures::Bind(unsigned int program, const vr::accent::Surface& a, float strength) const
	{
		glUniform4f(glGetUniformLocation(program, "uQuestAccentTop"), a.top.x, a.top.y, a.top.z, strength);
		glUniform4f(glGetUniformLocation(program, "uQuestAccentAxis"), a.outward.x, a.outward.y, a.outward.z, a.twoSided ? 1.0f : 0.0f);
		glUniform2f(glGetUniformLocation(program, "uQuestAccentSize"), a.halfWidth, a.height);
	}

	void DesktopFixtures::BindDoor(unsigned int program, const std::string& doorId) const
	{
		const auto door = doors_.find(doorId);
		if (door == doors_.end()) { Unbind(program); return; }
		Bind(program, door->second.surface, 1.0f + (doorId == highlightId_ ? 0.6f * highlight_ : 0.0f));
	}

	void DesktopFixtures::BindBoard(unsigned int program) const
	{
		if (board_.count) Bind(program, board_.surface, 0.95f * boardIntensity_);
	}

	void DesktopFixtures::Unbind(unsigned int program)
	{
		glUniform4f(glGetUniformLocation(program, "uQuestAccentTop"), 0.0f, 0.0f, 0.0f, 0.0f);
	}

	void DesktopFixtures::Draw(const glm::mat4& viewProjection, const glm::vec3& eye, float fogDensity) const
	{
		if (!program_ || (doors_.empty() && !board_.count)) return;
		GLint previousProgram = 0, previousVao = 0;
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);
		glUseProgram(program_);
		glUniformMatrix4fv(glGetUniformLocation(program_, "uViewProjection"), 1, GL_FALSE, glm::value_ptr(viewProjection));
		glUniform3fv(glGetUniformLocation(program_, "uEyeGame"), 1, glm::value_ptr(eye));
		glUniform1f(glGetUniformLocation(program_, "uFogDensity"), fogDensity);
		glUniform1f(glGetUniformLocation(program_, "uBoardIntensity"), boardIntensity_);
		const GLint boost = glGetUniformLocation(program_, "uBoost");
		glBindVertexArray(vao_);
		for (const auto& [id, range] : doors_) {
			glUniform1f(boost, id == highlightId_ ? 0.45f * highlight_ : 0.0f);
			glDrawArrays(GL_TRIANGLES, range.first, range.count);
		}
		glUniform1f(boost, 0.0f);
		if (board_.count) glDrawArrays(GL_TRIANGLES, board_.first, board_.count);
		glBindVertexArray(static_cast<GLuint>(previousVao));
		glUseProgram(static_cast<GLuint>(previousProgram));
	}

	void DesktopFixtures::DrawSignGlow(const glm::mat4& viewProjection, const glm::mat4& model,
		const glm::vec3& eye, float fogDensity, float level)
	{
		if (!glowProgram_) {
			glowProgram_ = Link(std::string("#version 330 core\n") + sign::kGlowVertexBody,
				std::string("#version 330 core\n"
					"vec4 GlowColor(float g) { return vec4(vec3(0.0,0.20,0.085) * g, 1.0); }\n") + sign::kGlowFragmentBody);
			glGenVertexArrays(1, &glowVao_);
		}
		if (!glowProgram_) return;
		GLint previousProgram = 0, previousVao = 0, source = 0, destination = 0;
		GLboolean depthWrite = GL_TRUE;
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE);
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);
		glGetIntegerv(GL_BLEND_SRC_RGB, &source);
		glGetIntegerv(GL_BLEND_DST_RGB, &destination);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE);
		glDisable(GL_CULL_FACE);
		glDepthMask(GL_FALSE);
		glUseProgram(glowProgram_);
		glUniformMatrix4fv(glGetUniformLocation(glowProgram_, "uViewProjection"), 1, GL_FALSE, glm::value_ptr(viewProjection));
		glUniformMatrix4fv(glGetUniformLocation(glowProgram_, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
		glUniform3fv(glGetUniformLocation(glowProgram_, "uEyeGame"), 1, glm::value_ptr(eye));
		glUniform1f(glGetUniformLocation(glowProgram_, "uFogDensity"), fogDensity);
		glUniform1f(glGetUniformLocation(glowProgram_, "uLevel"), level);
		glBindVertexArray(glowVao_);
		glDrawArrays(GL_TRIANGLES, 0, 6);
		glBindVertexArray(static_cast<GLuint>(previousVao));
		glUseProgram(static_cast<GLuint>(previousProgram));
		glBlendFunc(static_cast<GLenum>(source), static_cast<GLenum>(destination));
		glDepthMask(depthWrite);
		if (!blend) glDisable(GL_BLEND);
		if (culling) glEnable(GL_CULL_FACE);
	}

	void DesktopFixtures::DrawSpecimenGlass(const glm::mat4& viewProjection, const glm::mat4& model,
		const glm::vec3& eye, float fogDensity)
	{
		if (!glassProgram_) {
			glassProgram_ = Link(std::string("#version 330 core\n") + glass::kVertexBody,
				std::string("#version 330 core\n"
					"vec4 GlassColor(vec3 c) { return vec4(c, 1.0); }\n") + glass::kFragmentBody);
			glGenVertexArrays(1, &glassVao_);
		}
		if (!glassProgram_) return;
		GLint previousProgram = 0, previousVao = 0, source = 0, destination = 0;
		GLboolean depthWrite = GL_TRUE;
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE);
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);
		glGetIntegerv(GL_BLEND_SRC_RGB, &source);
		glGetIntegerv(GL_BLEND_DST_RGB, &destination);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
		glEnable(GL_BLEND);
		glBlendFunc(GL_ONE, GL_ONE);
		glDisable(GL_CULL_FACE);
		glDepthMask(GL_FALSE);
		glUseProgram(glassProgram_);
		glUniformMatrix4fv(glGetUniformLocation(glassProgram_, "uViewProjection"), 1, GL_FALSE, glm::value_ptr(viewProjection));
		glUniformMatrix4fv(glGetUniformLocation(glassProgram_, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
		glUniform3fv(glGetUniformLocation(glassProgram_, "uEyeGame"), 1, glm::value_ptr(eye));
		glUniform1f(glGetUniformLocation(glassProgram_, "uFogDensity"), fogDensity);
		glBindVertexArray(glassVao_);
		glDrawArrays(GL_TRIANGLES, 0, glass::kVertexCount);
		glBindVertexArray(static_cast<GLuint>(previousVao));
		glUseProgram(static_cast<GLuint>(previousProgram));
		glBlendFunc(static_cast<GLenum>(source), static_cast<GLenum>(destination));
		glDepthMask(depthWrite);
		if (!blend) glDisable(GL_BLEND);
		if (culling) glEnable(GL_CULL_FACE);
	}

	void DesktopFixtures::Release()
	{
		if (glassVao_) glDeleteVertexArrays(1, &glassVao_);
		if (glassProgram_) glDeleteProgram(glassProgram_);
		if (glowVao_) glDeleteVertexArrays(1, &glowVao_);
		if (glowProgram_) glDeleteProgram(glowProgram_);
		if (vao_) glDeleteVertexArrays(1, &vao_);
		if (vbo_) glDeleteBuffers(1, &vbo_);
		if (program_) glDeleteProgram(program_);
		*this = {};
	}
}
