#include "src/platform/android/QuestWatchRenderer.h"

#include "src/vr/VrWatchModel.h"

#include <android/log.h>

#include <cstddef>

namespace entornvgi::platform::android {
namespace {

constexpr char kTag[] = "EntornVGI_quest";

// Same fixed key light as the hands, so the watch belongs to them. color.a keeps the screen glass
// visible in the dark; nothing here lights the room.
constexpr char kVertexSource[] = R"(#version 300 es
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec4 aColor;
uniform mat4 uMvp;
uniform mat3 uModel;
out vec3 vColor;
void main() {
    vec3 n = normalize(uModel * aNormal);
    float light = 0.55 + 0.45 * max(dot(n, normalize(vec3(-0.3, 0.7, 0.6))), 0.0);
    vColor = aColor.rgb * mix(light, 1.0, aColor.a);
    gl_Position = uMvp * vec4(aPosition, 1.0);
})";
constexpr char kFragmentSource[] = R"(#version 300 es
precision mediump float;
in vec3 vColor;
out vec4 outColor;
void main() { outColor = vec4(vColor, 1.0); })";

GLuint Compile(GLenum type, const char* source)
{
	const GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint compiled = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (compiled == GL_TRUE) return shader;
	char message[512]{};
	glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
	__android_log_print(ANDROID_LOG_ERROR, kTag, "Quest watch shader: %s", message);
	glDeleteShader(shader);
	return 0;
}

} // namespace

bool QuestWatchRenderer::Initialize()
{
	Shutdown();
	const GLuint vertex = Compile(GL_VERTEX_SHADER, kVertexSource);
	const GLuint fragment = Compile(GL_FRAGMENT_SHADER, kFragmentSource);
	if (!vertex || !fragment) {
		if (vertex) glDeleteShader(vertex);
		if (fragment) glDeleteShader(fragment);
		return false;
	}
	program_ = glCreateProgram();
	glAttachShader(program_, vertex);
	glAttachShader(program_, fragment);
	glLinkProgram(program_);
	glDeleteShader(vertex);
	glDeleteShader(fragment);
	GLint linked = GL_FALSE;
	glGetProgramiv(program_, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) { Shutdown(); return false; }
	mvpLocation_ = glGetUniformLocation(program_, "uMvp");
	modelLocation_ = glGetUniformLocation(program_, "uModel");

	const auto mesh = vr::watch::BuildMesh();
	vertexCount_ = static_cast<GLsizei>(mesh.size());
	glGenVertexArrays(1, &vao_);
	glGenBuffers(1, &vertexBuffer_);
	glBindVertexArray(vao_);
	glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.size() * sizeof(vr::watch::Vertex)), mesh.data(), GL_STATIC_DRAW);
	const auto attribute = [](GLuint index, GLint size, std::size_t offset) {
		glEnableVertexAttribArray(index);
		glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(vr::watch::Vertex), reinterpret_cast<void*>(offset));
	};
	attribute(0, 3, offsetof(vr::watch::Vertex, position));
	attribute(1, 3, offsetof(vr::watch::Vertex, normal));
	attribute(2, 4, offsetof(vr::watch::Vertex, color));
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest watch mesh: %d vertices, %d triangles", vertexCount_, vertexCount_ / 3);
	return true;
}

void QuestWatchRenderer::Draw(const glm::mat4& viewProjection, const glm::mat4& world)
{
	if (!program_ || !vertexCount_) return;
	const glm::mat4 mvp = viewProjection * world;
	const glm::mat3 model(world);
	glEnable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glUseProgram(program_);
	glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, &mvp[0][0]);
	glUniformMatrix3fv(modelLocation_, 1, GL_FALSE, &model[0][0]);
	glBindVertexArray(vao_);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount_);
	glBindVertexArray(0);
	glUseProgram(0);
}

void QuestWatchRenderer::Shutdown()
{
	if (vertexBuffer_) glDeleteBuffers(1, &vertexBuffer_);
	if (vao_) glDeleteVertexArrays(1, &vao_);
	if (program_) glDeleteProgram(program_);
	program_ = vao_ = vertexBuffer_ = 0;
	mvpLocation_ = modelLocation_ = -1;
	vertexCount_ = 0;
}

} // namespace entornvgi::platform::android
