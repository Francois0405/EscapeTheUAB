#pragma once

#include "src/scene/SceneLoader.h"
#include "src/animation/GlbAnimatedObjects.h"
#include "src/platform/android/QuestPerf.h"

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace physics { class PhysicsScene; }

namespace entornvgi::platform::android {

class QuestSceneRenderer {
public:
	~QuestSceneRenderer();
	QuestSceneRenderer();
	QuestSceneRenderer(const QuestSceneRenderer&) = delete;
	QuestSceneRenderer& operator=(const QuestSceneRenderer&) = delete;

	[[nodiscard]] bool Load(const std::filesystem::path& scenePath, std::string& error);
	void Update(float deltaSeconds);
	// `projection`/`view` (OpenXR view, Y-up) let the shared phong_shdrML path draw; without them, or with the
	// selector off, the original Quest shader is used.
	void Draw(const glm::mat4& viewProjection, const ::physics::PhysicsScene* physicsScene = nullptr,
		const glm::mat4* projection = nullptr, const glm::mat4* view = nullptr);
	// Selects the shared desktop shader (phong_shdrML). Ignored if it failed to compile/link.
	void SetSharedShader(bool enabled) { sharedShader_ = enabled; }
	[[nodiscard]] bool SharedShaderAvailable() const;
	[[nodiscard]] bool SharedShaderActive() const { return sharedShader_ && SharedShaderAvailable(); }
	void Release();
	[[nodiscard]] bool IsLoaded() const { return loaded_; }
	[[nodiscard]] RenderCounters& Counters() { return counters_; }
	[[nodiscard]] uint64_t TextureBytes() const;
	[[nodiscard]] std::size_t ObjectCount() const { return scene_.objetos.size() + animated_.objetos.size(); }
	[[nodiscard]] const SceneSpawn& Spawn() const { return scene_.spawn; }
	[[nodiscard]] const SceneData& Scene() const { return scene_; }
	[[nodiscard]] SceneData& SceneForGameplay() { return scene_; }
	[[nodiscard]] std::string SceneName() const { return scenePath_.stem().string(); }
	[[nodiscard]] const glb::AnimatedScene& AnimatedScene() const { return animated_; }
	[[nodiscard]] glb::AnimatedScene& AnimatedSceneForGameplay() { return animated_; }
	[[nodiscard]] glm::vec3 GameDirectionToXr(const glm::vec3& direction) const;
	[[nodiscard]] glm::vec3 XrDirectionToGame(const glm::vec3& direction) const;
	[[nodiscard]] glm::vec3 XrPositionToGame(const glm::vec3& position) const;
	[[nodiscard]] glm::vec3 GamePositionToXr(const glm::vec3& position) const;

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
	SceneData scene_;
	glb::AnimatedScene animated_;
	std::filesystem::path scenePath_;
	glm::mat4 gameToXr_{1.0f};
	bool loaded_{};
	bool sharedShader_{};
	void DrawShared(const glm::mat4& projection, const glm::mat4& view, const ::physics::PhysicsScene* physicsScene);
	RenderCounters counters_{};
};

} // namespace entornvgi::platform::android
