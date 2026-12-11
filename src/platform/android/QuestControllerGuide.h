#pragma once

#include <GLES3/gl3.h>
#include <glm/glm.hpp>

#include <array>

namespace entornvgi::platform::android {

// Small original, depth-tested Touch Plus-like controller models for the first-run
// tutorial. No external model or texture is required.
class QuestControllerGuide {
public:
	~QuestControllerGuide() { Release(); }
	void Draw(const glm::mat4& viewProjection, const std::array<glm::mat4, 2>& controllerWorld,
		const std::array<bool, 2>& tracked, int step);
	void Release();

private:
	bool EnsureResources();
	GLuint program_{}, vao_{}, vbo_{};
	GLint viewProjectionLocation_{-1};
	bool failed_{};
};

} // namespace entornvgi::platform::android
