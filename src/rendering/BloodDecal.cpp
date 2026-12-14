#include "framework.h"
#include "src/rendering/BloodDecal.h"
#include "src/rendering/RenderMetrics.h"
#include "src/rendering/WindowGlassPass.h"

namespace rendering
{
	namespace
	{
		GLuint program = 0, vao = 0, vbo = 0;
<<<<<<< HEAD
		GLint uMvp = -1, uTexture = -1, uOpacity = -1, uInk = -1;
=======
		GLint uMvp = -1, uTexture = -1, uOpacity = -1, uShade = -1;
>>>>>>> integration/presentation-prep

		const char* kVertex = R"(#version 330 core
layout(location = 0) in vec2 aPos;
uniform mat4 uMvp;
out vec2 vUv;
void main() {
	vUv = aPos * 0.5 + 0.5;
	gl_Position = uMvp * vec4(aPos, 0.0, 1.0);
})";

		const char* kFragment = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uTexture;
uniform float uOpacity;
<<<<<<< HEAD
uniform int uInk;
=======
uniform float uShade;
>>>>>>> integration/presentation-prep
out vec4 FragColor;
void main() {
	vec4 t = texture(uTexture, vUv);
	// Sin iluminacion: se oscurece un poco para que no destaque en la penumbra del laboratorio.
<<<<<<< HEAD
	float a = uInk != 0 ? clamp(1.0 - min(t.r, min(t.g, t.b)), 0.0, 1.0) : t.a;
	FragColor = vec4(t.rgb * 0.62, a * uOpacity);
=======
	FragColor = vec4(t.rgb * uShade, t.a * uOpacity);
>>>>>>> integration/presentation-prep
})";

		GLuint Compile(GLenum type, const char* source)
		{
			const GLuint shader = glCreateShader(type);
			glShaderSource(shader, 1, &source, nullptr);
			glCompileShader(shader);
			GLint ok = GL_FALSE;
			glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
			if (ok != GL_TRUE) { glDeleteShader(shader); return 0; }
			return shader;
		}

		bool EnsureResources()
		{
			if (program != 0) return true;
			const GLuint vs = Compile(GL_VERTEX_SHADER, kVertex);
			const GLuint fs = Compile(GL_FRAGMENT_SHADER, kFragment);
			if (vs == 0 || fs == 0) { glDeleteShader(vs); glDeleteShader(fs); return false; }
			const GLuint linked = glCreateProgram();
			glAttachShader(linked, vs);
			glAttachShader(linked, fs);
			glLinkProgram(linked);
			glDeleteShader(vs);
			glDeleteShader(fs);
			GLint ok = GL_FALSE;
			glGetProgramiv(linked, GL_LINK_STATUS, &ok);
			if (ok != GL_TRUE) { glDeleteProgram(linked); return false; }
			program = linked;
			uMvp = glGetUniformLocation(program, "uMvp");
			uTexture = glGetUniformLocation(program, "uTexture");
			uOpacity = glGetUniformLocation(program, "uOpacity");
<<<<<<< HEAD
			uInk = glGetUniformLocation(program, "uInk");
=======
			uShade = glGetUniformLocation(program, "uShade");
>>>>>>> integration/presentation-prep

			const float quad[] = { -1.f, -1.f, 1.f, -1.f, 1.f, 1.f, -1.f, -1.f, 1.f, 1.f, -1.f, 1.f };
			glGenVertexArrays(1, &vao);
			glGenBuffers(1, &vbo);
			glBindVertexArray(vao);
			glBindBuffer(GL_ARRAY_BUFFER, vbo);
			glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
			glBindVertexArray(0);
			glBindBuffer(GL_ARRAY_BUFFER, 0);
			return true;
		}
	}

	void DrawBloodDecals(const glm::mat4& projection, const glm::mat4& view, const std::vector<BloodDecalDraw>& decals)
	{
		bool any = false;
		for (const auto& d : decals) any = any || (d.texture != 0 && d.opacity > 0.002f);
		if (!any || !EnsureResources()) return;

		GLint previousProgram = 0, previousVao = 0, previousTexture = 0, previousActive = 0;
		GLboolean offsetFill = glIsEnabled(GL_POLYGON_OFFSET_FILL);
		GLfloat offsetFactor = 0.0f, offsetUnits = 0.0f;
		GLint depthFunc = GL_LESS;
		glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
		glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
		glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVao);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActive);
		glActiveTexture(GL_TEXTURE0);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
		glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &offsetFactor);
		glGetFloatv(GL_POLYGON_OFFSET_UNITS, &offsetUnits);
		{
			WindowGlassPass state;   // blend alfa, lee profundidad sin escribirla, sin culling; restaura al salir
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(-2.0f, -2.0f);
			glDepthFunc(GL_LEQUAL);   // la mancha se dibuja sobre el codigo, a la misma profundidad
			glUseProgram(program);
			glBindVertexArray(vao);
			glUniform1i(uTexture, 0);
			const glm::mat4 viewProjection = projection * view;
			for (const auto& d : decals)
			{
				if (d.texture == 0 || d.opacity <= 0.002f) continue;
				const glm::mat4 mvp = viewProjection * d.model;
				glUniformMatrix4fv(uMvp, 1, GL_FALSE, &mvp[0][0]);
				glUniform1i(uInk, d.inkMask ? 1 : 0);
				glUniform1f(uOpacity, d.opacity > 1.0f ? 1.0f : d.opacity);
				glUniform1f(uShade, d.shade);
				glBindTexture(GL_TEXTURE_2D, d.texture);
				glDrawArrays(GL_TRIANGLES, 0, 6);
			}
		}
		glDepthFunc(static_cast<GLenum>(depthFunc));
		glPolygonOffset(offsetFactor, offsetUnits);
		if (!offsetFill) glDisable(GL_POLYGON_OFFSET_FILL);
		glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
		glActiveTexture(static_cast<GLenum>(previousActive));
		glBindVertexArray(static_cast<GLuint>(previousVao));
		glUseProgram(static_cast<GLuint>(previousProgram));
	}

	void ReleaseBloodDecals()
	{
		if (vbo != 0) glDeleteBuffers(1, &vbo);
		if (vao != 0) glDeleteVertexArrays(1, &vao);
		if (program != 0) glDeleteProgram(program);
		vbo = vao = program = 0;
	}
}
