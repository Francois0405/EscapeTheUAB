#pragma once
#include <array>

#include "src/scene/SceneLoader.h"
#include "src/vr/VrSpaceTransforms.h"
#include <glm/gtc/quaternion.hpp>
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
	// The mark layout is precomputed from the shared scene. The local pose only
	// selects which already-authored marks are nearby; it never replans directions.
	// `toExit`: tras recoger el vaso solo se guia hacia la salida del laberinto.
	void SetBloodNavigation(bool active, const glm::vec3& playerGamePosition, bool toExit = false);
	void UpdateMenuStorm(bool titleVisible, double deltaSeconds);
	void PrepareHeadlamp(const vr::space::RigPose& head, bool active, const ::physics::PhysicsScene* physicsScene);
	// One shared world-space dust batch per stereo frame; opaque depth hides it in both eyes.
	void PrepareDust(const glm::vec3& headXr, float seconds, int budget);
	void DrawDust(const glm::mat4& viewProjection);
	void DrawVictoryFx(const glm::mat4& projection, const glm::mat4& view);   // V7.6
	void SetAtmosphereExposure(float exposure) { atmosphereExposure_ = exposure; }
	// `projection`/`view` (OpenXR view, Y-up) let the shared phong_shdrML path draw; without them, or with the
	// selector off, the original Quest shader is used.
	void Draw(const glm::mat4& viewProjection, const ::physics::PhysicsScene* physicsScene = nullptr,
		const glm::mat4* projection = nullptr, const glm::mat4* view = nullptr);
	// Selects the shared desktop shader (phong_shdrML). Ignored if it failed to compile/link.
	void SetSharedShader(bool enabled) { sharedShader_ = enabled; }
	// Hirity presentation from the shared HiritiAnimator: face variant (0-12) and visual gaze. Only has an effect
	// when the opt-in local face set was packaged; otherwise the original Hiriti.obj is drawn.
	void SetHirityPresentation(int faceVariant, float gazeWeight, const glm::quat& gazeRotation)
	{ hirityFace_ = faceVariant; hirityGazeWeight_ = gazeWeight; hirityGaze_ = gazeRotation; }
	// End-of-night shot: draws Hirity in front of the given view (game space), over the world,
	// with one pose for both eyes. Nothing in the scene or physics moves.
	void SetHirityApparition(const glm::mat4& viewGame, float time);
	void SetHirityScare(const glm::mat4& viewGame, float time);   // same slot, «behind you» lunge
	void ClearHirityApparition() { hirityApparition_ = false; }
	// Hidden-piece help: warm outline and lamp on the pieces still to find (scene indices, -1 = none).
	void SetPieceHelp(float strength, const std::array<int, 2>& objects);
	void SetExitHighlight(float boost);   // local help towards the classroom exit (0..1)
	[[nodiscard]] bool HirityFacesLoaded() const { return hirityFacesLoaded_; }
	[[nodiscard]] bool SharedShaderAvailable() const;
	[[nodiscard]] bool SharedShaderActive() const { return sharedShader_ && SharedShaderAvailable(); }
	void Release();
	[[nodiscard]] bool IsLoaded() const { return loaded_; }
	[[nodiscard]] RenderCounters& Counters() { return counters_; }
	[[nodiscard]] const RenderCounters& ShadowCounters() const { return shadowCounters_; }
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
	float atmosphereExposure_{1.0f};
	int hirityFace_{10};
	float hirityGazeWeight_{0.0f};
	glm::quat hirityGaze_{1.0f, 0.0f, 0.0f, 0.0f};
	bool hirityFacesLoaded_{};
	float pieceHelp_{};
	std::array<int, 2> pieceHelpObjects_{-1, -1};
	void PlaceHirity(const glm::mat4& viewGame, float time, bool scare);
	bool hirityApparition_{};
	glm::mat4 hirityApparitionMatrix_{1.0f};
	void DrawShared(const glm::mat4& projection, const glm::mat4& view, const ::physics::PhysicsScene* physicsScene);
	RenderCounters counters_{}, shadowCounters_{};
};

} // namespace entornvgi::platform::android
