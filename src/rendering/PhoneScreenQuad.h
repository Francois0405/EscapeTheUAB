#pragma once

// Emissive layer over the screen of Phone.obj (its +Y face), used while the phone shows a notification.
// Unlit, so it reads in the dark without adding a scene light.

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cstdio>

namespace rendering::phone_screen
{
	// `model` is the matrix the phone itself is drawn with; `alpha` fades between the usual screen and this one.
	inline void Draw(const glm::mat4& viewProjection, const glm::mat4& model, GLuint texture, float alpha)
	{
		static GLuint program = 0, vao = 0;
		static bool failed = false;
		if (!texture || alpha <= 0.0f || failed) return;
		if (!program)
		{
			// Corners in model units, matching the dark screen area of the phone's UV atlas. -Z is the top.
			const char* vertex = "#version 330 core\n"
				"uniform mat4 uTransform; out vec2 uv;\n"
				"void main() {\n"
				"  vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n"
				"  uv = c;\n"
				"  vec3 p = vec3(mix(-0.527, 0.526, c.x), 0.087, mix(1.037, -1.067, c.y));\n"
				"  gl_Position = uTransform * vec4(p, 1.0);\n"
				"}\n";
			const char* fragment = "#version 330 core\n"
				"uniform sampler2D uScreen; uniform float uAlpha; in vec2 uv; out vec4 colour;\n"
				"void main() {\n"
				"  vec4 t = texture(uScreen, uv);\n"
				"  colour = vec4(t.rgb * 0.58, t.a * uAlpha);\n"
				"}\n";
			const auto compile = [](GLenum type, const char* source) {
				const GLuint shader = glCreateShader(type);
				glShaderSource(shader, 1, &source, nullptr);
				glCompileShader(shader);
				return shader;
			};
			const GLuint vs = compile(GL_VERTEX_SHADER, vertex), fs = compile(GL_FRAGMENT_SHADER, fragment);
			program = glCreateProgram();
			glAttachShader(program, vs);
			glAttachShader(program, fs);
			glLinkProgram(program);
			glDeleteShader(vs);
			glDeleteShader(fs);
			GLint linked = GL_FALSE;
			glGetProgramiv(program, GL_LINK_STATUS, &linked);
			if (!linked)
			{
				std::fprintf(stderr, "No se pudo compilar la pantalla del movil.\n");
				glDeleteProgram(program);
				program = 0;
				failed = true;
				return;
			}
			glGenVertexArrays(1, &vao);
		}

		GLint previousProgram = 0, previousVao = 0, previousUnit = 0, previousTexture = 0;
		GLint sourceRgb = 0, destinationRgb = 0, sourceAlpha = 0, destinationAlpha = 0;
		GLboolean depthWrite = GL_TRUE;
		const GLboolean blend = glIsEnabled(GL_BLEND), culling = glIsEnabled(GL_CULL_FACE);
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &previousUnit);
		glGetIntegerv(GL_BLEND_SRC_RGB, &sourceRgb);
		glGetIntegerv(GL_BLEND_DST_RGB, &destinationRgb);
		glGetIntegerv(GL_BLEND_SRC_ALPHA, &sourceAlpha);
		glGetIntegerv(GL_BLEND_DST_ALPHA, &destinationAlpha);
		glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
		glActiveTexture(GL_TEXTURE0);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);

		glEnable(GL_BLEND);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
		glDisable(GL_CULL_FACE);
		glDepthMask(GL_FALSE);
		glUseProgram(program);
		const glm::mat4 transform = viewProjection * model;
		glUniformMatrix4fv(glGetUniformLocation(program, "uTransform"), 1, GL_FALSE, glm::value_ptr(transform));
		glUniform1f(glGetUniformLocation(program, "uAlpha"), alpha);
		glUniform1i(glGetUniformLocation(program, "uScreen"), 0);
		glBindTexture(GL_TEXTURE_2D, texture);
		glBindVertexArray(vao);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

		glBindVertexArray(static_cast<GLuint>(previousVao));
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
		glActiveTexture(static_cast<GLenum>(previousUnit));
		glUseProgram(static_cast<GLuint>(previousProgram));
		glBlendFuncSeparate(sourceRgb, destinationRgb, sourceAlpha, destinationAlpha);
		glDepthMask(depthWrite);
		if (!blend) glDisable(GL_BLEND);
		if (culling) glEnable(GL_CULL_FACE);
	}
}
