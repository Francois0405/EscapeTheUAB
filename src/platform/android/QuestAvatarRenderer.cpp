#include "src/platform/android/QuestAvatarRenderer.h"

#include "src/networking/replication/NetGameLogic.h"

#include <android/log.h>

namespace entornvgi::platform::android {

namespace {
constexpr const char* kVertex = R"(#version 300 es
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
uniform mat4 viewProjection;
out vec4 vColor;
void main() { vColor = color; gl_Position = viewProjection * vec4(position, 1.0); }
)";
constexpr const char* kFragment = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 fragColor;
void main() { fragColor = vColor; }
)";

GLuint Compile(GLenum type, const char* source)
{
	const GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint ok = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok) { glDeleteShader(shader); return 0; }
	return shader;
}
} // namespace

bool QuestAvatarRenderer::EnsureResources()
{
	if (program_ != 0) return true;
	if (failed_) return false;
	const GLuint vertex = Compile(GL_VERTEX_SHADER, kVertex), fragment = Compile(GL_FRAGMENT_SHADER, kFragment);
	if (!vertex || !fragment) { failed_ = true; if (vertex) glDeleteShader(vertex); if (fragment) glDeleteShader(fragment); return false; }
	program_ = glCreateProgram();
	glAttachShader(program_, vertex);
	glAttachShader(program_, fragment);
	glLinkProgram(program_);
	glDeleteShader(vertex);
	glDeleteShader(fragment);
	GLint linked = 0;
	glGetProgramiv(program_, GL_LINK_STATUS, &linked);
	if (!linked) { glDeleteProgram(program_); program_ = 0; failed_ = true; return false; }
	viewProjectionLocation_ = glGetUniformLocation(program_, "viewProjection");
	glGenVertexArrays(1, &vao_);
	glGenBuffers(1, &vbo_);
	glBindVertexArray(vao_);
	glBindBuffer(GL_ARRAY_BUFFER, vbo_);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(0));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
	glBindVertexArray(0);
	return true;
}

void QuestAvatarRenderer::Draw(const glm::mat4& viewProjection, const std::vector<net::PoseEntry>& remotes,
	const std::function<glm::vec3(const glm::vec3&)>& gameToRender)
{
	if (remotes.empty() || !gameToRender || !EnsureResources()) return;
	static const glm::vec4 colors[] = {{0.2f, 1.0f, 0.9f, 1}, {1.0f, 0.6f, 0.1f, 1}, {1.0f, 0.3f, 0.8f, 1}, {0.7f, 1.0f, 0.2f, 1}};
	std::vector<float> vertices;
	for (const net::PoseEntry& pose : remotes) netgame::BuildAvatar(vertices, pose, colors[pose.peer % 4]);
	for (std::size_t i = 0; i + 6 < vertices.size(); i += 7) {
		const glm::vec3 p = gameToRender(glm::vec3(vertices[i], vertices[i + 1], vertices[i + 2]));
		vertices[i] = p.x; vertices[i + 1] = p.y; vertices[i + 2] = p.z;
	}
	if (vertices.empty()) return;
	glUseProgram(program_);
	glUniformMatrix4fv(viewProjectionLocation_, 1, GL_FALSE, &viewProjection[0][0]);
	glBindVertexArray(vao_);
	glBindBuffer(GL_ARRAY_BUFFER, vbo_);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)), vertices.data(), GL_DYNAMIC_DRAW);
	glEnable(GL_DEPTH_TEST);
	glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(vertices.size() / 7));
	glBindVertexArray(0);
}

void QuestAvatarRenderer::Release()
{
	if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
	if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
	if (program_) { glDeleteProgram(program_); program_ = 0; }
}

} // namespace entornvgi::platform::android
