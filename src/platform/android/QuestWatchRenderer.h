#pragma once

// Draws the wrist watch body (src/vr/VrWatchModel.h). Its screen is a QuestHud canvas drawn on top.

#include <GLES3/gl3.h>
#include <glm/glm.hpp>

namespace entornvgi::platform::android {

class QuestWatchRenderer {
public:
	QuestWatchRenderer() = default;
	~QuestWatchRenderer() = default;   // GL objects go with Shutdown(), while the context is current
	QuestWatchRenderer(const QuestWatchRenderer&) = delete;
	QuestWatchRenderer& operator=(const QuestWatchRenderer&) = delete;

	[[nodiscard]] bool Initialize();   // needs the EGL context current; uploads the mesh once
	void Shutdown();
	// `world`: rigid watch-to-render-world transform. Writes depth, like the hands.
	void Draw(const glm::mat4& viewProjection, const glm::mat4& world);

private:
	GLuint program_{}, vao_{}, vertexBuffer_{};
	GLint mvpLocation_{-1}, modelLocation_{-1};
	GLsizei vertexCount_{};
};

} // namespace entornvgi::platform::android
