#pragma once

#include <GLES3/gl3.h>
#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace net { struct PoseEntry; }

namespace entornvgi::platform::android {

// Draws the remote players with the same wire avatar as desktop (netgame::BuildAvatar): head box with a gaze
// line, torso and two hands. Only presentation; the geometry and the interpolated poses are the shared ones.
class QuestAvatarRenderer {
public:
	~QuestAvatarRenderer() { Release(); }
	// `gameToRender` maps a game-space position into the render world used by the scene (Y-up OpenXR world).
	void Draw(const glm::mat4& viewProjection, const std::vector<net::PoseEntry>& remotes,
		const std::function<glm::vec3(const glm::vec3&)>& gameToRender);
	void Release();

private:
	bool EnsureResources();
	GLuint program_{0}, vao_{0}, vbo_{0};
	GLint viewProjectionLocation_{-1};
	bool failed_{false};
};

} // namespace entornvgi::platform::android
