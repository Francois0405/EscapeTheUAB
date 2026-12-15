#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES

#include <android/log.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>
#include "src/platform/android/QuestAssets.h"
#include "src/platform/android/QuestHandRenderer.h"
#include "src/platform/android/QuestWatchRenderer.h"
#include "src/platform/android/QuestAvatarRenderer.h"
#include "src/platform/android/QuestSceneRenderer.h"
#include "src/rendering/ServerActivity.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/vr/VrInputState.h"
#include "src/vr/QuestComfort.h"
#include "src/vr/VrSpaceTransforms.h"
#include "src/vr/QuestHeadlamp.h"
#include "src/vr/VrMenuLayout.h"
#include "src/vr/VrMenuSpace.h"
#include "src/vr/VrTitleCorridor.h"
#include "src/vr/VrWatch.h"
#include "src/vr/VrWristDevices.h"
#include "src/vr/VrWatchModel.h"
#include "src/vr/VrImmersiveUi.h"
#include "src/vr/VrSprint.h"
#include "src/vr/QuestAtmosphere.h"
#include "src/vr/QuestAudioPreferences.h"
#include "src/gameplay/player/VrMovement.h"
#include "src/gameplay/interaction/InteractionRuntime.h"
#include "src/gameplay/inventory/KeyInventory.h"
#include "src/platform/android/PlatformPaths.h"
#include "src/platform/android/QuestPerf.h"
#include "src/platform/SystemUsageMetrics.h"
#include "src/platform/android/QuestHud.h"
#include "src/audio/AudioManager.h"
#include "src/audio/EnvironmentAudio.h"
#include "src/audio/ServerRoomHaptics.h"
#include "src/audio/SubtitleManager.h"
#include "src/app/update/UpdateCheck.h"
#include "src/gameplay/player/Teleport.h"
#include "src/vr/HeadWallGuard.h"
#include "src/vr/QuestControlsPanel.h"
#include "src/vr/VrMenuModel.h"
#include "src/ui/RuntimeUiLogic.h"
#include <android/native_activity.h>
#include <sys/system_properties.h>
#include "src/gameplay/hirity/HiritiRuntime.h"
#include "src/gameplay/hirity/HiritiDirector.h"
#include "src/gameplay/hirity/BehindScare.h"
#include "src/gameplay/interaction/Tutorial.h"
#include <unistd.h>
#include <random>
#include "src/gameplay/interaction/ThrowCharge.h"
#include "src/gameplay/interaction/InteractionQueries.h"
#include "src/gameplay/slidingPuzzle/slidingPuzzleObj.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"
#include "src/gameplay/chemicalPuzzle/chemicalPuzzleObj.h"
#include "src/gameplay/broomPuzzle/BroomPuzzleObj.h"
#include "src/gameplay/run/RunClock.h"
#include "src/rendering/NightApparition.h"
#include "src/gameplay/interaction/Plaques.h"
#include "src/gameplay/story/Notes.h"
#include "src/rendering/FinalSequenceVisuals.h"
#include "src/rendering/AccentSurfaces.h"
#include <filesystem>
#include "src/gameplay/sanity/Sanity.h"
#include "src/physics/PhysicsScene.h"
#include "src/animation/GlbAnimatedObjects.h"
#include "src/networking/session/NetworkSessionRuntime.h"
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <enet/enet.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr char kLogTag[] = "EntornVGI_quest";
constexpr XrViewConfigurationType kViewConfiguration = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr float kNearPlane = 0.05f;
constexpr float kFarPlane = 100.0f;

struct QuestInputFrame {
	vr::input::Stick move;
	bool moveActive{}, turnActive{};
	float turnStickX{}, turnStickY{};
	vr::input::ButtonEdges leftStickClick, rightStickClick, leftMenu, rightA, rightB;
	vr::input::ButtonEdges leftTrigger, rightTrigger, leftGrip, rightGrip;
	bool leftTriggerActive{}, rightTriggerActive{}, leftGripActive{}, rightGripActive{};
	XrPosef aimPose[2]{};
	bool aimTracked[2]{};
};

void Log(int priority, const char* message)
{
	__android_log_write(priority, kLogTag, message);
}

void LogXrFailure(const char* operation, XrResult result, XrInstance instance = XR_NULL_HANDLE)
{
	char resultName[XR_MAX_RESULT_STRING_SIZE] = "unknown XR result";
	if (instance != XR_NULL_HANDLE) {
		xrResultToString(instance, result, resultName);
	}
	__android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s failed: %s (%d)", operation, resultName, result);
}

void CheckXr(XrResult result, const char* operation, XrInstance instance = XR_NULL_HANDLE)
{
	if (XR_FAILED(result)) {
		LogXrFailure(operation, result, instance);
		throw std::runtime_error(operation);
	}
}

struct Mat4 {
	std::array<float, 16> values{};
	float* data() { return values.data(); }
	const float* data() const { return values.data(); }
	float& at(int row, int column) { return values[static_cast<std::size_t>(column * 4 + row)]; }
	float at(int row, int column) const { return values[static_cast<std::size_t>(column * 4 + row)]; }
};

Mat4 Identity()
{
	Mat4 matrix;
	matrix.at(0, 0) = matrix.at(1, 1) = matrix.at(2, 2) = matrix.at(3, 3) = 1.0f;
	return matrix;
}

Mat4 Multiply(const Mat4& a, const Mat4& b)
{
	Mat4 result;
	for (int row = 0; row < 4; ++row) {
		for (int column = 0; column < 4; ++column) {
			for (int k = 0; k < 4; ++k) result.at(row, column) += a.at(row, k) * b.at(k, column);
		}
	}
	return result;
}

Mat4 ViewFromPose(const XrPosef& pose)
{
	const float x = pose.orientation.x;
	const float y = pose.orientation.y;
	const float z = pose.orientation.z;
	const float w = pose.orientation.w;
	Mat4 rotation = Identity();
	rotation.at(0, 0) = 1.0f - 2.0f * (y * y + z * z);
	rotation.at(0, 1) = 2.0f * (x * y - z * w);
	rotation.at(0, 2) = 2.0f * (x * z + y * w);
	rotation.at(1, 0) = 2.0f * (x * y + z * w);
	rotation.at(1, 1) = 1.0f - 2.0f * (x * x + z * z);
	rotation.at(1, 2) = 2.0f * (y * z - x * w);
	rotation.at(2, 0) = 2.0f * (x * z - y * w);
	rotation.at(2, 1) = 2.0f * (y * z + x * w);
	rotation.at(2, 2) = 1.0f - 2.0f * (x * x + y * y);
	Mat4 view = Identity();
	for (int row = 0; row < 3; ++row) {
		for (int column = 0; column < 3; ++column) view.at(row, column) = rotation.at(column, row);
	}
	const float position[3]{pose.position.x, pose.position.y, pose.position.z};
	for (int row = 0; row < 3; ++row) {
		for (int k = 0; k < 3; ++k) view.at(row, 3) -= view.at(row, k) * position[k];
	}
	return view;
}

XrPosef WithVirtualOrigin(XrPosef pose, const vr::space::VirtualOriginTransform& origin,
	const glm::vec3& playerOffset)
{
	const vr::space::RigPose raw{
		glm::vec3(pose.position.x, pose.position.y, pose.position.z),
		glm::quat(pose.orientation.w, pose.orientation.x, pose.orientation.y, pose.orientation.z)};
	const vr::space::RigPose virtualPose = vr::space::ApplyVirtualOrigin(raw, origin, playerOffset);
	pose.position = {virtualPose.position.x, virtualPose.position.y, virtualPose.position.z};
	pose.orientation = {virtualPose.orientation.x, virtualPose.orientation.y, virtualPose.orientation.z, virtualPose.orientation.w};
	return pose;
}

Mat4 ProjectionFromFov(const XrFovf& fov)
{
	const float left = std::tan(fov.angleLeft);
	const float right = std::tan(fov.angleRight);
	const float down = std::tan(fov.angleDown);
	const float up = std::tan(fov.angleUp);
	Mat4 projection;
	projection.at(0, 0) = 2.0f / (right - left);
	projection.at(1, 1) = 2.0f / (up - down);
	projection.at(0, 2) = (right + left) / (right - left);
	projection.at(1, 2) = (up + down) / (up - down);
	projection.at(2, 2) = -(kFarPlane + kNearPlane) / (kFarPlane - kNearPlane);
	projection.at(2, 3) = -(2.0f * kFarPlane * kNearPlane) / (kFarPlane - kNearPlane);
	projection.at(3, 2) = -1.0f;
	return projection;
}

glm::mat4 ToGlm(const Mat4& matrix)
{
	glm::mat4 result(1.0f);
	for (int row = 0; row < 4; ++row)
		for (int column = 0; column < 4; ++column)
			result[column][row] = matrix.at(row, column);
	return result;
}

GLuint CompileShader(GLenum type, const char* source)
{
	const GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint compiled = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (compiled == GL_TRUE) return shader;
	std::array<char, 1024> log{};
	glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
	__android_log_print(ANDROID_LOG_ERROR, kLogTag, "XR cube shader compilation failed: %s", log.data());
	glDeleteShader(shader);
	return 0;
}

constexpr char kVertexShader[] = R"(
#version 300 es
layout(location = 0) in vec3 aPosition;
uniform mat4 uMvp;
out vec3 vColor;
void main() {
    gl_Position = uMvp * vec4(aPosition * 0.24, 1.0);
    vColor = aPosition * 0.5 + 0.5;
})";

constexpr char kFragmentShader[] = R"(
#version 300 es
precision mediump float;
in vec3 vColor;
out vec4 outColor;
void main() { outColor = vec4(vColor, 1.0); }
)";

constexpr std::array<GLfloat, 108> kCubeVertices{
	-1,-1, 1,  1,-1, 1,  1, 1, 1,  -1,-1, 1,  1, 1, 1,  -1, 1, 1,
	 1,-1,-1, -1,-1,-1, -1, 1,-1,   1,-1,-1, -1, 1,-1,  1, 1,-1,
	-1,-1,-1, -1,-1, 1, -1, 1, 1,  -1,-1,-1, -1, 1, 1, -1, 1,-1,
	 1,-1, 1,  1,-1,-1,  1, 1,-1,   1,-1, 1,  1, 1,-1,  1, 1, 1,
	-1, 1, 1,  1, 1, 1,  1, 1,-1,  -1, 1, 1,  1, 1,-1, -1, 1,-1,
	-1,-1,-1,  1,-1,-1,  1,-1, 1,  -1,-1,-1,  1,-1, 1, -1,-1, 1
};

class QuestOpenXr {
public:
	~QuestOpenXr() { Shutdown(); }

	void Initialize(android_app* app)
	{
		app_ = app;
		LoadTurnSettings(entornvgi::platform::android::InternalFilesPath(*app));
		LoadMenuPrefs(entornvgi::platform::android::InternalFilesPath(*app));
		tutorialPath_ = entornvgi::platform::android::InternalFilesPath(*app) + "/vr_tutorial.ini";
		{ std::ifstream tutorialFile(tutorialPath_); std::string line; while (std::getline(tutorialFile, line)) if (line.rfind("done=1", 0) == 0) tutorialDone_ = true; }
		InitializeLoader(app);
		CreateInstance(app);
		CreateSystem();
		CreateGraphics();
		CreateSession();
		CreateControllerPoseActions();
		CreateViewsAndSwapchain();
		CreateReferenceSpace();
		CreateCubeResources();
		Log(ANDROID_LOG_INFO, "OpenXR initialization complete; waiting for session READY");
	}

	void PollEvents(bool& shouldExit)
	{
		XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
		while (xrPollEvent(instance_, &event) == XR_SUCCESS) {
			if (event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
				const auto* changed = reinterpret_cast<const XrEventDataSessionStateChanged*>(&event);
				sessionState_ = changed->state;
				if (sessionState_ != XR_SESSION_STATE_FOCUSED) {
					// Do not attribute OS/OpenXR suspension time to the next active frame.
					perfLastFrameStart_ = {};
					perfPrevSample_ = {};
					if (!audioReady_) audioInitAttempted_ = false;
					environmentAudio_.Suspend(audio_);
					if (audioReady_) audio_.stopSound("sanity_heartbeat");
					lastDisplayTime_ = 0;
					watchDelta_.Reset();
					watchAlertSeconds_ = 0.0;
					if (hourChimeReady_) audio_.stopSound("night_hour");
					NeutralizeInput();
					headOrientationValid_ = false;
				}
				__android_log_print(ANDROID_LOG_INFO, kLogTag, "OpenXR session state: %d", sessionState_);
				if (sessionState_ == XR_SESSION_STATE_READY && !sessionRunning_) {
					XrSessionBeginInfo beginInfo{XR_TYPE_SESSION_BEGIN_INFO};
					beginInfo.primaryViewConfigurationType = kViewConfiguration;
					CheckXr(xrBeginSession(session_, &beginInfo), "xrBeginSession", instance_);
					sessionRunning_ = true;
					if (!handRenderer_.IsAvailable() && !handRenderer_.Initialize(instance_, systemId_, session_,
						handTrackingExtensionsEnabled_, simultaneousHandsExtensionEnabled_))
						Log(ANDROID_LOG_INFO, "Meta hand mesh tracking is unavailable; controller actions continue normally");
					handRenderer_.ResumeSimultaneousTracking();
					Log(ANDROID_LOG_INFO, "OpenXR session began");
				} else if (sessionState_ == XR_SESSION_STATE_STOPPING && sessionRunning_) {
					handRenderer_.PauseSimultaneousTracking();
					CheckXr(xrEndSession(session_), "xrEndSession", instance_);
					sessionRunning_ = false;
					Log(ANDROID_LOG_INFO, "OpenXR session ended for lifecycle transition");
				} else if (sessionState_ == XR_SESSION_STATE_EXITING || sessionState_ == XR_SESSION_STATE_LOSS_PENDING) {
				shouldExit = true;
				}
			}
			event = {XR_TYPE_EVENT_DATA_BUFFER};
		}
	}

	bool IsSessionRunning() const { return sessionRunning_; }
	const QuestInputFrame& Input() const { return input_; }
	void SetAssetRoot(const std::string& root) { assetRoot_ = root; }

	// Hiriti and the ambient layer use the desktop paths ("assets/audio/..."): the staged bundle keeps that layout.
	void StartAudio()
	{
		if (audioReady_ || audioInitAttempted_ || assetRoot_.empty() ||
			sessionState_ != XR_SESSION_STATE_FOCUSED) return;
		audioInitAttempted_ = true; // one attempt per focus acquisition; never retry every frame
		if (chdir(assetRoot_.c_str()) != 0) { Log(ANDROID_LOG_WARN, "Quest audio: could not enter the asset root"); return; }
		audioReady_ = audio_.init(false, assetRoot_ + "/assets/audio");
		ApplyAudioPrefs();
		if (audioReady_) {
			const bool heartbeat = audio_.loadSound("sanity_heartbeat", "assets/audio/sanity/heartbeat.wav", false, false);
			__android_log_print(ANDROID_LOG_INFO, kLogTag, "Quest audio: heartbeat=%s master=%.2f voices=%.2f",
				heartbeat ? "ready" : "missing", masterVolume_, voiceVolume_);
				hourChimeReady_ = audio_.loadSound("night_hour", "assets/audio/sfx/hourly_chime.wav", false, false);
			std::string error;
			if (subtitles_.LoadFile("assets/subtitles/hirity.json", error)) {
				audio_.setPlaybackListener([this](const std::string& path, unsigned int playback, float) { subtitles_.OnPlay(path, playback); });
				char line[96]; std::snprintf(line, sizeof(line), "Subtitles: shared catalogue loaded (%zu lines)", subtitles_.LineCount());
				Log(ANDROID_LOG_INFO, line);
			} else Log(ANDROID_LOG_WARN, ("Subtitles: catalogue not loaded: " + error).c_str());
		}
		Log(ANDROID_LOG_INFO, audioReady_ ? "Quest audio ready (shared AudioManager / miniaudio)" : "Quest audio unavailable; Hiriti plays silently");
	}

	bool LoadSceneBundle(const std::string& scenePath, std::string& error)
	{
		return sceneRenderer_.Load(scenePath, error);
	}

	bool InitializeGameplay(std::string& error)
	{
		const SceneData& scene = sceneRenderer_.Scene();
		if (!scene.spawn.presente) { error = "The Quest scene has no playerSpawn."; return false; }
		physicsScene_ = std::make_unique<physics::PhysicsScene>(physicsWorld_);
		if (!physicsScene_->Create(scene.objetos, sceneRenderer_.AnimatedScene(), scene.animados, error)) {
			physicsScene_.reset();
			return false;
		}
		InitializeSlidingPuzzle();
		InitializeBroomPuzzle();
		InitializeChemicalPuzzle(true);
		glm::vec3 feet, groundNormal;
		if (!physicsWorld_.ValidatePlayerSpawn(scene.spawn.pies, feet, groundNormal, error)) {
			slidingPuzzle_.reset();
			chemicalPuzzle_.reset();
			physicsScene_->ClearBodies();
			return false;
		}
		(void)groundNormal;
		if (!physicsWorld_.CreatePlayerBody(feet)) {
			error = "Bullet could not create the Quest player capsule.";
			slidingPuzzle_.reset();
			chemicalPuzzle_.reset();
			physicsScene_->ClearBodies();
			return false;
		}
		spawnFeet_ = feet;
		StartAudio();  // initialize only once the real headset session is focused
		gameplayReady_ = true;
		spawnHeadingAligned_ = false;
		headWallGuard_.Reset();
		titleMode_ = true;
		menu_.OpenTitle();
		menuBlocking_ = menuReplace_ = true;
		RefreshUpdateNotice();
		watchDelta_.Reset();
		watchAlertSeconds_ = 0.0;
		sanity_.Reset();
		storyJournal_.Reset();
		behindScare_.Reset();
		plaques_.Reset();
		openNote_ = -1;
		storyDoorOpened_ = false;
		++storyGeneration_;
		CreateNetworkContext();
		__android_log_print(ANDROID_LOG_INFO, kLogTag, "Quest shared Bullet gameplay ready: %d scene colliders, spawn (%.2f, %.2f, %.2f)",
			physicsScene_->BodyCount(), feet.x, feet.y, feet.z);
		return true;
	}

	// A finished match is replayed inside the app: leave the session and rebuild the authored world.
	void RestartRun()
	{
		StopNetwork();
		if (!gameplayReady_ || !physicsScene_) return;
		physicsScene_->ReleaseGrab();
		for (auto& door : sceneRenderer_.AnimatedSceneForGameplay().objetos) {
			if (!door.modelo) continue;
			door.pose = glb::CreateRestPose(*door.modelo);
			const float duration = door.reproductor.duracion;
			door.reproductor = {};
			door.reproductor.duracion = duration;
			door.estado = glb::DoorState::Closed;
		}
		slidingPuzzle_.reset();
		broomPuzzle_.reset();
		chemicalPuzzle_.reset();
		physicsWorld_.RemovePlayerBody();
		physicsScene_->ClearBodies();
		std::string error;
		const auto& scene = sceneRenderer_.SceneForGameplay();
		auto replacement = std::make_unique<physics::PhysicsScene>(physicsWorld_);
		if (!replacement->Create(scene.objetos, sceneRenderer_.AnimatedSceneForGameplay(), scene.animados, error, true)) {
			Log(ANDROID_LOG_ERROR, ("Quest restart: physics could not be rebuilt: " + error).c_str());
			return;
		}
		physicsScene_ = std::move(replacement);
		InitializeSlidingPuzzle();
		InitializeBroomPuzzle();
		InitializeChemicalPuzzle(true);
		if (!physicsWorld_.CreatePlayerBody(spawnFeet_)) Log(ANDROID_LOG_ERROR, "Quest restart: player capsule could not be created");
		runClock_ = {};
		keyInventory_.Reset();
		hiritiAnimator_.Reset();
		hiritiDirector_.ResetBehaviour();
		hiritiDirector_.ResetHorror();
		hiritiDirector_.ResetFaceSequence();
		hiritiDirector_.ConsumeAnomalyEvents();
		horrorKeyRequested_ = false;
		hiritiIndex_ = -2;
		hiritiHasLast_ = false;
		sanity_.Reset();
		storyJournal_.Reset();
		behindScare_.Reset();
		plaques_.Reset();
		openNote_ = -1;
		storyDoorOpened_ = false;
		++storyGeneration_;
		pieceHelp_.Reset();
		exitHint_.Reset();
		chemistryHelp_.Reset();
		serverDread_ = 0.0f;
		endingFadeOut_ = 0.0f;
		endingViewSet_ = false;
		endingMusicStarted_ = false;
		puzzleCodeEntryOpen_ = puzzleCodePending_ = false;
		puzzleCodeMessage_.clear();
		doorNotice_.clear();
		interactionTarget_ = {};
		hintTarget_ = {};
		throwChargeActive_ = false;
		throwChargeSeconds_ = 0.0f;
		teleportAiming_ = false;
		teleportArcXr_.clear();
		spawnHeadingAligned_ = false;
		headWallGuard_.Reset();
		missionNew_ = false;
		missionHint_.clear();
		puzzleNotice_.clear(); puzzleCardCue_.clear(); puzzleNoticeUntil_ = 0.0; puzzle2StateKnown_ = false; puzzle2CardSeenSeconds_ = 0.0f; puzzle3StateKnown_ = false;
		puzzle2Highlight_ = 0.0f; puzzle2HighlightObjects_ = {-1, -1};
		keycardObjectIndex_ = televisionObjectIndex_ = -2;
		// V7.2: a new match starts from the authored spawn, not from where the previous one ended.
		virtualOrigin_ = {};
		virtualYawRadians_ = 0.0f;
		spawnPlaced_ = false;
		sprintState_ = {};
		watchDelta_.Reset();
		watchAlertSeconds_ = 0.0;
		watchLit_ = false;
		puzzleCodeDigit_ = 0;
		puzzleCodePreviousFailures_ = 0;
		puzzleCodeRepeatSeconds_ = 0.0f;
		subtitles_.ResetDialogue();
		subtitles_.Clear();
		if (audioReady_) {
			audio_.stopAllOneShots();
			audio_.stopSound("sanity_heartbeat");
			audio_.resetMusicCursor();
		}
		Log(ANDROID_LOG_INFO, "Quest: new run, world rebuilt");
	}

	void StartNetwork(const netgame::NetworkConfig& config)
	{
		if (runClock_.Finished()) RestartRun();
		if (!networkContext_) {
			Log(ANDROID_LOG_WARN, "Quest network session requested before shared gameplay was ready");
			return;
		}
		netgame::session::StartSession(*networkContext_, config);
	}

	void StopNetwork()
	{
		if (networkContext_) netgame::session::StopSession(*networkContext_);
		hiritiDirector_.AbortHorror();
	}

	std::size_t SceneObjectCount() const { return sceneRenderer_.ObjectCount(); }

	void RenderFrame()
	{
		namespace perf = entornvgi::platform::android;
		const auto frameStart = perf::PerfClock::now();
		if (perfLastFrameStart_ != perf::PerfClock::time_point{})
			{
			const double period = perf::MsBetween(perfLastFrameStart_, frameStart);
			perfPeriod_.Add(period); sessionStats_.Add(period);
			if (period > 20.8) ++perfMissed_;
			if (period > 18.0 && perfSpikeLogs_ < 400) {
				++perfSpikeLogs_;
				const perf::FrameSample& f = perfPrevSample_;
				char line[360];
				std::snprintf(line, sizeof(line),
					"Quest SPIKE: period %.1f ms | prev frame wait %.1f sim %.1f render %.1f end %.1f gpu %.1f | poll %.1f hands %.1f anim %.1f interact %.1f physics %.1f net %.1f | draws %u | yaw %.0f deg turning=%d",
					period, f.wait, f.sim, f.render, f.end, f.gpu, f.poll, f.hands, f.anim, f.interact, f.physics, f.net, f.draws,
					virtualYawRadians_ * 57.29578, input_.turnActive && std::abs(input_.turnStickX) > 0.15f ? 1 : 0);
				Log(ANDROID_LOG_WARN, line);
			}
		}
		perfLastFrameStart_ = frameStart;
		XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
		XrFrameState frameState{XR_TYPE_FRAME_STATE};
		CheckXr(xrWaitFrame(session_, &waitInfo, &frameState), "xrWaitFrame", instance_);
		const auto afterWait = perf::PerfClock::now();
		perfWait_.Add(perf::MsBetween(frameStart, afterWait));
		XrFrameBeginInfo beginInfo{XR_TYPE_FRAME_BEGIN_INFO};
		CheckXr(xrBeginFrame(session_, &beginInfo), "xrBeginFrame", instance_);
		auto lap = perf::PerfClock::now();
		auto mark = [&](perf::PerfSeries& series) { const auto now = perf::PerfClock::now(); const double ms = perf::MsBetween(lap, now); series.Add(ms); lap = now; return ms; };
		perf::FrameSample sample;
		ApplyRecenter();   // before ANY pose is sampled, so hands, eyes and network poses share one space
		headOrientationValid_ = false;  // never reuse a pose from a prior frame or a non-rendering frame
		lastViewStateFlags_ = 0;
		PollControllerPoses(frameState.predictedDisplayTime);
		sample.poll = mark(perfPoll_);
		handRenderer_.Update(frameState.predictedDisplayTime, appSpace_);
		sample.hands = mark(perfHands_);
		float deltaSeconds = 0.0f;
		if (lastDisplayTime_ != 0 && frameState.predictedDisplayTime > lastDisplayTime_)
			deltaSeconds = static_cast<float>(frameState.predictedDisplayTime - lastDisplayTime_) / 1'000'000'000.0f;
		lastDisplayTime_ = frameState.predictedDisplayTime;
		const double rawRunDeltaSeconds = deltaSeconds;
		deltaSeconds = std::min(deltaSeconds, 0.1f);

		std::array<XrCompositionLayerProjectionView, 2> projectionViews{};
		XrCompositionLayerProjection projectionLayer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
		const XrCompositionLayerBaseHeader* layers[1]{};
		uint32_t layerCount = 0;
		std::array<XrView, 2> gameViews{{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}};
		bool viewsLocated = false;
		if (frameState.shouldRender) {
			XrViewState viewState{XR_TYPE_VIEW_STATE};
			XrViewLocateInfo locateInfo{XR_TYPE_VIEW_LOCATE_INFO};
			locateInfo.viewConfigurationType = kViewConfiguration;
			locateInfo.displayTime = frameState.predictedDisplayTime;
			locateInfo.space = appSpace_;
			std::array<XrView, 2> views{{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}};
			uint32_t viewCount = 0;
			CheckXr(xrLocateViews(session_, &locateInfo, &viewState, static_cast<uint32_t>(views.size()), &viewCount, views.data()), "xrLocateViews", instance_);
			lastViewStateFlags_ = viewState.viewStateFlags;
			const bool positionValid = (viewState.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) != 0;
			const bool orientationValid = (viewState.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) != 0;
			if (vr::space::HasValidViewTracking(positionValid, orientationValid, viewCount,
				static_cast<uint32_t>(views.size()))) {
				bool finiteViews = true;
				for (const XrView& view : views) {
					const glm::vec3 position(view.pose.position.x, view.pose.position.y, view.pose.position.z);
					const glm::quat orientation(view.pose.orientation.w, view.pose.orientation.x,
						view.pose.orientation.y, view.pose.orientation.z);
					finiteViews = finiteViews && vr::space::IsUsablePose(position, orientation);
				}
				if (!finiteViews) {
					Log(ANDROID_LOG_WARN, "OpenXR view pose rejected: non-finite or degenerate position/orientation");
				} else {
					gameViews = views;  // raw tracking poses; the virtual rig is applied once, in RenderViews
					lastGameHeadPose_ = views[0].pose;
					lastGameHeadPose_.position = {
						(gameViews[0].pose.position.x + gameViews[1].pose.position.x) * 0.5f,
						(gameViews[0].pose.position.y + gameViews[1].pose.position.y) * 0.5f,
						(gameViews[0].pose.position.z + gameViews[1].pose.position.z) * 0.5f};
					headOrientationValid_ = true;
					viewsLocated = true;
				}
			}
		}
		if (!titleMode_ && !spawnPlaced_ && gameplayReady_ && headOrientationValid_ && sessionState_ == XR_SESSION_STATE_FOCUSED) {
			const auto& p = lastGameHeadPose_;
			const vr::space::RigPose raw{{p.position.x, p.position.y, p.position.z}, {p.orientation.w, p.orientation.x, p.orientation.y, p.orientation.z}};
			spawnHeadingAligned_ = vr::space::AlignSpawnHeading(virtualOrigin_, raw);
			const auto head = vr::space::ApplyVirtualOrigin(raw, virtualOrigin_, glm::vec3(0));
			virtualOrigin_.translation -= glm::vec3(head.position.x, comfort_.seated ? head.position.y : 0.0f, head.position.z);
			spawnPlaced_ = true;
		}
		// The initial heading is aligned once, after valid stereo tracking and gameplay startup.
		if (!titleMode_ && !spawnHeadingAligned_ && gameplayReady_ && headOrientationValid_ && sessionState_ == XR_SESSION_STATE_FOCUSED) {
			const auto& p = lastGameHeadPose_;
			spawnHeadingAligned_ = vr::space::AlignSpawnHeading(virtualOrigin_,
				{{p.position.x, p.position.y, p.position.z}, {p.orientation.w, p.orientation.x, p.orientation.y, p.orientation.z}});
			if (spawnHeadingAligned_) Log(ANDROID_LOG_INFO, "Quest spawn heading aligned with scene lookDirection");
		}
		UpdateVirtualHeadDerivedState();
		// Visual only: a hand beyond a solid wall is not drawn; interaction is already refused by HandBeyondWall.
		for (std::size_t side = 0; side < 2; ++side)
			handRenderer_.SetSuppressed(side, gameplayReady_ && !titleMode_ && headOrientationValid_ && input_.aimTracked[side] && HandBeyondWall(static_cast<int>(side)));
		if (viewsLocated && !hudTried_) {
			hudTried_ = true;
			if (!hud_.Initialize()) Log(ANDROID_LOG_WARN, "Quest HUD unavailable");
			if (!watchRenderer_.Initialize()) Log(ANDROID_LOG_WARN, "Quest watch unavailable");
		}
		UpdateMenu(deltaSeconds);  // menu rays/anchors now use this frame's located head pose
		sceneRenderer_.UpdateMenuStorm(titleMode_ && titleRigReady_ && headOrientationValid_ &&
			sessionState_ == XR_SESSION_STATE_FOCUSED, deltaSeconds);
		const bool pauseSim = menuBlocking_ && !networkGame_.IsOnline();
		const bool sessionAllowsPlay = !networkGame_.IsClient() ||
			(networkGame_.HasSessionPhase() && networkGame_.CurrentSessionPhase() == netgame::SessionPhase::Active &&
				networkGame_.AuthoritativeRunRunning());
		const bool runActive = gameplayReady_ && !titleMode_ && !menuBlocking_ && headOrientationValid_ &&
			sessionState_ == XR_SESSION_STATE_FOCUSED && sessionAllowsPlay;
		const bool sharedHostRunning = networkGame_.IsHosting() && gameplayReady_ && !titleMode_ &&
			sessionState_ == XR_SESSION_STATE_FOCUSED &&
			networkGame_.CurrentSessionPhase() == netgame::SessionPhase::Active;
		const bool clockActive = runActive || sharedHostRunning;
		const double runDeltaSeconds = watchDelta_.Step(rawRunDeltaSeconds, clockActive);
		const int previousHour = runClock_.NightHour();
		runClock_.Advance(runDeltaSeconds, clockActive &&
			(!networkGame_.IsClient() || !networkGame_.HasAuthoritativeRunClock()), !networkGame_.IsClient());
		if (networkGame_.IsHosting() && runClock_.Finished() &&
			networkGame_.CurrentSessionPhase() != netgame::SessionPhase::Finished)
			networkGame_.PublishSessionPhase(netgame::SessionPhase::Finished);
		rendering::server_activity::SetTime(runClock_.Elapsed());
		{
			// V7.5: water-at-the-servers sequence, driven only by the shared run clock; the player's view never moves.
			const double finalTime = runClock_.FinalSequenceTime();
			rendering::final_sequence::Apply(finalTime, runClock_.Result() == game::run::Outcome::Escaped, runClock_.Elapsed(), runClock_.FinalSequenceSerial());
			if (finalTime >= 0.0 && rendering::final_sequence::Current().impactRack < 0)
				rendering::final_sequence::SetImpactFromScene(sceneRenderer_.SceneForGameplay().objetos);
			const auto cues = finalCueTracker_.Advance(finalTime);
			if (cues.splash && audioReady_)
				audio_.playOneShot("assets/audio/sfx/final_short_circuit.wav", audio_.editorSettings().effects);
			if (cues.hirityReact) hiritiAnimator_.ReactFace(1, 2.6f);
		}
		// HIRITY_CORRUPTION_V9: temporary Hirity reaction; the permanent progression only follows runClock_.
		if (!runActive) infectionActivity_.Reset();
		const int anomalyEvents = hiritiDirector_.ConsumeAnomalyEvents();
		if (runActive) infectionActivity_.Update(static_cast<float>(runDeltaSeconds), hiritySpeaking_, anomalyEvents);
		rendering::infection::SetActivity(infectionActivity_.Value());
		watchAlertSeconds_ = std::max(0.0, watchAlertSeconds_ - runDeltaSeconds);
		if (const int hour = vr::watch::CrossedHour(previousHour, runClock_.NightHour()); hour != 0) {
			watchAlertSeconds_ = 2.8;
			if (watchSound_ && hourChimeReady_) audio_.playSound("night_hour", 0.70f);
			if (watchHaptic_ && controllerPoseValid_[0]) PulseHaptic(0.32f, 0.12f, true);
		}
		if (!runActive && watchAlertSeconds_ > 0.0) {
			if (hourChimeReady_) audio_.stopSound("night_hour");
			watchAlertSeconds_ = 0.0;
		}
		if (!runActive || runClock_.Finished()) serverDread_ = 0.0f;
		if (runActive && !runClock_.Finished()) {
			const auto room = audio::ServerRoomFromScene(sceneRenderer_.Scene().objetos, sceneRenderer_.AnimatedScene());
			// Match desktop exposure and the room's authored floor/ceiling bounds:
			// head tracking may place the headset above the room ceiling plane.
			const glm::vec3 playerFeet = physicsWorld_.PlayerFeetPosition();
			const bool inCore = room && audio::server::Contains(*room, playerFeet.x,
				playerFeet.y, playerFeet.z);
			float nearestRack = std::numeric_limits<float>::max();
			for (const auto& object : sceneRenderer_.Scene().objetos) if (rendering::server_activity::IsRack(object.id))
				nearestRack = std::min(nearestRack, glm::length(glm::vec2(playerFeet.x - object.position.x,
					playerFeet.y - object.position.y)));
			serverDread_ = audio::server::ApproachDread(serverDread_,
				room ? audio::server::Dread(*room, playerFeet, nearestRack) : 0.0f, true, static_cast<float>(runDeltaSeconds));
			const float serverHaptic = room ? audio::server::HapticLevel(*room, playerFeet, nearestRack,
				static_cast<float>(runClock_.Elapsed()), watchHaptic_) : 0.0f;
			if (serverHaptic > 0.0f) {
				serverHapticPulseSeconds_ += static_cast<float>(runDeltaSeconds);
				if (serverHapticPulseSeconds_ >= 0.32f) {
					const float amplitude = 0.07f + 0.12f * serverHaptic;
					PulseHaptic(amplitude, 0.055f, false);
					PulseHaptic(amplitude, 0.055f, true);
					serverHapticPulseSeconds_ = 0.0f;
				}
			} else serverHapticPulseSeconds_ = 0.0f;
			sanity_.UpdateCoreExposure(static_cast<float>(runDeltaSeconds), inCore);
			const float multiplier = audio::server::ExposureMultiplier(inCore, static_cast<float>(runClock_.Elapsed()));
			if (sanity_.Update(static_cast<float>(runDeltaSeconds), multiplier) && audioReady_)
				audio_.playSound("sanity_heartbeat", sanity_.HeartbeatVolume() * (hiritySpeaking_ ? 0.42f : 1.0f));
		} else {
			serverHapticPulseSeconds_ = 0.0f;
			if (sanity_.HeartbeatActive() && audioReady_) audio_.stopSound("sanity_heartbeat");
			sanity_.SuspendHeartbeat();
		}
		{
			const bool canTurn = runActive && input_.turnActive && fadePhase_ == FadePhase::None && !teleportAiming_;
			const bool snapMode = comfort_.turn.mode == vr::input::TurnMode::Snap;
			const float requestedTurn = vr::input::UpdateTurn(snapTurnState_, comfort_.turn,
				canTurn, input_.turnStickX, deltaSeconds);
			const float snapYaw = snapFade_.Step(canTurn && snapMode, snapMode ? requestedTurn : 0.0f, deltaSeconds);
			const float turnApplied = snapMode ? snapYaw : (snapFade_.Busy() ? 0.0f : requestedTurn);
			if (headOrientationValid_ && turnApplied != 0.0f) {
				const glm::vec3 rawHead(lastGameHeadPose_.position.x, lastGameHeadPose_.position.y, lastGameHeadPose_.position.z);
				vr::space::ApplyVirtualTurn(virtualOrigin_, rawHead, turnApplied);
				virtualYawRadians_ += turnApplied;
				UpdateVirtualHeadDerivedState();
			}
			TraceTurn(menuBlocking_ ? 0.0f : input_.turnStickX, turnApplied, deltaSeconds);
			const float stickMove = runActive && input_.moveActive && comfort_.locomotion == vr::input::LocomotionMode::Continuous ? std::min(1.0f, std::hypot(input_.move.x, input_.move.y)) : 0.0f;
			// Snap uses its own brief binocular fade; only continuous turning drives the motion vignette.
			const float angularVelocity = comfort_.turn.mode == vr::input::TurnMode::Smooth && deltaSeconds > 0.0f ? turnApplied / deltaSeconds : 0.0f;
			vr::input::UpdateVignette(vignette_, comfort_.vignette, vr::input::ArtificialMotion01(stickMove, angularVelocity), deltaSeconds);
		}
		lap = perf::PerfClock::now();
		if (!pauseSim) sceneRenderer_.Update(deltaSeconds);
		UpdateExitHint(deltaSeconds, !pauseSim && sessionState_ == XR_SESSION_STATE_FOCUSED && !menuBlocking_);
		UpdatePuzzle2Feedback(pauseSim ? 0.0f : deltaSeconds);
		UpdatePieceHelp(deltaSeconds, !pauseSim && sessionState_ == XR_SESSION_STATE_FOCUSED && !menuBlocking_ &&
			headOrientationValid_);
		UpdateChemistryHelp(deltaSeconds, !pauseSim && sessionState_ == XR_SESSION_STATE_FOCUSED && !menuBlocking_);
		sample.anim = mark(perfAnim_);
		if (!menuBlocking_ && !RunOver()) UpdateControllerInteraction(deltaSeconds); else {
			pointerValid_ = false; throwChargeActive_ = false; throwChargeSeconds_ = 0.0f;
			// A grip released while the menu is up must still release the object (host or LAN client path included).
			if (gameplayReady_ && physicsScene_ && !input_.rightGrip.down) ReleaseHeldObject();
		}
		sample.interact = mark(perfInteract_);
		if (!shaderApplied_ && gameplayReady_) {
			shaderApplied_ = true;
			char shaderProperty[PROP_VALUE_MAX] = {};
			if (__system_property_get("debug.escapetheuab.shader", shaderProperty) > 0) shaderMode_ = shaderProperty[0] == '1' ? 1 : 0;   // measurement aid
			sceneRenderer_.SetSharedShader(shaderMode_ == 1);
			sceneRenderer_.SetAtmosphereExposure(vr::atmosphere::Exposure(exposureLevel_));
			Log(ANDROID_LOG_INFO, shaderMode_ == 1 ? "Scene shader: desktop full-resolution requested (profiling)" : "Scene shader: Quest atmosphere, full resolution, no pixelation");
		}
		if (comfort_.seated && !autoRecentered_ && headOrientationValid_ && gameplayReady_) { autoRecentered_ = true; recenterRequested_ = true; }
		UpdateTeleport(deltaSeconds);
		UpdateHud(deltaSeconds);
		if (!pauseSim) UpdateHirity(deltaSeconds);
		UpdateDefeatEnding(deltaSeconds);
		UpdateBehindScare(deltaSeconds);
		UpdateSubtitles();
		if (menuVisibility_ <= 0.001f) BuildSubtitleCanvas();
		UpdateStoryPanels();
		UpdateGameplay(deltaSeconds, lastGameHeadOrientation_, pauseSim);
		sample.physics = mark(perfPhysics_);
		if (networkContext_) {
			networkTimeSeconds_ += deltaSeconds;
			if (networkGame_.IsHosting()) {
				const auto elapsedMs = static_cast<uint32_t>(std::clamp(runClock_.Elapsed() * 1000.0, 0.0, 4294967.0));
				networkGame_.PublishRunClock(elapsedMs, runClock_.Running(), runClock_.Finished(), static_cast<uint8_t>(runClock_.Result()));
			}
			netgame::session::UpdateSession(*networkContext_, networkTimeSeconds_, gameplayReady_);
			if (networkGame_.IsHosting()) {
				std::vector<netgame::NetworkGame::WaterEscapeRequest> requests;
				networkGame_.TakeWaterEscapeRequests(requests);
				for (const auto& request : requests) {
					if (!runClock_.Running() || runClock_.Result() != game::run::Outcome::None ||
						networkGame_.CurrentSessionPhase() != netgame::SessionPhase::Active) break;
					game::interaction::ValidateRemoteWaterEscape(MakeInteractionContext(), request);
				}
			}
			if (networkGame_.IsClient()) {
				netgame::SessionPhase phase;
				if (networkGame_.TakeSessionPhase(phase) && phase != netgame::SessionPhase::Waiting && titleMode_) {
					// The join is made from the Multiplayer page: left open, it kept walking, turning and
					// interaction blocked for the whole session.
					if (menu_.IsOpen()) { menu_.Close(); OnMenuClosed(); }
					BeginPlay();
				}
				netgame::RunClockState snapshot;
				if (networkGame_.TakeRunClock(snapshot))
					runClock_.ApplyAuthority(snapshot.elapsedMs / 1000.0, (snapshot.flags & 1) != 0,
						(snapshot.flags & 2) != 0, static_cast<game::run::Outcome>((snapshot.flags >> 2) & 3));
			}
		}
		if (gameplayReady_ && physicsScene_) {
			auto interactionContext = MakeInteractionContext();
			game::interaction::UpdateSlidingPuzzleNetwork(interactionContext);
			if (slidingPuzzle_) slidingPuzzle_->actualizar(pauseSim ? 0.0f : deltaSeconds);
		}
		std::vector<uint8_t> sanityEvents;
		networkGame_.TakePuzzleSanityPulses(sanityEvents);
		for (uint8_t puzzleId : sanityEvents) if (puzzleId == 1 || puzzleId == 2 || puzzleId == 3)
			sanity_.TriggerPuzzleEffect(0.28f + 0.22f * sanity_.Insanity(), 4.0f);
		UpdateNetworkBroomPuzzle(static_cast<float>(runDeltaSeconds), runActive, sharedHostRunning);
		// V7.5: the glass becomes a mission item as soon as somebody grabs it (host/offline); everyone sees it replicated.
		if (broomPuzzle_ && gameplayReady_ && physicsScene_) {
			game::interaction::UpdateWaterStorage(MakeInteractionContext());
			if (broomPuzzle_->vasoGuardado() && !waterStoredAnnounced_) {
				plaques_.Push({game::plaques::Kind::Completed, "Vaso de agua obtenido"});
				PulseHaptic();
			}
			waterStoredAnnounced_ = broomPuzzle_ && broomPuzzle_->vasoGuardado();
		}
		// V7.5: the code is written in the journal once the stain is clean (also for late joiners: clean state is replicated).
		if (broomPuzzle_ && broomPuzzle_->manchaLimpia() && storyJournal_.Add(game::story::kCodeNote)) {
			plaques_.Push({game::plaques::Kind::Note, game::story::kNotes[game::story::kCodeNote].title});
			PulseHaptic();
		}
		UpdateNetworkChemicalPuzzle();
		sceneRenderer_.SetAtmosphereExposure(std::clamp(
			vr::atmosphere::Exposure(exposureLevel_) * (1.0f - 0.025f * sanity_.Exposure()) + 0.045f * sanity_.PuzzleEffect(), 0.8f, 1.15f));
		UpdateNetworkHirity();
		const bool environmentActive = gameplayReady_ && audioReady_ && headOrientationValid_ &&
			sessionState_ == XR_SESSION_STATE_FOCUSED && !pauseSim && !menuBlocking_;
		if (audioReady_ && runClock_.Finished() && !endingMusicStarted_) {
			endingMusicStarted_ = true;
			audio_.finishMusic();
		}
		if (audioReady_) audio_.setMenuMusic(titleMode_ && sessionState_ == XR_SESSION_STATE_FOCUSED);
		audio_.updateMusic();
		audio_.updateHirityDucking(hiritySpeaking_ || behindScare_.Visible() || hiritiDirector_.HorrorState().tension > 0.2f, deltaSeconds);
		const bool walking = input_.moveActive && comfort_.locomotion == vr::input::LocomotionMode::Continuous &&
			std::hypot(input_.move.x, input_.move.y) > 0.18f;
		environmentAudio_.Update(audio_, sceneRenderer_.AnimatedScene(), deltaSeconds, environmentActive,
			gameplayReady_ && physicsWorld_.IsPlayerGrounded(),
			walking ? (sprintState_.blend > 0.5f ? fps::StepState::Sprint : fps::StepState::Walking) : fps::StepState::Idle,
			gameplayReady_ ? physicsWorld_.PlayerFeetPosition() : glm::vec3(0.0f));
		audio_.updateLampHum(environmentActive ? audio::CeilingLampSources(sceneRenderer_.Scene().objetos) : std::vector<CeilingLampSource>{},
			lastHeadGamePosition_, deltaSeconds, environmentActive);
		audio::UpdateServerAmbience(audio_, sceneRenderer_.Scene().objetos, sceneRenderer_.AnimatedScene(),
			lastHeadGamePosition_, deltaSeconds, environmentActive, static_cast<float>(runClock_.Elapsed()));
		sample.net = mark(perfNet_);
		const auto beforeRender = perf::PerfClock::now();
		perfSim_.Add(perf::MsBetween(afterWait, beforeRender));
		sample.wait = perf::MsBetween(frameStart, afterWait); sample.sim = perf::MsBetween(afterWait, beforeRender);
		if (viewsLocated) {
			RenderViews(frameState.predictedDisplayTime, gameViews, projectionViews);
			menuTransitionFade_ = std::max(0.0f, menuTransitionFade_ - deltaSeconds / 0.24f);
			projectionLayer.space = appSpace_;
			projectionLayer.viewCount = static_cast<uint32_t>(projectionViews.size());
			projectionLayer.views = projectionViews.data();
			layers[0] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projectionLayer);
			layerCount = 1;
			if (!loggedStereo_) {
				Log(ANDROID_LOG_INFO, "OpenXR stereo projection submitted (2 views, head pose located)");
				loggedStereo_ = true;
			}
		}

		const auto afterRender = perf::PerfClock::now();
		perfRender_.Add(perf::MsBetween(beforeRender, afterRender));
		sample.render = perf::MsBetween(beforeRender, afterRender); sample.draws = sceneRenderer_.Counters().drawCalls; sample.gpu = lastGpuMs_;
		XrFrameEndInfo endInfo{XR_TYPE_FRAME_END_INFO};
		endInfo.displayTime = frameState.predictedDisplayTime;
		endInfo.environmentBlendMode = blendMode_;
		endInfo.layerCount = layerCount;
		endInfo.layers = layerCount ? layers : nullptr;
		CheckXr(xrEndFrame(session_, &endInfo), "xrEndFrame", instance_);
		sample.end = perf::MsBetween(afterRender, perf::PerfClock::now());
		perfEnd_.Add(sample.end);
		perfPrevSample_ = sample;
		LogPerfWindow();
	}

	// One line every ~2 s at 72 Hz. cpu = sim + render submission; "missed" counts frame periods
	// above 1.5 x the 13.89 ms budget (a dropped vsync at 72 Hz).
	void LogPerfWindow()
	{
		if (perfPeriod_.count < 144) return;
		const auto& c = sceneRenderer_.Counters();
		const auto& shadow = sceneRenderer_.ShadowCounters();
		double gpuAvg = perfGpu_.Average();
		const double periodAvg = perfPeriod_.Average();
		const double effectiveHz = periodAvg > 0.0 ? 1000.0 / periodAvg : 0.0;
		const glm::vec3 feet = gameplayReady_ ? physicsWorld_.PlayerFeetPosition() : glm::vec3(0.0f);
		const platform::SystemUsageSnapshot& usage = systemUsageSampler_.Update();
		char cpuUsage[16] = "N/D", gpuUsage[16] = "N/D", memoryUsage[16] = "N/D";
		if (usage.cpuAvailable) std::snprintf(cpuUsage, sizeof(cpuUsage), "%.0f%%", usage.cpuPercent);
		if (usage.gpuAvailable) std::snprintf(gpuUsage, sizeof(gpuUsage), "%.0f%%", usage.gpuPercent);
		if (usage.memoryAvailable) std::snprintf(memoryUsage, sizeof(memoryUsage), "%.0f%%", usage.memoryPercent);
		__android_log_print(ANDROID_LOG_INFO, "EntornVGI_quest",
			"Quest perf: frames=%u period avg %.2f ms %.1f Hz max %.2f ms (missed>20.8: %u) | system cpu %s gpu %s ram %s | wait %.2f/%.2f | sim %.2f/%.2f | render-cpu %.2f/%.2f | end %.2f/%.2f | poll %.2f hands %.2f anim %.2f interact %.2f physics %.2f/%.2f net %.2f | gpu %s%.2f/%.2f (n=%u) msaa=%d/%d | tracking=%s flags=0x%llx rawHead=(%.2f,%.2f,%.2f) gameHead=(%.2f,%.2f,%.2f) bulletFeet=(%.2f,%.2f,%.2f) yaw=%.1f | draws=%u tris=%u binds=%u objs=%u | tex %.0f MB | shadow draws=%u tris=%u",
			perfPeriod_.count, periodAvg, effectiveHz, perfPeriod_.max, perfMissed_,
			cpuUsage, gpuUsage, memoryUsage,
			perfWait_.Average(), perfWait_.max, perfSim_.Average(), perfSim_.max,
			perfRender_.Average(), perfRender_.max, perfEnd_.Average(), perfEnd_.max,
			perfPoll_.Average(), perfHands_.Average(), perfAnim_.Average(), perfInteract_.Average(), perfPhysics_.Average(), perfPhysics_.max, perfNet_.Average(),
			gpuTimer_.Available() ? "" : "n/a ", gpuAvg, perfGpu_.max, perfGpu_.count, msaaActiveSamples_, msaaRequestedSamples_,
			headOrientationValid_ ? "valid" : "invalid", static_cast<unsigned long long>(lastViewStateFlags_),
			lastGameHeadPose_.position.x, lastGameHeadPose_.position.y, lastGameHeadPose_.position.z,
			lastHeadGamePosition_.x, lastHeadGamePosition_.y, lastHeadGamePosition_.z,
			feet.x, feet.y, feet.z, virtualYawRadians_ * 57.29578f,
			c.drawCalls, c.triangles, c.textureBinds, c.objectsDrawn,
			static_cast<double>(sceneRenderer_.TextureBytes()) / 1048576.0, shadow.drawCalls, shadow.triangles);
		perfPeriod_.Reset(); perfWait_.Reset(); perfSim_.Reset(); perfRender_.Reset(); perfEnd_.Reset(); perfGpu_.Reset();
		perfPoll_.Reset(); perfHands_.Reset(); perfAnim_.Reset(); perfInteract_.Reset(); perfPhysics_.Reset(); perfNet_.Reset();
		perfMissed_ = 0;
		const auto now = entornvgi::platform::android::PerfClock::now();
		if (perfSessionLogAt_ == entornvgi::platform::android::PerfClock::time_point{}) perfSessionLogAt_ = now;
		if (entornvgi::platform::android::MsBetween(perfSessionLogAt_, now) >= 30000.0) {
			perfSessionLogAt_ = now;
			const auto& st = sessionStats_;
			__android_log_print(ANDROID_LOG_INFO, "EntornVGI_quest",
				"Quest perf session: frames=%zu p50 %.2f p95 %.2f p99 %.2f max %.2f ms | >16.7ms %zu >20.8ms %zu >33ms %zu",
				st.Count(), st.Percentile(0.50), st.Percentile(0.95), st.Percentile(0.99), st.Max(),
				st.CountAbove(16.7), st.CountAbove(20.8), st.CountAbove(33.0));
		}
	}

	void Shutdown()
	{
		StopNetwork();
		networkContext_.reset();
		if (display_ != EGL_NO_DISPLAY && context_ != EGL_NO_CONTEXT) {
			eglMakeCurrent(display_, surface_, surface_, context_);
			physicsWorld_.RemovePlayerBody();
			if (physicsScene_) physicsScene_->ClearBodies();
			handRenderer_.Shutdown();
			watchRenderer_.Shutdown();
			hud_.Shutdown();
			watchScreenBuilt_ = false;
			DestroyMsaaTarget();
			if (audioReady_) { audio_.shutdown(); audioReady_ = false; }
			sceneRenderer_.Release();
			if (vertexArray_) glDeleteVertexArrays(1, &vertexArray_);
			if (vertexBuffer_) glDeleteBuffers(1, &vertexBuffer_);
			if (program_) glDeleteProgram(program_);
			if (framebuffer_) glDeleteFramebuffers(1, &framebuffer_);
			if (depthBuffer_) glDeleteRenderbuffers(1, &depthBuffer_);
			eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		}
		if (swapchain_ != XR_NULL_HANDLE) xrDestroySwapchain(swapchain_);
		if (appSpace_ != XR_NULL_HANDLE) xrDestroySpace(appSpace_);
		if (leftControllerSpace_ != XR_NULL_HANDLE) xrDestroySpace(leftControllerSpace_);
		if (rightControllerSpace_ != XR_NULL_HANDLE) xrDestroySpace(rightControllerSpace_);
		if (leftAimSpace_ != XR_NULL_HANDLE) xrDestroySpace(leftAimSpace_);
		if (rightAimSpace_ != XR_NULL_HANDLE) xrDestroySpace(rightAimSpace_);
		if (rightAAction_ != XR_NULL_HANDLE) xrDestroyAction(rightAAction_);
		if (rightBAction_ != XR_NULL_HANDLE) xrDestroyAction(rightBAction_);
		if (rightHapticAction_ != XR_NULL_HANDLE) xrDestroyAction(rightHapticAction_);
		if (leftHapticAction_ != XR_NULL_HANDLE) xrDestroyAction(leftHapticAction_);
		if (leftMenuAction_ != XR_NULL_HANDLE) xrDestroyAction(leftMenuAction_);
		if (leftStickClickAction_ != XR_NULL_HANDLE) xrDestroyAction(leftStickClickAction_);
		if (rightStickClickAction_ != XR_NULL_HANDLE) xrDestroyAction(rightStickClickAction_);
		if (leftGripAction_ != XR_NULL_HANDLE) xrDestroyAction(leftGripAction_);
		if (rightGripAction_ != XR_NULL_HANDLE) xrDestroyAction(rightGripAction_);
		if (leftTriggerAction_ != XR_NULL_HANDLE) xrDestroyAction(leftTriggerAction_);
		if (rightTriggerAction_ != XR_NULL_HANDLE) xrDestroyAction(rightTriggerAction_);
		if (leftMoveAction_ != XR_NULL_HANDLE) xrDestroyAction(leftMoveAction_);
		if (rightTurnAction_ != XR_NULL_HANDLE) xrDestroyAction(rightTurnAction_);
		if (leftControllerPoseAction_ != XR_NULL_HANDLE) xrDestroyAction(leftControllerPoseAction_);
		if (rightControllerPoseAction_ != XR_NULL_HANDLE) xrDestroyAction(rightControllerPoseAction_);
		if (leftAimAction_ != XR_NULL_HANDLE) xrDestroyAction(leftAimAction_);
		if (rightAimAction_ != XR_NULL_HANDLE) xrDestroyAction(rightAimAction_);
		if (session_ != XR_NULL_HANDLE) {
			if (sessionRunning_) xrEndSession(session_);
			xrDestroySession(session_);
		}
		if (controllerActionSet_ != XR_NULL_HANDLE) xrDestroyActionSet(controllerActionSet_);
		if (instance_ != XR_NULL_HANDLE) xrDestroyInstance(instance_);
		if (display_ != EGL_NO_DISPLAY) {
			if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
			if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
			eglTerminate(display_);
		}
		instance_ = XR_NULL_HANDLE;
		session_ = XR_NULL_HANDLE;
		swapchain_ = XR_NULL_HANDLE;
		appSpace_ = XR_NULL_HANDLE;
		display_ = EGL_NO_DISPLAY;
		surface_ = EGL_NO_SURFACE;
		context_ = EGL_NO_CONTEXT;
	}

private:
	void CreateNetworkContext()
	{
		networkContext_ = std::make_unique<netgame::session::SessionContext>(netgame::session::SessionContext{
			sceneRenderer_.SceneForGameplay().objetos, physicsScene_, physicsWorld_, networkGame_,
			sceneRenderer_.AnimatedSceneForGameplay(), networkDoors_, networkSessionState_,
			[this](net::PoseEntry& pose) { return CaptureQuestNetworkPose(pose); },
			[this] { return lastHeadGamePosition_; },
			[this] { return lastHeadGameForward_; },
			[this] { return physicsWorld_.PlayerFeetPosition(); },
			[this] { return sceneRenderer_.SceneName(); },
			[this](std::string& error, bool authority) { return RebuildQuestPhysics(error, authority); },
			[this] { return gameplayReady_ && sessionState_ == XR_SESSION_STATE_FOCUSED; },
			[this](glm::vec3& origin, glm::vec3& direction) { QuestLookRay(origin, direction); },
			[] { return false; },
			[](const char* event, uint32_t id, net::PeerId peer, net::PeerId owner,
				const glm::vec3& position, const glm::vec3& point, const char* detail)
			{
				__android_log_print(ANDROID_LOG_INFO, kLogTag,
					"Network grab %s id=%u peer=%u owner=%u at=(%.2f,%.2f,%.2f) detail=%s",
					event, id, static_cast<unsigned>(peer), static_cast<unsigned>(owner),
					position.x, position.y, position.z, detail ? detail : "");
			},
			[] {},
			[](float) {}
		});
	}

	bool RebuildQuestPhysics(std::string& error, bool physicsAuthority)
	{
		if (!gameplayReady_) return true;
		const std::optional<SlidingPuzzleObj::State> slidingState = slidingPuzzle_
			? std::optional<SlidingPuzzleObj::State>(slidingPuzzle_->estado()) : std::nullopt;
		const std::optional<BroomPuzzleObj::State> broomState = broomPuzzle_
			? std::optional<BroomPuzzleObj::State>(broomPuzzle_->estado()) : std::nullopt;
		const std::optional<ChemicalPuzzleObj::State> chemicalState = chemicalPuzzle_
			? std::optional<ChemicalPuzzleObj::State>(chemicalPuzzle_->estado()) : std::nullopt;
		auto replacement = std::make_unique<physics::PhysicsScene>(physicsWorld_);
		if (!replacement->Create(sceneRenderer_.SceneForGameplay().objetos,
			sceneRenderer_.AnimatedSceneForGameplay(), sceneRenderer_.SceneForGameplay().animados,
			error, physicsAuthority)) return false;
		slidingPuzzle_.reset();
		broomPuzzle_.reset();
		chemicalPuzzle_.reset();
		physicsScene_ = std::move(replacement);
		InitializeSlidingPuzzle(slidingState);
		InitializeBroomPuzzle();
		if (broomPuzzle_ && broomState && !broomPuzzle_->aplicarEstado(*broomState))
			Log(ANDROID_LOG_WARN, "Quest broom puzzle state could not be restored after physics rebuild");
		InitializeChemicalPuzzle(physicsAuthority);
		if (chemicalPuzzle_ && chemicalState && !chemicalPuzzle_->aplicarEstado(*chemicalState))
			Log(ANDROID_LOG_WARN, "Quest chemical puzzle state could not be restored after physics rebuild");
		return true;
	}

	net::Transform7 NetworkTransformFromQuestPose(XrPosef pose) const
	{
		pose = WithVirtualOrigin(pose, virtualOrigin_, PlayerOffsetXr());
		const glm::vec3 xrPosition(pose.position.x, pose.position.y, pose.position.z);
		const glm::vec3 position = sceneRenderer_.XrPositionToGame(xrPosition);
		const glm::quat xrOrientation(pose.orientation.w, pose.orientation.x, pose.orientation.y, pose.orientation.z);
		const glm::mat3 rotation = glm::mat3_cast(glm::normalize(xrOrientation));
		const glm::vec3 right = glm::normalize(sceneRenderer_.XrDirectionToGame(rotation * glm::vec3(1, 0, 0)));
		const glm::vec3 forward = glm::normalize(sceneRenderer_.XrDirectionToGame(rotation * glm::vec3(0, 0, -1)));
		const glm::vec3 up = glm::normalize(sceneRenderer_.XrDirectionToGame(rotation * glm::vec3(0, 1, 0)));
		return netgame::ToTransform(position, glm::normalize(glm::quat_cast(glm::mat3(right, forward, up))));
	}

	bool CaptureQuestNetworkPose(net::PoseEntry& output) const
	{
		if (!headOrientationValid_ || !input_.aimTracked[0] || !input_.aimTracked[1]) return false;
		output = net::PoseEntry{};
		output.head = NetworkTransformFromQuestPose(lastGameHeadPose_);
		output.leftHand = NetworkTransformFromQuestPose(input_.aimPose[0]);
		output.rightHand = NetworkTransformFromQuestPose(input_.aimPose[1]);
		return netgame::IsValidTransform(output.head) && netgame::IsValidTransform(output.leftHand) &&
			netgame::IsValidTransform(output.rightHand);
	}

	void QuestLookRay(glm::vec3& origin, glm::vec3& direction) const
	{
		if (input_.aimTracked[1]) {
			const XrPosef aim = WithVirtualOrigin(input_.aimPose[1], virtualOrigin_, PlayerOffsetXr());
			origin = sceneRenderer_.XrPositionToGame(glm::vec3(aim.position.x, aim.position.y, aim.position.z));
			const glm::quat orientation(aim.orientation.w, aim.orientation.x, aim.orientation.y, aim.orientation.z);
			direction = sceneRenderer_.XrDirectionToGame(glm::mat3_cast(orientation) * glm::vec3(0, 0, -1));
		} else {
			origin = lastHeadGamePosition_;
			direction = lastHeadGameForward_;
		}
		const float length = glm::length(direction);
		if (length > 1e-5f && std::isfinite(length)) direction /= length;
	}

	void InitializeSlidingPuzzle(const std::optional<SlidingPuzzleObj::State>& restore = std::nullopt)
	{
		slidingPuzzle_.reset();
		if (!physicsScene_) return;
		const auto& objects = sceneRenderer_.SceneForGameplay().objetos;
		const bool hasSlidingPuzzle = std::any_of(objects.begin(), objects.end(),
			[](const SceneObject& object) { return object.puzzle.tipo == physics::PuzzleType::SlidingPuzzle; });
		if (!hasSlidingPuzzle) return;
		slidingPuzzle_ = std::make_unique<SlidingPuzzleObj>(sceneRenderer_.SceneForGameplay().objetos, *physicsScene_);
		std::string error;
		bool initialized = slidingPuzzle_->iniciar(&error);
		if (initialized && restore) initialized = slidingPuzzle_->aplicarEstado(*restore, &error);
		if (!initialized) {
			char details[384];
			std::snprintf(details, sizeof(details),
				"Quest sliding puzzle initialization failed: %s; objects=%zu physicsBodies=%d dynamicEntries=%d role=%s",
				error.c_str(), objects.size(), physicsScene_->BodyCount(), physicsScene_->DynamicCount(),
				networkGame_.IsClient() ? "client/kinematic" : networkGame_.IsHosting() ? "host/authority" : "offline");
			Log(ANDROID_LOG_WARN, details);
			slidingPuzzle_.reset();
		}
	}

	void InitializeChemicalPuzzle(bool physicsAuthority)
	{
		chemicalPuzzle_.reset();
		(void)physicsAuthority; // Clients keep the same logical puzzle over kinematic replica bodies.
		if (!physicsScene_) return;
		auto& objects = sceneRenderer_.SceneForGameplay().objetos;
		const bool hasGlassware = std::any_of(objects.begin(), objects.end(),
			[](const SceneObject& object) {
				return object.id == "obj_Glassware" && object.puzzle.tipo == physics::PuzzleType::chem;
			});
		if (!hasGlassware) return;
		chemicalPuzzle_ = std::make_unique<ChemicalPuzzleObj>(objects, *physicsScene_);
		if (!chemicalPuzzle_->iniciar()) {
			Log(ANDROID_LOG_WARN, "Quest chemical puzzle initialization failed; puzzle remains non-interactive");
			chemicalPuzzle_.reset();
		}
	}

	void InitializeBroomPuzzle()
	{
		broomPuzzle_.reset();
		if (!physicsScene_) return;
		broomPuzzle_ = std::make_unique<BroomPuzzleObj>(sceneRenderer_.SceneForGameplay().objetos, *physicsScene_);
		if (!broomPuzzle_->iniciar()) {
			broomPuzzle_.reset();
			Log(ANDROID_LOG_INFO, "Quest scene has no playable broom puzzle");
		}
	}

	void InitializeLoader(android_app* app)
	{
		PFN_xrInitializeLoaderKHR initializeLoader = nullptr;
		const XrResult lookup = xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", reinterpret_cast<PFN_xrVoidFunction*>(&initializeLoader));
		CheckXr(lookup, "xrGetInstanceProcAddr(xrInitializeLoaderKHR)");
		if (!initializeLoader) throw std::runtime_error("xrInitializeLoaderKHR is unavailable");
		XrLoaderInitInfoAndroidKHR loaderInfo{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
		loaderInfo.applicationVM = app->activity->vm;
		loaderInfo.applicationContext = app->activity->clazz;
		CheckXr(initializeLoader(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loaderInfo)), "xrInitializeLoaderKHR");
		Log(ANDROID_LOG_INFO, "OpenXR Android loader initialized");
	}

	void CreateInstance(android_app* app)
	{
		uint32_t count = 0;
		CheckXr(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr), "xrEnumerateInstanceExtensionProperties");
		std::vector<XrExtensionProperties> available(count, {XR_TYPE_EXTENSION_PROPERTIES});
		CheckXr(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, available.data()), "xrEnumerateInstanceExtensionProperties");
		const auto hasExtension = [&available](const char* name) {
			return std::any_of(available.begin(), available.end(), [name](const XrExtensionProperties& extension) {
				return std::strcmp(extension.extensionName, name) == 0;
			});
		};
		if (!hasExtension(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME) || !hasExtension(XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME)) {
			Log(ANDROID_LOG_ERROR, "OpenXR runtime lacks required Android instance or OpenGL ES extension");
			throw std::runtime_error("required OpenXR extensions unavailable");
		}
		std::vector<const char*> extensions{XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
		handTrackingExtensionsEnabled_ = hasExtension(XR_EXT_HAND_TRACKING_EXTENSION_NAME) &&
			hasExtension(XR_FB_HAND_TRACKING_MESH_EXTENSION_NAME);
		if (handTrackingExtensionsEnabled_) {
			extensions.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
			extensions.push_back(XR_FB_HAND_TRACKING_MESH_EXTENSION_NAME);
			simultaneousHandsExtensionEnabled_ = hasExtension(XR_META_SIMULTANEOUS_HANDS_AND_CONTROLLERS_EXTENSION_NAME);
			if (simultaneousHandsExtensionEnabled_)
				extensions.push_back(XR_META_SIMULTANEOUS_HANDS_AND_CONTROLLERS_EXTENSION_NAME);
		}
		XrInstanceCreateInfoAndroidKHR androidInfo{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
		androidInfo.applicationVM = app->activity->vm;
		androidInfo.applicationActivity = app->activity->clazz;
		XrInstanceCreateInfo createInfo{XR_TYPE_INSTANCE_CREATE_INFO};
		createInfo.next = &androidInfo;
		std::strncpy(createInfo.applicationInfo.applicationName, "EscapeTheUAB", XR_MAX_APPLICATION_NAME_SIZE - 1);
		createInfo.applicationInfo.applicationVersion = 1;
		std::strncpy(createInfo.applicationInfo.engineName, "EscapeTheUAB native runtime", XR_MAX_ENGINE_NAME_SIZE - 1);
		createInfo.applicationInfo.engineVersion = 1;
		createInfo.applicationInfo.apiVersion = XR_CURRENT_API_VERSION;
		createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
		createInfo.enabledExtensionNames = extensions.data();
		CheckXr(xrCreateInstance(&createInfo, &instance_), "xrCreateInstance");
		XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
		CheckXr(xrGetInstanceProperties(instance_, &properties), "xrGetInstanceProperties", instance_);
		__android_log_print(ANDROID_LOG_INFO, kLogTag, "OpenXR instance created: runtime=%s version=%u.%u.%u",
			properties.runtimeName, XR_VERSION_MAJOR(properties.runtimeVersion), XR_VERSION_MINOR(properties.runtimeVersion), XR_VERSION_PATCH(properties.runtimeVersion));
	}

	void CreateSystem()
	{
		XrSystemGetInfo systemInfo{XR_TYPE_SYSTEM_GET_INFO};
		systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
		CheckXr(xrGetSystem(instance_, &systemInfo, &systemId_), "xrGetSystem", instance_);
		uint32_t blendCount = 0;
		CheckXr(xrEnumerateEnvironmentBlendModes(instance_, systemId_, kViewConfiguration, 0, &blendCount, nullptr), "xrEnumerateEnvironmentBlendModes", instance_);
		std::vector<XrEnvironmentBlendMode> modes(blendCount);
		CheckXr(xrEnumerateEnvironmentBlendModes(instance_, systemId_, kViewConfiguration, blendCount, &blendCount, modes.data()), "xrEnumerateEnvironmentBlendModes", instance_);
		const auto opaque = std::find(modes.begin(), modes.end(), XR_ENVIRONMENT_BLEND_MODE_OPAQUE);
		if (opaque == modes.end()) throw std::runtime_error("OpenXR runtime does not support opaque blend mode");
		blendMode_ = *opaque;
		Log(ANDROID_LOG_INFO, "OpenXR HMD system acquired");
	}

	void CreateGraphics()
	{
		PFN_xrGetOpenGLESGraphicsRequirementsKHR getRequirements = nullptr;
		CheckXr(xrGetInstanceProcAddr(instance_, "xrGetOpenGLESGraphicsRequirementsKHR", reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)), "xrGetInstanceProcAddr(xrGetOpenGLESGraphicsRequirementsKHR)", instance_);
		if (!getRequirements) throw std::runtime_error("xrGetOpenGLESGraphicsRequirementsKHR is unavailable");
		XrGraphicsRequirementsOpenGLESKHR requirements{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
		CheckXr(getRequirements(instance_, systemId_, &requirements), "xrGetOpenGLESGraphicsRequirementsKHR", instance_);

		display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		if (display_ == EGL_NO_DISPLAY) throw std::runtime_error("eglGetDisplay failed");
		EGLint eglMajor = 0;
		EGLint eglMinor = 0;
		if (eglInitialize(display_, &eglMajor, &eglMinor) != EGL_TRUE) throw std::runtime_error("eglInitialize failed");
		if (eglBindAPI(EGL_OPENGL_ES_API) != EGL_TRUE) throw std::runtime_error("eglBindAPI(EGL_OPENGL_ES_API) failed");
		const EGLint configAttributes[]{EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
			EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
		EGLint configCount = 0;
		if (eglChooseConfig(display_, configAttributes, &config_, 1, &configCount) != EGL_TRUE || configCount < 1) throw std::runtime_error("eglChooseConfig failed");
		const EGLint contextAttributes[]{EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
		context_ = eglCreateContext(display_, config_, EGL_NO_CONTEXT, contextAttributes);
		if (context_ == EGL_NO_CONTEXT) throw std::runtime_error("eglCreateContext GLES3 failed");
		const EGLint pbufferAttributes[]{EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
		surface_ = eglCreatePbufferSurface(display_, config_, pbufferAttributes);
		if (surface_ == EGL_NO_SURFACE || eglMakeCurrent(display_, surface_, surface_, context_) != EGL_TRUE) throw std::runtime_error("EGL pbuffer context activation failed");
		GLint major = 0;
		GLint minor = 0;
		glGetIntegerv(GL_MAJOR_VERSION, &major);
		glGetIntegerv(GL_MINOR_VERSION, &minor);
		const XrVersion glVersion = XR_MAKE_VERSION(static_cast<uint32_t>(major), static_cast<uint32_t>(minor), 0);
		if (glVersion < requirements.minApiVersionSupported || glVersion > requirements.maxApiVersionSupported) throw std::runtime_error("GLES context is outside the runtime graphics requirements");
		__android_log_print(ANDROID_LOG_INFO, kLogTag, "EGL/GLES context ready: EGL %d.%d, GLES %d.%d", eglMajor, eglMinor, major, minor);
	}

	void CreateSession()
	{
		XrGraphicsBindingOpenGLESAndroidKHR binding{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
		binding.display = display_;
		binding.config = config_;
		binding.context = context_;
		XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
		sessionInfo.next = &binding;
		sessionInfo.systemId = systemId_;
		CheckXr(xrCreateSession(instance_, &sessionInfo, &session_), "xrCreateSession", instance_);
		Log(ANDROID_LOG_INFO, "OpenXR GLES session created");
	}

	void CreateControllerPoseActions()
	{
		XrActionSetCreateInfo setInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
		std::strncpy(setInfo.actionSetName, "gameplay", XR_MAX_ACTION_SET_NAME_SIZE - 1);
		std::strncpy(setInfo.localizedActionSetName, "Gameplay", XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE - 1);
		setInfo.priority = 0;
		CheckXr(xrCreateActionSet(instance_, &setInfo, &controllerActionSet_), "xrCreateActionSet", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/left", &leftHandPath_), "xrStringToPath(left hand)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right", &rightHandPath_), "xrStringToPath(right hand)", instance_);
		XrPath touchProfile = XR_NULL_PATH;
		XrPath leftGripPose = XR_NULL_PATH;
		XrPath rightGripPose = XR_NULL_PATH;
		XrPath leftAimPose = XR_NULL_PATH, rightAimPose = XR_NULL_PATH;
		XrPath leftThumbstick = XR_NULL_PATH, rightThumbstick = XR_NULL_PATH;
		XrPath leftTriggerValue = XR_NULL_PATH, rightTriggerValue = XR_NULL_PATH;
		XrPath leftSqueezeValue = XR_NULL_PATH, rightSqueezeValue = XR_NULL_PATH;
		CheckXr(xrStringToPath(instance_, "/interaction_profiles/oculus/touch_controller", &touchProfile), "xrStringToPath(Touch profile)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/grip/pose", &leftGripPose), "xrStringToPath(left grip pose)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/grip/pose", &rightGripPose), "xrStringToPath(right grip pose)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/aim/pose", &leftAimPose), "xrStringToPath(left aim pose)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/aim/pose", &rightAimPose), "xrStringToPath(right aim pose)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/thumbstick", &leftThumbstick), "xrStringToPath(left thumbstick)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/thumbstick", &rightThumbstick), "xrStringToPath(right thumbstick)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/trigger/value", &leftTriggerValue), "xrStringToPath(left trigger value)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/trigger/value", &rightTriggerValue), "xrStringToPath(right trigger value)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/squeeze/value", &leftSqueezeValue), "xrStringToPath(left squeeze value)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/squeeze/value", &rightSqueezeValue), "xrStringToPath(right squeeze value)", instance_);

		XrActionCreateInfo actionInfo{XR_TYPE_ACTION_CREATE_INFO};
		actionInfo.actionType = XR_ACTION_TYPE_POSE_INPUT;
		actionInfo.countSubactionPaths = 1;
		actionInfo.subactionPaths = &leftHandPath_;
		std::strncpy(actionInfo.actionName, "left_controller_pose", XR_MAX_ACTION_NAME_SIZE - 1);
		std::strncpy(actionInfo.localizedActionName, "Left controller pose", XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
		CheckXr(xrCreateAction(controllerActionSet_, &actionInfo, &leftControllerPoseAction_), "xrCreateAction(left controller pose)", instance_);
		actionInfo.subactionPaths = &rightHandPath_;
		std::strncpy(actionInfo.actionName, "right_controller_pose", XR_MAX_ACTION_NAME_SIZE - 1);
		std::strncpy(actionInfo.localizedActionName, "Right controller pose", XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
		CheckXr(xrCreateAction(controllerActionSet_, &actionInfo, &rightControllerPoseAction_), "xrCreateAction(right controller pose)", instance_);

		auto createAction = [&](XrActionType type, XrPath hand, const char* name, const char* label, XrAction& output) {
			XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
			info.actionType = type;
			info.countSubactionPaths = 1;
			info.subactionPaths = &hand;
			std::strncpy(info.actionName, name, XR_MAX_ACTION_NAME_SIZE - 1);
			std::strncpy(info.localizedActionName, label, XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
			CheckXr(xrCreateAction(controllerActionSet_, &info, &output), name, instance_);
		};
		createAction(XR_ACTION_TYPE_VECTOR2F_INPUT, leftHandPath_, "move_stick", "Move stick", leftMoveAction_);
		createAction(XR_ACTION_TYPE_VECTOR2F_INPUT, rightHandPath_, "turn_stick", "Turn stick", rightTurnAction_);
		createAction(XR_ACTION_TYPE_POSE_INPUT, leftHandPath_, "left_aim_pose", "Left aim pose", leftAimAction_);
		createAction(XR_ACTION_TYPE_POSE_INPUT, rightHandPath_, "right_aim_pose", "Right aim pose", rightAimAction_);
		createAction(XR_ACTION_TYPE_FLOAT_INPUT, leftHandPath_, "left_trigger", "Left trigger", leftTriggerAction_);
		createAction(XR_ACTION_TYPE_FLOAT_INPUT, rightHandPath_, "right_trigger", "Right trigger", rightTriggerAction_);
		createAction(XR_ACTION_TYPE_FLOAT_INPUT, leftHandPath_, "left_grip", "Left grip", leftGripAction_);
		createAction(XR_ACTION_TYPE_FLOAT_INPUT, rightHandPath_, "right_grip", "Right grip", rightGripAction_);
		createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, leftHandPath_, "left_stick_click", "Left stick click", leftStickClickAction_);
		createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, rightHandPath_, "right_stick_click", "Right stick click", rightStickClickAction_);
		createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, leftHandPath_, "left_menu", "Left menu", leftMenuAction_);
		createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, rightHandPath_, "right_a", "Right A", rightAAction_);
		createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, rightHandPath_, "right_b", "Right B", rightBAction_);
		XrPath rightAClick = XR_NULL_PATH, rightBClick = XR_NULL_PATH;
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/a/click", &rightAClick), "xrStringToPath(right a)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/b/click", &rightBClick), "xrStringToPath(right b)", instance_);
		createAction(XR_ACTION_TYPE_VIBRATION_OUTPUT, rightHandPath_, "right_haptic", "Right haptic", rightHapticAction_);
		createAction(XR_ACTION_TYPE_VIBRATION_OUTPUT, leftHandPath_, "left_haptic", "Left haptic", leftHapticAction_);
		XrPath leftHapticPath = XR_NULL_PATH, rightHapticPath = XR_NULL_PATH;
		CheckXr(xrStringToPath(instance_, "/user/hand/left/output/haptic", &leftHapticPath), "xrStringToPath(left haptic)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/output/haptic", &rightHapticPath), "xrStringToPath(right haptic)", instance_);
		XrPath leftMenuClick = XR_NULL_PATH;
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/menu/click", &leftMenuClick), "xrStringToPath(left menu)", instance_);
		XrPath leftStickClick = XR_NULL_PATH, rightStickClick = XR_NULL_PATH;
		CheckXr(xrStringToPath(instance_, "/user/hand/left/input/thumbstick/click", &leftStickClick), "xrStringToPath(left stick click)", instance_);
		CheckXr(xrStringToPath(instance_, "/user/hand/right/input/thumbstick/click", &rightStickClick), "xrStringToPath(right stick click)", instance_);

		const XrActionSuggestedBinding bindings[]{
			{leftControllerPoseAction_, leftGripPose},
			{rightControllerPoseAction_, rightGripPose},
			{leftAimAction_, leftAimPose}, {rightAimAction_, rightAimPose},
			{leftMoveAction_, leftThumbstick}, {rightTurnAction_, rightThumbstick},
			{leftTriggerAction_, leftTriggerValue}, {rightTriggerAction_, rightTriggerValue},
			{leftGripAction_, leftSqueezeValue}, {rightGripAction_, rightSqueezeValue},
			{leftStickClickAction_, leftStickClick}, {rightStickClickAction_, rightStickClick},
			{leftMenuAction_, leftMenuClick},
			{rightHapticAction_, rightHapticPath}, {leftHapticAction_, leftHapticPath},
			{rightAAction_, rightAClick}, {rightBAction_, rightBClick}
		};
		XrInteractionProfileSuggestedBinding suggested{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
		suggested.interactionProfile = touchProfile;
		suggested.countSuggestedBindings = static_cast<uint32_t>(std::size(bindings));
		suggested.suggestedBindings = bindings;
		const XrResult suggestResult = xrSuggestInteractionProfileBindings(instance_, &suggested);
		if (XR_FAILED(suggestResult)) {
			LogXrFailure("xrSuggestInteractionProfileBindings(Touch pose)", suggestResult, instance_);
			Log(ANDROID_LOG_WARN, "Touch controller profile bindings unavailable; continuing with head-only rendering");
		} else {
			controllerBindingsAvailable_ = true;
		}
		XrSessionActionSetsAttachInfo attachInfo{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
		attachInfo.countActionSets = 1;
		attachInfo.actionSets = &controllerActionSet_;
		CheckXr(xrAttachSessionActionSets(session_, &attachInfo), "xrAttachSessionActionSets", instance_);

		XrActionSpaceCreateInfo spaceInfo{XR_TYPE_ACTION_SPACE_CREATE_INFO};
		spaceInfo.action = leftControllerPoseAction_;
		spaceInfo.subactionPath = leftHandPath_;
		spaceInfo.poseInActionSpace.orientation.w = 1.0f;
		CheckXr(xrCreateActionSpace(session_, &spaceInfo, &leftControllerSpace_), "xrCreateActionSpace(left controller)", instance_);
		spaceInfo.action = rightControllerPoseAction_;
		spaceInfo.subactionPath = rightHandPath_;
		CheckXr(xrCreateActionSpace(session_, &spaceInfo, &rightControllerSpace_), "xrCreateActionSpace(right controller)", instance_);
		spaceInfo.action = leftAimAction_;
		spaceInfo.subactionPath = leftHandPath_;
		CheckXr(xrCreateActionSpace(session_, &spaceInfo, &leftAimSpace_), "xrCreateActionSpace(left aim)", instance_);
		spaceInfo.action = rightAimAction_;
		spaceInfo.subactionPath = rightHandPath_;
		CheckXr(xrCreateActionSpace(session_, &spaceInfo, &rightAimSpace_), "xrCreateActionSpace(right aim)", instance_);
		Log(ANDROID_LOG_INFO, "OpenXR Touch controller pose actions attached");
	}

	void PollControllerPoses(XrTime displayTime)
	{
		if (!controllerBindingsAvailable_ || sessionState_ != XR_SESSION_STATE_FOCUSED) { NeutralizeInput(); return; }
		XrActiveActionSet activeSet{controllerActionSet_, XR_NULL_PATH};
		XrActionsSyncInfo syncInfo{XR_TYPE_ACTIONS_SYNC_INFO};
		syncInfo.countActiveActionSets = 1;
		syncInfo.activeActionSets = &activeSet;
		const XrResult syncResult = xrSyncActions(session_, &syncInfo);
		if (XR_FAILED(syncResult)) {
			NeutralizeInput();
			if (!loggedActionSyncFailure_) {
				LogXrFailure("xrSyncActions", syncResult, instance_);
				loggedActionSyncFailure_ = true;
			}
			return;
		}
		input_.move = {};
		controllerPoseValid_[0] = controllerPoseValid_[1] = false;
		input_.moveActive = PollStick(leftMoveAction_, leftHandPath_, input_.move);
		vr::input::Stick rightStick;
		input_.turnActive = PollStick(rightTurnAction_, rightHandPath_, rightStick);
		PollAnalogButton(leftTriggerAction_, leftHandPath_, leftTriggerDown_, input_.leftTrigger, input_.leftTriggerActive);
		PollAnalogButton(rightTriggerAction_, rightHandPath_, rightTriggerDown_, input_.rightTrigger, input_.rightTriggerActive);
		PollAnalogButton(leftGripAction_, leftHandPath_, leftGripDown_, input_.leftGrip, input_.leftGripActive);
		PollAnalogButton(rightGripAction_, rightHandPath_, rightGripDown_, input_.rightGrip, input_.rightGripActive);
		PollTrackedPose(leftControllerPoseAction_, leftHandPath_, leftControllerSpace_, displayTime,
			controllerPoses_[0], controllerPoseValid_[0], "left grip", loggedLeftControllerPose_);
		PollTrackedPose(rightControllerPoseAction_, rightHandPath_, rightControllerSpace_, displayTime,
			controllerPoses_[1], controllerPoseValid_[1], "right grip", loggedRightControllerPose_);
		PollTrackedPose(leftAimAction_, leftHandPath_, leftAimSpace_, displayTime,
			input_.aimPose[0], input_.aimTracked[0], "left aim", loggedLeftAim_);
		PollTrackedPose(rightAimAction_, rightHandPath_, rightAimSpace_, displayTime,
			input_.aimPose[1], input_.aimTracked[1], "right aim", loggedRightAim_);
		// Sticks are independent of pose tracking: a controller resting out of the cameras' view still walks and turns.
		input_.turnStickX = input_.turnActive ? rightStick.x : 0.0f;
		input_.turnStickY = input_.turnActive ? rightStick.y : 0.0f;
		PollBooleanButton(leftStickClickAction_, leftHandPath_, leftStickClickDown_, input_.leftStickClick);   // L3: voluntary sprint
		PollBooleanButton(leftMenuAction_, leftHandPath_, leftMenuDown_, input_.leftMenu);
		PollBooleanButton(rightAAction_, rightHandPath_, rightADown_, input_.rightA);
		PollBooleanButton(rightBAction_, rightHandPath_, rightBDown_, input_.rightB);
	}

	void NeutralizeInput()
	{
		input_ = {};
		leftTriggerDown_ = rightTriggerDown_ = leftGripDown_ = rightGripDown_ = false;
		rightGripChemicalActionFired_ = false;
		pointerValid_ = false;
		leftStickClickDown_ = rightStickClickDown_ = leftMenuDown_ = rightADown_ = rightBDown_ = false;
		vr::input::UpdateSnapTurn(snapTurnState_, false, 0.0f);
		snapFade_ = {};
		controllerPoseValid_[0] = controllerPoseValid_[1] = false;
		throwChargeActive_ = false;
		throwChargeSeconds_ = 0.0f;
		if (gameplayReady_ && physicsScene_ && physicsScene_->HasGrab()) physicsScene_->ReleaseGrab();
	}

	void ReleaseHeldObject()
	{
		if (networkGame_.IsActive() && networkGame_.IsClient()) {
			const uint32_t id = networkGame_.DynamicObjectOfPeer(networkGame_.LocalPeerId());
			if (id != 0) networkGame_.RequestDynamicRelease(id, glm::vec3(0.0f));
			return;
		}
		if (!physicsScene_ || !physicsScene_->HasGrab()) return;
		const auto& objects = sceneRenderer_.Scene().objetos;
		const int index = physicsScene_->GrabbedObject();
		physicsScene_->ReleaseGrab();
		if (networkGame_.IsActive() && networkGame_.IsHosting() && index >= 0 && index < static_cast<int>(objects.size()))
			networkGame_.SetDynamicOwner(netgame::HashId(objects[index].id), netgame::kSinDueno);
	}

	// Controller input is translated to the same shared InteractionRuntime calls the desktop
	// build uses (pick-up, door toggle, sliding puzzle, charged throw, host-authoritative grab).
	void UpdateControllerInteraction(float deltaSeconds)
	{
		pointerValid_ = false;
		if (!gameplayReady_ || !physicsScene_) return;
		if (runClock_.Finished()) {
			hintTarget_ = {};
			if (physicsScene_->HasGrab()) ReleaseHeldObject();
			return;
		}
		if (puzzleCodeEntryOpen_) {
			puzzleCodeRepeatSeconds_ = std::max(0.0f, puzzleCodeRepeatSeconds_ - deltaSeconds);
			if (!puzzleCodePending_ && puzzleCodeRepeatSeconds_ <= 0.0f && std::abs(input_.turnStickY) > 0.68f) {
				puzzleCodeDigit_ = (puzzleCodeDigit_ + (input_.turnStickY > 0.0f ? 1 : 9)) % 10;
				puzzleCodeRepeatSeconds_ = 0.22f;
			}
			if (!puzzleCodePending_ && input_.rightA.pressed && broomPuzzle_)
				broomPuzzle_->cerradura().Press(static_cast<char>('0' + puzzleCodeDigit_));
			if (!puzzleCodePending_ && input_.rightB.pressed && broomPuzzle_)
				broomPuzzle_->cerradura().Backspace();
			if (!puzzleCodePending_ && input_.rightTrigger.pressed && broomPuzzle_) SubmitQuestPuzzleCode();
			return;
		}
		if (!headOrientationValid_ || !input_.aimTracked[1] || HandBeyondWall(1)) {
			hintTarget_ = {};
			game::interaction::InteractionContext idle = MakeInteractionContext();
			game::interaction::CancelThrowCharge(idle);
			ReleaseHeldObject();
			return;
		}

		const XrPosef aim = WithVirtualOrigin(input_.aimPose[1], virtualOrigin_, PlayerOffsetXr());
		const glm::vec3 origin = sceneRenderer_.XrPositionToGame(
			glm::vec3(aim.position.x, aim.position.y, aim.position.z));
		const glm::quat orientation(aim.orientation.w, aim.orientation.x, aim.orientation.y, aim.orientation.z);
		glm::vec3 direction = sceneRenderer_.XrDirectionToGame(
			glm::mat3_cast(orientation) * glm::vec3(0.0f, 0.0f, -1.0f));
		const float directionLength = glm::length(direction);
		if (!std::isfinite(directionLength) || directionLength < 1.0e-5f) return;
		direction /= directionLength;
		interactionRayOrigin_ = origin;
		interactionRayDirection_ = direction;

		const game::interaction::InteractionContext ctx = MakeInteractionContext();
		namespace gi = game::interaction;
		hintTarget_ = gi::FindInteractionTarget(ctx);
		{
			// Visual pointer uses the SAME ray, reach and physics query as the interaction above.
			const float reach = std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION);
			float hitDistance = reach;
			const bool hit = physicsWorld_.BodyAtRayEnd(origin, direction, reach, &hitDistance) != physics::CuerpoInvalido;
			const float length = hit ? hitDistance : std::min(reach, 2.5f);
			pointerOriginXr_ = sceneRenderer_.GamePositionToXr(origin);
			pointerTipXr_ = sceneRenderer_.GamePositionToXr(origin + direction * length);
			pointerHasCursor_ = hit;
			pointerInteractable_ = hintTarget_.accion != gi::InteractionAction::None;
			pointerValid_ = true;
		}
		const bool gripPressed = input_.rightGrip.pressed;
		const bool gripReleased = input_.rightGrip.released;
		bool triggerPressed = input_.rightTrigger.pressed;
		// The trigger closes the paper on screen instead of acting on the world.
		if (openNote_ >= 0 && triggerPressed) { openNote_ = -1; triggerPressed = false; }
		if (openNote_ >= 0 && input_.rightA.pressed) openNote_ = storyJournal_.Step(openNote_, 1);
		bool chemicalGripActionHandled = false;
		const auto logChemicalGripAttempt = [this, &origin, &direction](const char* event, bool handled) {
			const auto& objects = sceneRenderer_.Scene().objetos;
			const auto objectId = [&objects](int index) -> const char* {
				return index >= 0 && index < static_cast<int>(objects.size())
					? objects[static_cast<std::size_t>(index)].id.c_str() : "none";
			};
			const int heldIndex = physicsScene_->GrabbedObject();
			const char* heldId = objectId(heldIndex);
			const bool chemicalHeld = std::strncmp(heldId, "obj_bot2.", 9) == 0 ||
				std::strcmp(heldId, "obj_Glassware") == 0;
			const bool chemicalTarget = hintTarget_.accion == gi::InteractionAction::PourChemical ||
				hintTarget_.accion == gi::InteractionAction::ValidateChemical;
			if (!chemicalHeld && !chemicalTarget) return;

			const char* action = "none";
			switch (hintTarget_.accion) {
			case gi::InteractionAction::PourChemical: action = "pour"; break;
			case gi::InteractionAction::ValidateChemical: action = "validate"; break;
			default: break;
			}
			const float reach = std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION);
			const physics::IdCuerpo rayBody = physicsWorld_.BodyAtRayEnd(
				origin, direction, reach, nullptr, physicsWorld_.HeldBody());
			const int rayIndex = physicsScene_->IndexObjectOfBody(rayBody);
			const int heldChemical = chemicalPuzzle_ && heldIndex >= 0
				? chemicalPuzzle_->indiceQuimicoDeObjeto(heldIndex) : -1;
			const bool heldGlassware = chemicalPuzzle_ && heldIndex >= 0 &&
				chemicalPuzzle_->esVasoPrincipal(heldIndex);
			const auto* doses = chemicalPuzzle_ ? &chemicalPuzzle_->puzzle().getActuales() : nullptr;
			const int dose0 = doses ? (*doses)[0] : -1;
			const int dose1 = doses ? (*doses)[1] : -1;
			const int dose2 = doses ? (*doses)[2] : -1;
			const int dose3 = doses ? (*doses)[3] : -1;
			const int dose4 = doses ? (*doses)[4] : -1;
			const int dose5 = doses ? (*doses)[5] : -1;
			const int validation = chemicalPuzzle_ ? static_cast<int>(chemicalPuzzle_->resultadoValidacion()) : -1;
			char line[640];
			std::snprintf(line, sizeof(line),
				"Chemical XR grip: event=%s handled=%s puzzle=%s tvFlow=%s network=%s held=%s(%d) chemical=%d glassware=%s action=%s target=%s(%d) ray=%s(%d) validation=%d solved=%s keycardCollected=%s doses=%d,%d,%d,%d,%d,%d origin=(%.2f,%.2f,%.2f) dir=(%.2f,%.2f,%.2f)",
				event, handled ? "yes" : "no", chemicalPuzzle_ ? "ready" : "missing",
				chemicalPuzzle_ && chemicalPuzzle_->usaValidacionEnTelevision() ? "yes" : "no",
				networkGame_.IsActive() ? "active" : "offline", heldId, heldIndex, heldChemical,
				heldGlassware ? "yes" : "no", action,
				objectId(hintTarget_.indiceDinamico), hintTarget_.indiceDinamico, objectId(rayIndex), rayIndex,
				validation, chemicalPuzzle_ && chemicalPuzzle_->estaResuelto() ? "yes" : "no",
				chemicalPuzzle_ && chemicalPuzzle_->tarjetaVerdeRecogida() ? "yes" : "no",
				dose0, dose1, dose2, dose3, dose4, dose5,
				origin.x, origin.y, origin.z, direction.x, direction.y, direction.z);
			Log(ANDROID_LOG_INFO, line);
		};
		if (gripReleased) {
			if (gi::PlayerHasGrab(ctx) && !rightGripChemicalActionFired_) {
				interactionTarget_ = hintTarget_;
				chemicalGripActionHandled = gi::HandleChemicalInteractInput(ctx);
				logChemicalGripAttempt("release", chemicalGripActionHandled);
				if (chemicalGripActionHandled) PulseHaptic();
				interactionTarget_ = {};
			}
			rightGripChemicalActionFired_ = false;
		}
		if ((gripPressed || triggerPressed) && !chemicalGripActionHandled) {
			if (gi::PlayerHasGrab(ctx)) {
				interactionTarget_ = hintTarget_;
				if (gripPressed) {
					rightGripChemicalActionFired_ = gi::HandleChemicalInteractInput(ctx);
					chemicalGripActionHandled = rightGripChemicalActionFired_;
					logChemicalGripAttempt("press", chemicalGripActionHandled);
					if (chemicalGripActionHandled) PulseHaptic();
				}
				if (triggerPressed && !chemicalGripActionHandled)
					gi::HandleInteractInput(ctx);
				interactionTarget_ = {};
			} else {
				interactionTarget_ = hintTarget_;
				const bool pickUp = interactionTarget_.accion == gi::InteractionAction::PickUp;
				const bool reward = slidingPuzzle_ && interactionTarget_.indiceDinamico >= 0 &&
					interactionTarget_.indiceDinamico == slidingPuzzle_->keyObjectIndex();
				const bool puzzlePiece = (interactionTarget_.indiceDinamico >= 0 &&
					IsSlidingPuzzlePiece(interactionTarget_.indiceDinamico)) || reward;
				// Grip only grabs loose objects; the trigger also toggles doors and moves puzzle pieces.
				if (triggerPressed || (pickUp && !puzzlePiece) ||
					interactionTarget_.accion == gi::InteractionAction::UseWaterAtServers) {
					const bool doorTarget = interactionTarget_.accion == gi::InteractionAction::Open || interactionTarget_.accion == gi::InteractionAction::Close ||
						interactionTarget_.accion == gi::InteractionAction::UseLockedDoor;
					if (triggerPressed && doorTarget) {
						Log(ANDROID_LOG_INFO, interactionTarget_.accion == gi::InteractionAction::Open ? "Interaction: trigger -> open door" : "Interaction: trigger -> close door");
					}
					const std::string doorId = doorTarget && interactionTarget_.objetoAnimado ? interactionTarget_.objetoAnimado->id : std::string();
					const int doorBefore = doorTarget && interactionTarget_.objetoAnimado ? static_cast<int>(interactionTarget_.objetoAnimado->estado) : -1;
					gi::Interact(ctx);
					if (doorTarget && interactionTarget_.objetoAnimado) {
						char line[300];
						std::snprintf(line, sizeof(line), "Door interaction: '%s' dist %.2f m state %d -> %d | ray origin (%.2f, %.2f, %.2f) dir (%.2f, %.2f, %.2f)",
							doorId.c_str(), interactionTarget_.distancia, doorBefore, static_cast<int>(interactionTarget_.objetoAnimado->estado),
							origin.x, origin.y, origin.z, direction.x, direction.y, direction.z);
						Log(ANDROID_LOG_INFO, line);
						PulseHaptic();
					} else if (puzzlePiece) {
						PulseHaptic();
					} else if (gi::PlayerHasGrab(ctx)) {
						PulseHaptic(0.4f, 0.03f);
					}
					if (triggerPressed && gi::PlayerHasGrab(ctx)) gi::StartThrowCharge(ctx);
				}
				interactionTarget_ = {};
			}
		}

		gi::UpdateThrowCharge(ctx, deltaSeconds,
			[this] { return input_.rightTriggerActive && input_.rightTrigger.down; });
		const bool throwReleased = throwChargeActive_ && input_.rightTrigger.released;
		if (throwReleased) gi::ThrowChargedObject(ctx);
		if (!input_.rightTriggerActive && throwChargeActive_) gi::CancelThrowCharge(ctx);

		if (!throwReleased && !throwChargeActive_ &&
			((input_.rightGrip.released && !input_.rightTrigger.down) ||
			 (input_.rightTrigger.released && !input_.rightGrip.down)))
			ReleaseHeldObject();
		else if (!input_.rightGripActive && !input_.rightTriggerActive) ReleaseHeldObject();
		else if (physicsScene_->HasGrab() && (input_.rightGrip.down || input_.rightTrigger.down || throwChargeActive_))
			gi::UpdatePlayerGrab(ctx, true);
	}

	void SubmitQuestPuzzleCode()
	{
		if (!broomPuzzle_) return;
		if (networkGame_.IsClient()) {
			if (networkGame_.RequestBroomPuzzleCode(broomPuzzle_->cerradura().Entry())) {
				puzzleCodePending_ = true;
				puzzleCodeMessage_ = "Codigo enviado al anfitrion";
			} else puzzleCodeMessage_ = "No se pudo enviar el codigo";
			return;
		}
		const auto result = broomPuzzle_->cerradura().Submit();
		if (result == game::puzzle3::CodeLock::Result::Incomplete) puzzleCodeMessage_ = "Faltan digitos";
		else if (result == game::puzzle3::CodeLock::Result::Wrong) puzzleCodeMessage_ = "Codigo incorrecto";
		else {
			if (!broomPuzzle_->actualizarCajaFuerte()) {
				broomPuzzle_->cerradura().ApplyAuthoritativeResult(false, broomPuzzle_->cerradura().Failures());
				puzzleCodeMessage_ = "No se pudo abrir la caja fuerte";
				return;
			}
			puzzleCodeEntryOpen_ = false;
			puzzleCodeMessage_.clear();
			if (hiritiAnimator_.IsDiscovered() && audioReady_) TriggerQuestHirityDialogue("puzzle3.solved", true);
		}
	}

	bool TriggerQuestHirityDialogue(const std::string& id, bool force = false)
	{
		if (game::hiriti::IsKeyboardOnlyDialogue(id)) return false;
		if (networkGame_.IsClient()) return networkGame_.RequestHirityDialogue(id);
		if (!audioReady_) return false;
		return hiritiDirector_.Trigger(id, force);
	}

	void UpdateNetworkHirity()
	{
		if (networkGame_.IsClient()) {
			netgame::HirityPresentationState state;
			if (networkGame_.TakeHirityPresentation(state)) {
				hiritiAnimator_.ApplyNetworkDiscovery((state.flags & 1u) != 0);
				if (hiritiAnimator_.FaceVariant() != state.faceVariant) hiritiAnimator_.SetFaceVariant(state.faceVariant);
				hiritiAnimator_.SetGazeTargetPeer(state.gazeTargetPeer);
			}
			std::vector<std::string> dialogues;
			networkGame_.TakeHirityDialogues(dialogues);
			for (const std::string& id : dialogues) {
				if (game::hiriti::IsKeyboardOnlyDialogue(id)) continue;
				if (game::hiriti::IsAmbientEffectId(id)) {
					if (audioReady_) hiritiDirector_.PlayEffect(id, sceneRenderer_.SceneForGameplay().objetos,
						game::hiriti::HiritiPosition(MakeHiritiContext()));
					continue;
				}
				hiritiDirector_.Trigger(id, true);
			}
			return;
		}
		if (!networkGame_.IsHosting()) return;
		std::vector<std::string> requests;
		networkGame_.TakeHirityDialogueRequests(requests);
		for (const std::string& id : requests) {
			if (game::hiriti::IsHorrorSequenceId(id) || game::hiriti::IsAmbientEffectId(id)) continue;
			if (id == "interaction.grab") {
				hiritiAnimator_.ApplyNetworkDiscovery(true);
				hiritiAnimator_.MarkGrabbed();
			} else if (id == "interaction.throw") hiritiAnimator_.MarkThrownByPlayer(1.0f);
			hiritiDirector_.Trigger(id);
		}
		netgame::HirityPresentationState state;
		state.flags = hiritiAnimator_.IsDiscovered() ? 1u : 0u;
		state.faceVariant = static_cast<uint8_t>(hiritiAnimator_.FaceVariant());
		state.gazeTargetPeer = hiritiAnimator_.GazeTargetPeer();
		networkGame_.PublishHirityPresentation(state);
	}

	// `adb shell setprop debug.escapetheuab.broom 1`: rate-limited log of the broom/stain contact chain.
	bool BroomDiagnosticsEnabled()
	{
		const double now = gameClockSeconds_;
		if (now - broomDiagPropertyCheck_ >= 1.0 || broomDiagPropertyCheck_ > now) {
			broomDiagPropertyCheck_ = now;
			char value[PROP_VALUE_MAX] = {};
			broomDiagEnabled_ = __system_property_get("debug.escapetheuab.broom", value) > 0 && value[0] == '1';
		}
		return broomDiagEnabled_;
	}

	void LogBroomDiagnostics(const game::interaction::BroomUpdatePlan& plan, bool cleanedNow)
	{
		if (!BroomDiagnosticsEnabled() || !broomPuzzle_) return;
		const bool important = cleanedNow || plan.cleanDelta > 0.0f;
		if (gameClockSeconds_ < broomDiagNextLog_ && !cleanedNow) return;
		broomDiagNextLog_ = gameClockSeconds_ + (important ? 0.5 : 2.0);
		const auto contact = broomPuzzle_->evaluarContacto(
			networkGame_.IsHosting() && networkGame_.DynamicOwner(netgame::HashId("obj_escoba")) != netgame::kSinDueno);
		const uint32_t owner = networkGame_.IsHosting() ? networkGame_.DynamicOwner(netgame::HashId("obj_escoba")) : 0u;
		char line[512];
		std::snprintf(line, sizeof(line),
			"[broom] mode=%s planGameplay=%d planNet=%d delta=%.4f localInput=%d held=%d owner=%u center=(%.2f,%.2f,%.2f) tip=(%.2f,%.2f,%.2f) stainLocal=(%.2f,%.2f) dz=%.3f contact=%d reason=%s progress=%.3f done=%d",
			networkGame_.IsClient() ? "client" : networkGame_.IsHosting() ? "host" : "offline",
			plan.updateGameplay, plan.processNetwork, plan.cleanDelta, plan.localInputActive,
			broomPuzzle_->escobaSujeta(), owner, contact.broomCenter.x, contact.broomCenter.y, contact.broomCenter.z,
			contact.tip.x, contact.tip.y, contact.tip.z, contact.local.x, contact.local.y, contact.verticalDistance,
			contact.touching, contact.reason, broomPuzzle_->progresoLimpieza(), cleanedNow);
		Log(ANDROID_LOG_INFO, line);
	}

	void UpdateNetworkBroomPuzzle(float runDelta, bool localInputActive, bool sharedRunActive)
	{
		if (!broomPuzzle_) return;
		if (!broomPuzzle_->codigoResuelto()) puzzle3EffectSent_ = false;
		else if (!puzzle3EffectSent_) {
			if (!networkGame_.IsClient()) {
				sanity_.TriggerPuzzleEffect(0.28f + 0.22f * sanity_.Insanity(), 4.0f);
				if (networkGame_.IsHosting()) networkGame_.PublishPuzzleSanityPulse(3);
			}
			puzzle3EffectSent_ = true;
		}
		if (networkGame_.IsClient()) {
			netgame::BroomPuzzleState state;
			if (networkGame_.TakeBroomPuzzleState(state)) {
				const uint8_t flags = state.flags;
				if (!broomPuzzle_->aplicarEstadoReplicado(state.cleanPermille / 1000.0f,
					(flags & 0x01u) != 0, (flags & 0x04u) != 0, state.failedAttempts,
					(flags & 0x08u) != 0, (flags & 0x10u) != 0, (flags & 0x20u) != 0)) {
					Log(ANDROID_LOG_WARN, "Rejected invalid authoritative puzzle 3 snapshot");
				} else {
					if (puzzleCodePending_ && state.failedAttempts > puzzleCodePreviousFailures_) {
						puzzleCodePending_ = false;
						puzzleCodeMessage_ = "Codigo incorrecto";
					}
					if ((flags & 0x04u) != 0) {
						puzzleCodePending_ = false;
						puzzleCodeEntryOpen_ = false;
						puzzleCodeMessage_.clear();
					}
					puzzleCodePreviousFailures_ = state.failedAttempts;
				}
			}
			return;
		}
		game::interaction::BroomUpdateInputs inputs;
		inputs.online = networkGame_.IsHosting() || networkGame_.IsClient();
		inputs.host = networkGame_.IsHosting();
		inputs.client = networkGame_.IsClient();
		inputs.localInputActive = localInputActive;
		inputs.sharedRunActive = sharedRunActive;
		inputs.gameplayReady = gameplayReady_;
		inputs.runFinished = runClock_.Finished();
		inputs.delta = runDelta;
		const auto plan = game::interaction::PlanBroomUpdate(inputs);
		if (!plan.updateGameplay) return;

		broomPuzzle_->observarEscoba();
		if (plan.processNetwork) {
			if (networkGame_.DynamicOwner(netgame::HashId("obj_escoba")) != netgame::kSinDueno)
				broomPuzzle_->marcarEscobaCogida();
			const int keyIndex = broomPuzzle_->keyObjectIndex();
			const auto& sceneObjects = sceneRenderer_.SceneForGameplay().objetos;
			if (keyIndex >= 0 && keyIndex < static_cast<int>(sceneObjects.size()) && broomPuzzle_->llaveDisponible() &&
				networkGame_.DynamicOwner(netgame::HashId(sceneObjects[static_cast<std::size_t>(keyIndex)].id)) != netgame::kSinDueno)
				broomPuzzle_->recogerLlave(keyIndex);
		}
		bool cleanedNow = false;
		if (plan.cleanDelta > 0.0f) {
			// The local hand only counts while the player can act; a visitor's broom keeps cleaning under the host's menu.
			auto context = MakeInteractionContext();
			const bool localActive = plan.localInputActive;
			context.fpsInputActive = [localActive] { return localActive; };
			cleanedNow = game::interaction::UpdateBroomCleaning(context, plan.cleanDelta);
			if (cleanedNow && broomPuzzle_->hayCajaFuerte() && hiritiAnimator_.IsDiscovered() && audioReady_)
				TriggerQuestHirityDialogue("puzzle3.code_found", true);
		}
		LogBroomDiagnostics(plan, cleanedNow);
		if (!plan.processNetwork) return;

		if (gameplayReady_ && networkGame_.IsActive() && !runClock_.Finished()) {
			std::vector<netgame::NetworkGame::BroomPuzzleCodeRequest> requests;
			networkGame_.TakeBroomPuzzleCodeRequests(requests);
			for (const auto& request : requests) {
				if (!broomPuzzle_->cajaFuerteAbierta() || broomPuzzle_->codigoResuelto()) continue;
				net::PoseEntry peerPose;
				glm::vec3 safePosition(0.0f);
				if (!networkGame_.PoseOfPeer(request.peer, peerPose) ||
					!broomPuzzle_->posicionCajaFuerte(safePosition) ||
					glm::distance(netgame::PositionOfPose(peerPose.head), safePosition) > 3.0f) continue;
				broomPuzzle_->cerradura().Clear();
				for (char digit : request.code) broomPuzzle_->cerradura().Press(digit);
				const auto result = broomPuzzle_->cerradura().Submit();
				if (result == game::puzzle3::CodeLock::Result::Correct) {
					if (!broomPuzzle_->actualizarCajaFuerte()) {
						broomPuzzle_->cerradura().ApplyAuthoritativeResult(false, broomPuzzle_->cerradura().Failures());
						Log(ANDROID_LOG_ERROR, "Failed to open puzzle 3 safe");
						continue;
					}
					if (hiritiAnimator_.IsDiscovered() && audioReady_) TriggerQuestHirityDialogue("puzzle3.solved", true);
				}
			}
		}

		netgame::BroomPuzzleState state;
		state.cleanPermille = static_cast<uint16_t>(std::lround(broomPuzzle_->progresoLimpieza() * 1000.0f));
		const auto& lock = broomPuzzle_->cerradura();
		state.flags = (broomPuzzle_->escobaCogida() ? 0x01u : 0u) |
			(broomPuzzle_->manchaLimpia() ? 0x02u : 0u) | (lock.Solved() ? 0x04u : 0u) |
			(broomPuzzle_->llaveDisponible() ? 0x08u : 0u) | (broomPuzzle_->llaveRecogida() ? 0x10u : 0u) |
			(broomPuzzle_->vasoGuardado() ? 0x20u : 0u);
		state.failedAttempts = static_cast<uint8_t>(std::clamp(lock.Failures(), 0, 255));
		networkGame_.PublishBroomPuzzleState(state);
	}

	void UpdateNetworkChemicalPuzzle()
	{
		if (!chemicalPuzzle_) return;
		const bool solved = chemicalPuzzle_->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto;
		if (!solved) puzzle2EffectSent_ = false;
		else if (!puzzle2EffectSent_) {
			if (!networkGame_.IsClient()) {
				sanity_.TriggerPuzzleEffect(0.28f + 0.22f * sanity_.Insanity(), 4.0f);
				if (networkGame_.IsHosting()) networkGame_.PublishPuzzleSanityPulse(2);
			}
			puzzle2EffectSent_ = true;
		}
		if (networkGame_.IsClient()) {
			netgame::ChemicalPuzzleState state;
			if (networkGame_.TakeChemicalPuzzleState(state)) {
				ChemicalPuzzleObj::State local;
				for (std::size_t i = 0; i < state.doses.size(); ++i) local.actuales[i] = state.doses[i];
				local.resultado = state.result == 1 ? ChemicalPuzzleObj::ResultadoValidacion::Correcto :
					state.result == 2 ? ChemicalPuzzleObj::ResultadoValidacion::Incorrecto : ChemicalPuzzleObj::ResultadoValidacion::Ninguno;
				local.tarjetaDisponible = (state.flags & 1u) != 0;
				local.tarjetaRecogida = (state.flags & 2u) != 0;
				if (!chemicalPuzzle_->aplicarEstado(local))
					Log(ANDROID_LOG_WARN, "Rejected invalid authoritative chemical-puzzle snapshot");
			}
			return;
		}
		if (!networkGame_.IsHosting()) return;

		auto& objects = sceneRenderer_.SceneForGameplay().objetos;
		const auto findObject = [&objects](const std::string& id) {
			for (std::size_t i = 0; i < objects.size(); ++i) if (objects[i].id == id) return static_cast<int>(i);
			return -1;
		};
		const int vesselIndex = findObject("obj_Glassware");
		const auto inRange = [this, &objects](net::PeerId peer, int index) {
			if (index < 0 || index >= static_cast<int>(objects.size())) return false;
			net::PoseEntry pose;
			if (!networkGame_.PoseOfPeer(peer, pose)) return false;
			glm::vec3 target = objects[static_cast<std::size_t>(index)].position;
			if (physicsScene_) physicsScene_->DynamicObjectPosition(index, target);
			return glm::distance(netgame::PositionOfPose(pose.head), target) <= 3.0f;
		};
		if (gameplayReady_ && runClock_.Running() && !menuBlocking_ && !runClock_.Finished()) {
			std::vector<netgame::NetworkGame::ChemicalPuzzleActionRequest> requests;
			networkGame_.TakeChemicalPuzzleActionRequests(requests);
			for (const auto& request : requests) {
				const auto current = chemicalPuzzle_->estado();
				if (current.resultado == ChemicalPuzzleObj::ResultadoValidacion::Correcto && request.action != 3) continue;
				bool accepted = false;
				if (request.action == 1 && request.ingredient < ChemicalPuzzle::NUM_QUIMICOS) {
					SceneObject* bottle = chemicalPuzzle_->objetoFrasco(request.ingredient);
					if (vesselIndex < 0 || !inRange(request.peer, vesselIndex) || !bottle ||
						networkGame_.DynamicOwner(netgame::HashId(bottle->id)) != request.peer) continue;
					accepted = chemicalPuzzle_->verterQuimico(request.ingredient);
				} else if (request.action == 2) {
					const int target = chemicalPuzzle_->usaValidacionEnTelevision()
						? findObject("obj_televisionVintage") : vesselIndex;
					if (!inRange(request.peer, target)) continue;
					if (chemicalPuzzle_->usaValidacionEnTelevision() &&
						networkGame_.DynamicOwner(netgame::HashId("obj_Glassware")) != request.peer) continue;
					accepted = chemicalPuzzle_->validarMezcla();
				} else if (request.action == 3) {
				const int keyIndex = findObject("obj_keycard");
				if (!inRange(request.peer, keyIndex)) continue;
					const bool wasCollected = chemicalPuzzle_->tarjetaVerdeRecogida();
				accepted = chemicalPuzzle_->tarjetaVerdeRecogida() ||
					(keyIndex >= 0 && chemicalPuzzle_->recogerTarjetaVerde(keyIndex));
					if (accepted && !wasCollected && chemicalPuzzle_->tarjetaVerdeRecogida())
						ObserveTutorial(game::tutorial::Event::PuzzleKey);
				}
				(void)accepted;
			}
		}
		netgame::ChemicalPuzzleState state;
		const auto local = chemicalPuzzle_->estado();
		for (std::size_t i = 0; i < state.doses.size(); ++i)
			state.doses[i] = static_cast<uint16_t>(std::clamp(local.actuales[i], 0, 1000));
		state.result = local.resultado == ChemicalPuzzleObj::ResultadoValidacion::Correcto ? 1 :
			local.resultado == ChemicalPuzzleObj::ResultadoValidacion::Incorrecto ? 2 : 0;
		state.flags = (local.tarjetaDisponible ? 1u : 0u) | (local.tarjetaRecogida ? 2u : 0u);
		networkGame_.PublishChemicalPuzzleState(state);
	}

	game::interaction::InteractionContext MakeInteractionContext()
	{
		return game::interaction::InteractionContext{
			sceneRenderer_.SceneForGameplay().objetos, slidingPuzzle_.get(), chemicalPuzzle_.get(), physicsScene_, physicsWorld_,
			networkGame_, sceneRenderer_.AnimatedSceneForGameplay(), networkDoors_, interactionTarget_,
			throwChargeActive_, throwChargeSeconds_, interactionDebugPanels_,
			[] { return true; },
			[] { return false; },
			[] { return true; },
			[this](glm::vec3& origin, glm::vec3& direction) {
				origin = interactionRayOrigin_;
				direction = interactionRayDirection_;
			},
			[this] { return networkTimeSeconds_; },
			[](const char*, uint32_t, net::PeerId, net::PeerId, const glm::vec3&, const glm::vec3&, const char*) {},
			[this] {
				// Same sequence as desktop (InteractionAdapters): discovery + shared catalogue dialogue.
				if (!networkGame_.IsClient()) {
					hiritiAnimator_.DiscoverByInteraction();
					hiritiAnimator_.MarkGrabbed();
				}
				TriggerQuestHirityDialogue("interaction.grab");
			},
			[this](float charge) {
				if (!networkGame_.IsClient()) hiritiAnimator_.MarkThrownByPlayer(charge);
				TriggerQuestHirityDialogue("interaction.throw");
			},
			[this](game::tutorial::Event event) { ObserveTutorial(event); },
			broomPuzzle_.get(),
			[this] { puzzleCodeEntryOpen_ = true; puzzleCodeMessage_.clear(); broomPuzzle_->cerradura().Clear(); },
			&keyInventory_,
			[this](game::inventory::EventType event) {
				// Same door and key rules as the desktop build; here the notice goes to the controller hint panel.
				const bool denied = event == game::inventory::EventType::DoorDenied || event == game::inventory::EventType::CardDenied;
				doorNotice_ = event == game::inventory::EventType::CardDenied ? "Puerta cerrada: falta la tarjeta verde"
					: denied ? "Puerta cerrada con llave" : "Llave usada: puerta desbloqueada";
				doorNoticeUntil_ = gameClockSeconds_ + 2.5;
				if (denied) PulseHaptic(0.5f, 0.06f);
				if (audioReady_ && (denied || event == game::inventory::EventType::DoorUnlocked))
					audio_.playOneShot(denied ? "assets/audio/sfx/door_locked.wav"
						: "assets/audio/sfx/door_unlock.wav", audio_.editorSettings().effects);
			},
			{},
			[this](bool glassware) {
				// Same mixer selection and pitch variation as desktop; paths resolve against the staged bundle.
				if (!audioReady_) return;
				const auto& settings = audio_.editorSettings();
				const std::string& track = glassware ? settings.glasswarePickup : settings.chemicalBottlePickup;
				if (track.empty()) return;
				audio_.playOneShot("assets/audio/" + track, settings.effects,
					std::uniform_real_distribution<float>(0.96f, 1.04f)(pickupPitchRng_));
			},
			[this](int note) {
				openNote_ = note;
				noteAnchored_ = false;
				PulseHaptic();
				if (storyJournal_.Add(note))
					plaques_.Push({game::plaques::Kind::Note, game::story::kNotes[static_cast<std::size_t>(note)].title});
			},
			[this] {
				if (networkGame_.IsClient() || !gameplayReady_ || titleMode_ ||
					!runClock_.Running() || !slidingPuzzle_ || !slidingPuzzle_->estaResuelto() ||
					!chemicalPuzzle_ || !chemicalPuzzle_->tarjetaVerdeRecogida() ||
					!broomPuzzle_ || !broomPuzzle_->codigoResuelto()) return;
				if (runClock_.Escape()) {
					ReleaseHeldObject();
					if (networkGame_.IsHosting())
						networkGame_.SetDynamicOwner(netgame::HashId("obj_water"), netgame::kSinDueno);
					PulseHaptic(0.35f, 0.08f, true);
				}
			}
		};
	}

	game::hiriti::HiritiContext MakeHiritiContext()
	{
		return game::hiriti::HiritiContext{
			audio_, hiritiAnimator_, hiritiAudioTimer_, sceneRenderer_.SceneForGameplay().objetos, physicsScene_, physicsWorld_,
			networkGame_, hiritiFollowEnabled_, hiritiStopDistance_, hiritiMaxSpeed_,
			[this](glm::vec3& origin, glm::vec3& direction) {
				const glm::quat q(lastGameHeadPose_.orientation.w, lastGameHeadPose_.orientation.x, lastGameHeadPose_.orientation.y, lastGameHeadPose_.orientation.z);
				const glm::quat virtualQ = virtualOrigin_.orientation * q;
				origin = lastHeadGamePosition_;
				direction = sceneRenderer_.XrDirectionToGame(virtualQ * glm::vec3(0.0f, 0.0f, -1.0f));
			},
			[this] { return glm::vec2(lastHeadGameForward_.x, lastHeadGameForward_.y); },
			[this] { return gameClockSeconds_; },
			[] { return false; },
			[](const std::string&) {},
			[](const char* event, uint32_t, net::PeerId, net::PeerId, const glm::vec3& position, const glm::vec3& point, const char* detail) {
				if (std::strncmp(event, "hiriti", 6) != 0) return;
				char line[300];
				std::snprintf(line, sizeof(line), "Hiriti event '%s': at (%.2f, %.2f, %.2f) aux (%.2f, %.2f, %.2f) %s",
					event, position.x, position.y, position.z, point.x, point.y, point.z, detail ? detail : "");
				Log(ANDROID_LOG_INFO, line);
			},
			[this](const std::string& path, float volume) {
				// This legacy voice explicitly says "tecla E"; Quest uses Touch controls.
				if (path == "assets/audio/hirity/dialogue/story/grab_me_keyboard_52.ogg") return false;
				return hiritiDirector_.PlayVoiceCue(path, volume);
			}
		};
	}

	// Remote players (shared interpolation + shared wire avatar geometry); the local player is never drawn.
	void DrawRemotePlayers(const glm::mat4& viewProjection)
	{
		if (!networkGame_.IsActive()) return;
		avatarRenderer_.Draw(viewProjection, networkGame_.RemotePlayersToDraw(networkTimeSeconds_),
			[this](const glm::vec3& p) { return sceneRenderer_.GamePositionToXr(p); });
	}

	void ObserveTutorial(game::tutorial::Event event)
	{
		const bool wasComplete = tutorialState_.Prompt(game::tutorial::Platform::QuestControllers) == nullptr;
		tutorialState_.Observe(event);
		if (!wasComplete && tutorialState_.Prompt(game::tutorial::Platform::QuestControllers) == nullptr && hiritiAnimator_.IsDiscovered() && audioReady_)
			TriggerQuestHirityDialogue("tutorial.complete");
		if (event == game::tutorial::Event::PuzzleKey) {
			runClock_.MarkKey();
			TriggerQuestHirityDialogue("progress.key");
			// Confirmed reward event; only the host/offline game authorizes the one-time sequence.
			if (!networkGame_.IsClient() && !horrorKeyRequested_) { horrorKeyRequested_ = true; hiritiDirector_.RequestHorrorSequence(); }
		}
		if (event == game::tutorial::Event::PuzzleMove && slidingPuzzle_ && slidingPuzzle_->estaResuelto() && !puzzle1EffectSent_) {
			if (!networkGame_.IsClient()) {
				sanity_.TriggerPuzzleEffect(0.28f + 0.22f * sanity_.Insanity(), 4.0f);
				if (networkGame_.IsHosting()) networkGame_.PublishPuzzleSanityPulse(1);
			}
			puzzle1EffectSent_ = true;
		}
		if (event == game::tutorial::Event::PuzzleMove && slidingPuzzle_ && slidingPuzzle_->estaResuelto() && hiritiAnimator_.IsDiscovered() && audioReady_)
			TriggerQuestHirityDialogue("progress.puzzle_complete");
	}

	void ResetTutorial()
	{
		puzzle1EffectSent_ = false;
		tutorialState_.Reset();
		tutorialTurned_ = false; tutorialYawStartSet_ = tutorialFeetStartSet_ = false;
		tutorialFinalLineSeconds_ = 0.0f;
		subtitles_.ResetDialoguePrefix("tutorial.");
	}

	// Measurement only: finds the exact cause of every Hiriti jump (respawn event vs. anything else).
	void TraceHiriti(float deltaSeconds)
	{
		const auto& objects = sceneRenderer_.SceneForGameplay().objetos;
		if (hiritiIndex_ == -2) {
			hiritiIndex_ = -1;
			for (std::size_t i = 0; i < objects.size(); ++i) if (objects[i].id == "hiriti") { hiritiIndex_ = static_cast<int>(i); break; }
		}
		glm::vec3 position(0.0f), velocity(0.0f);
		if (hiritiIndex_ < 0 || !physicsScene_->DynamicObjectPosition(hiritiIndex_, position)) return;
		physicsScene_->DynamicObjectVelocity(hiritiIndex_, velocity);
		const glm::vec3 feet = physicsWorld_.PlayerFeetPosition();
		const float playerDistance = glm::length(glm::vec2(feet.x - position.x, feet.y - position.y));
		if (hiritiHasLast_ && hiritiTeleportLogs_ < 100 && glm::length(position - hiritiLastPosition_) > 0.8f) {
			++hiritiTeleportLogs_;
			char line[360];
			std::snprintf(line, sizeof(line),
				"Hiriti TELEPORT: jumped %.2f m in one frame (dt %.4f s) from (%.2f, %.2f, %.2f) to (%.2f, %.2f, %.2f) | player distance %.1f m, follow=%d, since respawn %.1f s, speed %.2f m/s",
				glm::length(position - hiritiLastPosition_), deltaSeconds, hiritiLastPosition_.x, hiritiLastPosition_.y, hiritiLastPosition_.z,
				position.x, position.y, position.z, playerDistance, hiritiFollowEnabled_ ? 1 : 0,
				hiritiAnimator_.TimeSinceRespawn(), glm::length(velocity));
			Log(ANDROID_LOG_WARN, line);
		}
		hiritiLastPosition_ = position;
		hiritiHasLast_ = true;
		hiritiTraceTimer_ += deltaSeconds;
		if (hiritiTraceTimer_ >= 2.0f) {
			hiritiTraceTimer_ = 0.0f;
			char line[300];
			std::snprintf(line, sizeof(line),
				"Hiriti state: pos (%.2f, %.2f, %.2f) player distance %.1f m follow=%d since respawn %.1f s speed %.2f m/s clock %.0f s",
				position.x, position.y, position.z, playerDistance, hiritiFollowEnabled_ ? 1 : 0,
				hiritiAnimator_.TimeSinceRespawn(), glm::length(velocity), gameClockSeconds_);
			Log(ANDROID_LOG_INFO, line);
		}
	}

	// Quest never moves, rotates or zooms the camera for the sequence: only gentle bilateral haptics (capped well
	// below the strong pulses used elsewhere) and a moderate vignette that respects the comfort setting.
	void UpdateHorrorHaptics(float deltaSeconds)
	{
		const auto fx = menuBlocking_ ? game::hiriti::HorrorEffects{} : hiritiDirector_.HorrorState();
		if (fx.rumble <= 0.0f) { horrorHapticSeconds_ = 0.0f; return; }
		horrorHapticSeconds_ += deltaSeconds;
		if (horrorHapticSeconds_ < 0.22f) return;
		horrorHapticSeconds_ = 0.0f;
		const float amplitude = 0.05f + 0.22f * std::clamp(fx.rumble, 0.0f, 1.0f);
		PulseHaptic(amplitude, 0.08f, false);
		PulseHaptic(amplitude, 0.08f, true);
	}

	float HorrorVignette() const
	{
		if (menuBlocking_ || comfort_.vignette <= 0.0f) return 0.0f;
		return std::max(0.30f * std::clamp(hiritiDirector_.HorrorState().vignette, 0.0f, 1.0f), 0.35f * behindScare_.Intensity());
	}

	void UpdateHirity(float deltaSeconds)
	{
		if (!gameplayReady_ || !physicsScene_) return;
		hiritiDirector_.SetAcceptedDialogueCallback([this](const std::string& id) {
			if (networkGame_.IsHosting()) networkGame_.PublishHirityDialogue(id);
		});
		gameClockSeconds_ += deltaSeconds;
		if (!audioReady_) StartAudio();
		if (audioReady_ && headOrientationValid_) {
			const glm::quat q(lastGameHeadPose_.orientation.w, lastGameHeadPose_.orientation.x, lastGameHeadPose_.orientation.y, lastGameHeadPose_.orientation.z);
			const glm::vec3 forward = sceneRenderer_.XrDirectionToGame((virtualOrigin_.orientation * q) * glm::vec3(0, 0, -1));
			audio_.updateListener(lastHeadGamePosition_.x, lastHeadGamePosition_.y, lastHeadGamePosition_.z, forward.x, forward.y, forward.z);
		}
		const auto context = MakeHiritiContext();
		// The host owns shared discovery/follow/respawn decisions. Clients retain local gaze
		// presentation but apply the host's discovery/face snapshot and accepted dialogue cues.
		if (networkGame_.IsClient()) game::hiriti::UpdateHiriti(context, false, false, deltaSeconds);
		else hiritiDirector_.UpdateBehaviour(context, headOrientationValid_, true, deltaSeconds);
		if (runClock_.Finished()) hiritiDirector_.AbortHorror();
		hiritiDirector_.UpdateHorror(!networkGame_.IsClient(), audioReady_ && !titleMode_ && !menuBlocking_ &&
			runClock_.Running() && !runClock_.Finished() && headOrientationValid_, deltaSeconds);
		UpdateHorrorHaptics(deltaSeconds);
		hiritiDirector_.UpdateFaces(audioReady_, deltaSeconds);
		hiritiDirector_.UpdateSilence(audioReady_ && !networkGame_.IsClient() && !titleMode_ &&
			!menuBlocking_ && runClock_.Running() && !runClock_.Finished() &&
			headOrientationValid_, tutorialDone_, deltaSeconds);
		if (!networkGame_.IsClient()) {
			const std::string effect = hiritiDirector_.UpdateEffects(audioReady_ && !titleMode_ && !menuBlocking_ &&
				runClock_.Running() && !runClock_.Finished() && headOrientationValid_, tutorialDone_, deltaSeconds,
				sceneRenderer_.SceneForGameplay().objetos, physicsWorld_.PlayerFeetPosition(),
				game::hiriti::HiritiPosition(context));
			if (!effect.empty() && networkGame_.IsHosting()) networkGame_.PublishHirityDialogue(effect);
		}
		game::hiriti::UpdateAmbientAudio(context, audioReady_ && headOrientationValid_ && !hiritiDirector_.HorrorActive() &&
			!networkGame_.IsClient() && !menuBlocking_ && runClock_.Running(), deltaSeconds);
		UpdateTutorialCues();
		sceneRenderer_.SetHirityPresentation(hiritiAnimator_.FaceVariant(), hiritiAnimator_.HasGaze() ? hiritiAnimator_.GazeWeight() : 0.0f, hiritiAnimator_.VisualGaze());
		sceneRenderer_.SetBloodNavigation(gameplayReady_ && !titleMode_ && runClock_.Running() &&
			!menuBlocking_ && hiritiAnimator_.IsDiscovered(), physicsWorld_.PlayerFeetPosition(),
			broomPuzzle_ && broomPuzzle_->vasoGuardado());
		TraceHiriti(deltaSeconds);
	}

	// Reads the cached update manifest (<files>/update_manifest.json, written by the downloader once the HTTPS
	// transport exists, or placed by hand for testing) and turns it into a one-line notice for the menu.
	void RefreshUpdateNotice()
	{
		updateNotice_.clear();
#ifdef ENTORNVGI_VERSION
		std::ifstream file(privateFilesDir_ + "/update_manifest.json");
		if (!file) return;
		std::ostringstream text; text << file.rdbuf();
		const std::string installed = ENTORNVGI_VERSION;
		const std::string channel = installed.find('-') != std::string::npos ? "experimental" : "stable";
		update::Release release; std::string error;
		if (!update::ParseManifest(text.str(), channel, release, error)) { updateNotice_ = "Actualizaciones: manifiesto no valido"; return; }
		const update::Status status = update::Evaluate(installed, release);
		if (status == update::Status::UpToDate) updateNotice_ = std::string("Version al dia (") + installed + ", canal " + channel + ")";
		else updateNotice_ = std::string(update::StatusText(status)) + ": " + release.version + " (canal " + channel + ")";
#endif
	}

	// Adaptive tutorial voice cues, identical conditions to desktop updateCurrentInteractionTarget.
	void UpdateTutorialCues()
	{
		if (!audioReady_ || tutorialDone_ || !hiritiAnimator_.IsDiscovered() || menuBlocking_) return;
		namespace gt = game::tutorial;
		const auto& objects = sceneRenderer_.SceneForGameplay().objetos;
		if (hintTarget_.accion == game::interaction::InteractionAction::Open && !tutorialState_.Has(gt::Event::OpenDoor))
			TriggerQuestHirityDialogue("tutorial.door");
		else if (hintTarget_.accion == game::interaction::InteractionAction::PickUp && hintTarget_.indiceDinamico >= 0 &&
			hintTarget_.indiceDinamico < static_cast<int>(objects.size()))
		{
			const bool piece = objects[hintTarget_.indiceDinamico].id.rfind("obj_pieza", 0) == 0;
			// The puzzle line belongs to the board: a hidden piece must not use it up.
			if (game::puzzle::IsHiddenPiece(objects[hintTarget_.indiceDinamico].id)) {}
			else if (piece && !tutorialState_.Has(gt::Event::PuzzleMove)) TriggerQuestHirityDialogue("tutorial.puzzle");
			else if (!piece && !tutorialState_.Has(gt::Event::Grab)) TriggerQuestHirityDialogue("tutorial.grab");
		}
	}

	void UpdateSubtitles()
	{
		subtitleLines_.clear();
		hiritySpeaking_ = false;
		if (!audioReady_ || menuBlocking_) return;
		const auto current = [this](bool captions, subtitles::Visible& out) {
			return subtitles_.Current([this](unsigned int id) { return audio_.isPlaying(id); },
				[this](unsigned int id) { return audio_.playbackCursorSeconds(id); }, subtitles::Filter{captions, true}, out);
		};
		// Who is speaking drives the infection effect and the heartbeat mix, with or without subtitles.
		subtitles::Visible spoken;
		hiritySpeaking_ = current(false, spoken) && spoken.speaker == "Hirity";
		subtitles::Visible visible;
		if (!subtitlesOn_ || !current(captionsOn_, visible)) return;
		std::string text = visible.speaker.empty() ? visible.text : visible.speaker + ": " + visible.text;
		// Pending recordings are development information: players just read the silent subtitle.
		// Wrap using the subtitle font, not the title menu atlas face.
		hud_.CanvasBegin(entornvgi::platform::android::CanvasLayer::Subtitle);
		std::string line;
		std::istringstream words(text);
		for (std::string word; words >> word;) {
			if (!line.empty() && hud_.CanvasTextWidth(line + " " + word, 1.85f) > 400.0f) { subtitleLines_.push_back(line); line.clear(); }
			line += (line.empty() ? "" : " ") + word;
		}
		if (!line.empty()) subtitleLines_.push_back(line);
	}

	// Authoritative state as the desktop objective list reads it (plaques and wrist panel).
	game::objectives::Snapshot StorySnapshot() const
	{
		game::objectives::Snapshot s;
		s.enabled = true;
		s.generation = storyGeneration_;
		s.moved = true;
		s.doorOpened = storyDoorOpened_;
		if (slidingPuzzle_ && slidingPuzzle_->keyObjectIndex() >= 0) {
			s.puzzleAvailable = true;
			s.puzzleSolved = slidingPuzzle_->estaResuelto();
			s.hiddenPieces = slidingPuzzle_->piezasEscondidas();
			s.foundPieces = slidingPuzzle_->piezasEncontradas();
			s.keyCollected = slidingPuzzle_->llaveRecogida();
		}
		if (broomPuzzle_ && broomPuzzle_->hayCajaFuerte()) {
			s.broomTaken = broomPuzzle_->escobaCogida();
			s.stainCleaned = broomPuzzle_->manchaLimpia();
			s.codeSolved = broomPuzzle_->codigoResuelto();
			const int held = physicsScene_ && physicsScene_->HasGrab() ? physicsScene_->GrabbedObject() : -1;
			const auto& objects = sceneRenderer_.Scene().objetos;
			s.waterHeld = (held >= 0 && held < static_cast<int>(objects.size()) &&
				objects[static_cast<std::size_t>(held)].id == "obj_water") ||
				(networkGame_.IsActive() && networkGame_.DynamicOwner(netgame::HashId("obj_water")) != netgame::kSinDueno) ||
				broomPuzzle_->vasoGuardado();
			s.broomAvailable = networkGame_.IsActive() || s.doorOpened || s.broomTaken || s.stainCleaned;
		}
		// Same rule as the door lock (KeyInventory::SyncKeycard): with a keycard reward, the broom waits for the card.
		if (chemicalPuzzle_ && chemicalPuzzle_->usaValidacionEnTelevision()) {
			s.keycardCollected = chemicalPuzzle_->tarjetaVerdeRecogida();
			s.chemistrySolved = s.keycardCollected ||
				chemicalPuzzle_->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto;
			s.chemistryAvailable = !s.puzzleAvailable || s.keyCollected || s.chemistrySolved;
			if (broomPuzzle_ && broomPuzzle_->hayCajaFuerte())
				s.broomAvailable = s.keycardCollected || s.broomTaken || s.stainCleaned;
		}
		s.escaped = runClock_.Result() == game::run::Outcome::Escaped;
		return s;
	}

	// Mission plaques and the paper reader, built once per frame and drawn for both eyes.
	void UpdateStoryPanels()
	{
		using entornvgi::platform::android::CanvasLayer;
		if (!gameplayReady_ || titleMode_) { openNote_ = -1; return; }
		for (const auto& door : sceneRenderer_.AnimatedScene().objetos)
			storyDoorOpened_ = storyDoorOpened_ || door.estado != glb::DoorState::Closed;
		const game::objectives::Snapshot s = StorySnapshot();
		plaques_.Observe(s, game::objectives::Build(s));
		if (RunOver()) openNote_ = -1;   // the ending owns the view
		const auto plaque = plaques_.Update(gameClockSeconds_, !menuBlocking_ && !RunOver() && openNote_ < 0);
		if (plaque.started) {
			// No window in front of the eyes: a sound, a tap on the right wrist and a mark on its device.
			if (audioReady_) audio_.playOneShot("assets/audio/sfx/plaque.wav", audio_.editorSettings().effects);
			PulseHaptic(0.3f, 0.06f);
			if (plaque.plaque->kind == game::plaques::Kind::NewMission) missionNew_ = true;
		}
		if (openNote_ < 0) return;
		const auto& note = game::story::kNotes[static_cast<std::size_t>(openNote_)];
		const glm::vec4 ink(0.17f, 0.12f, 0.07f, 1.0f);
		std::vector<std::string> lines;
		std::string line, word;
		const std::string body = std::string(note.body) + "\n";
		constexpr float kWidth = 500.0f, kScale = 1.55f;
		for (const char c : body) {
			if (c != ' ' && c != '\n') { word += c; continue; }
			if (!line.empty() && hud_.CanvasTextWidth(line + " " + word, kScale) > kWidth) { lines.push_back(line); line.clear(); }
			if (!word.empty()) line += (line.empty() ? "" : " ") + word;
			word.clear();
			if (c == '\n') { lines.push_back(line); line.clear(); }
		}
		const float step = hud_.CanvasLineHeight(kScale) + 2.0f;
		const float half = (static_cast<float>(lines.size()) * step + 140.0f) * 0.5f;
		hud_.CanvasBegin(CanvasLayer::Note);
		hud_.CanvasChamferedRect(-278, -half - 4, 278, half + 4, 8, glm::vec4(0.38f, 0.29f, 0.17f, 1.0f));
		hud_.CanvasChamferedRect(-272, -half + 2, 272, half - 2, 7, glm::vec4(0.84f, 0.78f, 0.63f, 1.0f));
		hud_.CanvasText(-250, -half + 16, note.title, 2.0f, ink);
		float y = -half + 66;
		for (const auto& text : lines) { hud_.CanvasText(-250, y, text, kScale, ink); y += step; }
		hud_.CanvasText(-250, half - 40, storyJournal_.Step(openNote_, 1) != openNote_ ? "Gatillo derecho: cerrar | A: otra nota" : "Gatillo derecho: cerrar", 1.25f, glm::vec4(0.35f, 0.25f, 0.14f, 1.0f));
	}

	// The paper stays where it was opened; walking away closes it.
	bool NotePanelPose(const glm::vec3& head, const glm::quat& orientation, glm::mat4& panel)
	{
		if (openNote_ < 0) return false;
		if (!noteAnchored_) {
			glm::vec3 forward = orientation * glm::vec3(0.0f, 0.0f, -1.0f);
			forward.y = 0.0f;
			forward = glm::length(forward) > 0.1f ? glm::normalize(forward) : glm::vec3(0, 0, -1);
			const glm::vec3 position = head + forward * 1.0f + glm::vec3(0.0f, -0.08f, 0.0f);
			noteWorld_ = glm::translate(glm::mat4(1.0f), position) *
				glm::mat4_cast(glm::angleAxis(std::atan2(-forward.x, -forward.z), glm::vec3(0, 1, 0)));
			noteOrigin_ = head;
			noteAnchored_ = true;
		}
		if (glm::distance(head, noteOrigin_) > 1.5f) { openNote_ = -1; return false; }
		panel = noteWorld_;
		return true;
	}

	// Controller diagram while the tutorial is pending. It stays where it was placed and only moves when
	// the player has turned or walked well away from it.
	bool BuildControlsPanel(const glm::vec3& head, const glm::quat& orientation, glm::mat4& panel)
	{
		namespace vc = vr::controls;
		namespace gt = game::tutorial;
		if (tutorialDone_ || tutorialState_.Has(gt::Event::Throw) || !gameplayReady_ || titleMode_ || menuBlocking_ || RunOver() || openNote_ >= 0 ||
			puzzleCodeEntryOpen_ || !headOrientationValid_) { controlsAnchored_ = false; return false; }
		glm::vec3 forward = orientation * glm::vec3(0.0f, 0.0f, -1.0f);
		forward.y = 0.0f;
		forward = glm::length(forward) > 0.1f ? glm::normalize(forward) : glm::vec3(0, 0, -1);
		if (controlsAnchored_) {
			glm::vec3 toPanel = glm::vec3(controlsWorld_[3]) - head;
			toPanel.y = 0.0f;
			const float distance = glm::length(toPanel);
			controlsAnchored_ = distance > 0.6f && distance < 2.2f && glm::dot(toPanel / distance, forward) > 0.45f;
		}
		if (!controlsAnchored_) {
			// Low and to the left, so it never covers what the right hand is aiming at.
			const glm::vec3 side = glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 1, 0)) * forward;
			const glm::vec3 position = head + side * 1.3f + glm::vec3(0.0f, -0.25f, 0.0f);
			controlsWorld_ = glm::translate(glm::mat4(1.0f), position) *
				glm::mat4_cast(glm::angleAxis(std::atan2(-side.x, -side.z), glm::vec3(0, 1, 0)));
			controlsAnchored_ = true;
		}
		panel = controlsWorld_;

		const bool teleport = comfort_.locomotion == vr::input::LocomotionMode::Teleport;
		vc::Step step = vc::Step::NoControllers;
		const char* instruction = "Coge los mandos Touch para jugar";
		if (input_.aimTracked[0] || input_.aimTracked[1]) {
			instruction = tutorialState_.Prompt(gt::Platform::QuestControllers);
			if (!tutorialTurned_) { step = vc::Step::Turn; instruction = "Joystick derecho: girar"; }
			else if (!tutorialState_.Has(gt::Event::Move)) {
				step = vc::Step::Move;
				if (teleport) instruction = "Empuja el joystick izquierdo y suelta: teletransporte";
			}
			else if (!tutorialState_.Has(gt::Event::OpenDoor)) step = vc::Step::Door;
			else if (!tutorialState_.Has(gt::Event::Grab)) step = vc::Step::Grab;
			else step = vc::Step::Throw;
		}
		hud_.CanvasBegin(entornvgi::platform::android::CanvasLayer::Controls);
		vc::Draw(hud_, step, instruction, teleport, static_cast<float>(gameClockSeconds_));
		return true;
	}

	void BuildSubtitleCanvas()
	{
		hud_.CanvasBegin(entornvgi::platform::android::CanvasLayer::Subtitle);
		if (subtitleLines_.empty()) return;
		float scale = 1.85f;
		const float fullHeight = static_cast<float>(subtitleLines_.size()) * (hud_.CanvasLineHeight(scale) + 6.0f);
		const float availableHeight = 0.22f / (0.0018f * TextScaleFactor()) - 16.0f;
		if (fullHeight > availableHeight) scale *= availableHeight / fullHeight;
		for (const auto& line : subtitleLines_) {
			const float w = hud_.CanvasTextWidth(line, scale);
			const float availableWidth = std::min(400.0f, 0.95f / (0.0018f * TextScaleFactor()) - 36.0f);
			if (w > availableWidth) scale *= availableWidth / w;
		}
		const float lineHeight = hud_.CanvasLineHeight(scale) + 4.0f * scale / 1.85f;
		float width = 0.0f;
		for (const std::string& l : subtitleLines_) width = std::max(width, hud_.CanvasTextWidth(l, scale));
		const float height = lineHeight * static_cast<float>(subtitleLines_.size()) + 16.0f;
		hud_.CanvasRect(-width * 0.5f - 18.0f, -height * 0.5f, width * 0.5f + 18.0f, height * 0.5f, glm::vec4(0.02f, 0.03f, 0.05f, 0.78f));
		float y = -height * 0.5f + 8.0f;
		for (const std::string& l : subtitleLines_) {
			hud_.CanvasText(-hud_.CanvasTextWidth(l, scale) * 0.5f, y, l, scale, glm::vec4(0.97f, 0.96f, 0.9f, 1.0f));
			y += lineHeight;
		}
	}

	vr::wrist::Mission CurrentMission() const
	{
		return vr::wrist::Current(StorySnapshot());
	}

	bool WristAnchor(std::size_t side, vr::space::RigPose& pose, vr::wrist::Anchor& source) const
	{
		if (side >= 2 || sessionState_ != XR_SESSION_STATE_FOCUSED) return false;
		if (handRenderer_.WristPose(side,pose)) { source = vr::wrist::Anchor::Joint; return true; }
		if (!controllerPoseValid_[side]) return false;
		const auto& p = controllerPoses_[side];
		pose = {{p.position.x,p.position.y,p.position.z},{p.orientation.w,p.orientation.x,p.orientation.y,p.orientation.z}};
		source = vr::wrist::Anchor::Controller;
		return vr::space::IsUsablePose(pose.position,pose.orientation);
	}

	// Contextual hints use the real bindings (right trigger / grip), never keyboard glyphs.
	bool RunOver() const { return runClock_.Result() != game::run::Outcome::None; }

	// Headset version of the desktop defeat: the same clock, face, voice and fade, but Hirity comes
	// towards where the player was looking. The head is never turned, shaken or re-projected.
	// After a minute without finding a hidden piece, mark the pending ones for this player.
	void UpdatePieceHelp(float deltaSeconds, bool active)
	{
		if (!gameplayReady_ || titleMode_ || RunOver()) pieceHelp_.Reset();
		const bool pending = gameplayReady_ && slidingPuzzle_ &&
			slidingPuzzle_->piezasEncontradas() < slidingPuzzle_->piezasEscondidas();
		const float strength = pieceHelp_.Update(pending && !titleMode_,
			slidingPuzzle_ ? slidingPuzzle_->piezasEncontradas() : 0, active, deltaSeconds);
		std::array<int, 2> objects{-1, -1};
		if (pending)
			for (int slot = 0; slot < 2; ++slot) {
				const int index = slidingPuzzle_->indiceCopia(slot == 0 ? 6 : 14);
				if (slidingPuzzle_->piezaEscondidaPendiente(index)) objects[slot] = index;
			}
		if (strength <= 0.001f && puzzle2Highlight_ > 0.001f) sceneRenderer_.SetPieceHelp(puzzle2Highlight_, puzzle2HighlightObjects_);
		else sceneRenderer_.SetPieceHelp(strength, objects);
	}

	// Local help towards the classroom exit after a long search.
	void UpdateExitHint(float deltaSeconds, bool active)
	{
		if (!gameplayReady_ || titleMode_ || RunOver()) exitHint_.Reset();
		bool exitClosed = true;
		for (const auto& door : sceneRenderer_.AnimatedScene().objetos)
			if (door.id == game::help::kClassroomExitDoorId) exitClosed = door.estado == glb::DoorState::Closed;
		sceneRenderer_.SetExitHighlight(exitHint_.Update(gameplayReady_ && !titleMode_ &&
			game::help::InStartingClassroom(physicsWorld_.PlayerFeetPosition()), exitClosed, active, deltaSeconds));
	}

	// «No mires detrás de ti»: turning round after the line shows a short, world-fixed Hirity at arm's
	// length or more. The head, the FOV and the real Hirity are never touched.
	void UpdateBehindScare(float deltaSeconds)
	{
		const bool eligible = gameplayReady_ && !titleMode_ && !menuBlocking_ && runClock_.Running() && !RunOver() &&
			sessionState_ == XR_SESSION_STATE_FOCUSED && headOrientationValid_ && intenseScares_ &&
			!hiritiDirector_.HorrorActive() && openNote_ < 0 && !(physicsScene_ && physicsScene_->HasGrab());
		const float yaw = glm::degrees(std::atan2(lastHeadGameForward_.y, lastHeadGameForward_.x));
		if (const unsigned int warning = hiritiDirector_.TakeBehindWarning(); warning && eligible) {
			behindPlayback_ = warning;
			behindScare_.Warn(yaw);
		}
		if (behindScare_.Update({eligible, behindPlayback_ != 0 && audio_.isPlaying(behindPlayback_), yaw, deltaSeconds})) {
			behindView_ = glm::lookAt(lastHeadGamePosition_, lastHeadGamePosition_ + lastHeadGameForward_, glm::vec3(0, 0, 1));
			if (audioReady_) audio_.playOneShot("assets/audio/sfx/behind_scare.wav", 0.8f * audio_.editorSettings().effects);
			PulseHaptic(0.7f, 0.35f, false);
			PulseHaptic(0.7f, 0.35f, true);
		}
		if (behindScare_.Visible()) {
			sceneRenderer_.SetHirityPresentation(rendering::night::kScaryFace, 0.0f, glm::quat(1, 0, 0, 0));
			sceneRenderer_.SetHirityScare(behindView_, behindScare_.Time());
		}
	}

	void UpdateChemistryHelp(float deltaSeconds, bool active)
	{
		if (!gameplayReady_ || titleMode_ || RunOver()) { chemistryHelp_.Reset(); missionHint_.clear(); return; }
		if (!chemicalPuzzle_) return;
		bool nearBench = false;
		const glm::vec3 feet = physicsWorld_.PlayerFeetPosition();
		for (const auto& object : sceneRenderer_.Scene().objetos)
			if (object.id == "obj_plantaPuzle2") nearBench = glm::distance(glm::vec2(object.position), glm::vec2(feet)) < 5.0f;
		const bool solved = chemicalPuzzle_->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto ||
			chemicalPuzzle_->tarjetaVerdeRecogida();
		if (solved) missionHint_.clear();
		if (const int event = chemistryHelp_.Update(solved, nearBench, active, deltaSeconds); event != 0) {
			// The hint stays readable on the mission device; it is puzzle help, not decoration.
			if (event != game::help::ChemistryHelp::kSolved) missionHint_ = game::help::ChemistryHelp::Text(event);
			plaques_.Push({event == game::help::ChemistryHelp::kSolved ? game::plaques::Kind::Completed : game::plaques::Kind::Hint,
				game::help::ChemistryHelp::Text(event), event == game::help::ChemistryHelp::kSolved});
		}
	}


	// V7.2 puzzle 2: every cue below is derived from the authoritative ChemicalPuzzleObj state (the host's
	// snapshot on a client), never from a counter of its own, and none of them reveals an amount.
	int ChemicalDoseTotal() const
	{
		int total = 0;
		if (chemicalPuzzle_) for (int dose : chemicalPuzzle_->puzzle().getActuales()) total += dose;
		return total;
	}
	bool ChemicalAllColoursPresent() const
	{
		if (!chemicalPuzzle_) return false;
		for (int dose : chemicalPuzzle_->puzzle().getActuales()) if (dose <= 0) return false;
		return true;
	}
	void ShowPuzzleNotice(const std::string& text, double seconds)
	{
		puzzleNotice_ = text;
		puzzleNoticeUntil_ = gameClockSeconds_ + seconds;
	}
	int FindSceneObject(const char* id) const
	{
		const auto& objects = sceneRenderer_.Scene().objetos;
		for (std::size_t i = 0; i < objects.size(); ++i) if (objects[i].id == id) return static_cast<int>(i);
		return -1;
	}
	void UpdatePuzzle2Feedback(float deltaSeconds)
	{
		if (!gameplayReady_ || titleMode_ || RunOver() || !chemicalPuzzle_) {
			puzzle2StateKnown_ = false; puzzle3StateKnown_ = false; puzzle2Highlight_ = std::max(0.0f, puzzle2Highlight_ - deltaSeconds / 0.4f);
			puzzleNotice_.clear(); puzzleCardCue_.clear();
			return;
		}
		if (keycardObjectIndex_ == -2) keycardObjectIndex_ = FindSceneObject("obj_keycard");
		if (televisionObjectIndex_ == -2) televisionObjectIndex_ = FindSceneObject("obj_televisionVintage");
		using Result = ChemicalPuzzleObj::ResultadoValidacion;
		const int result = static_cast<int>(chemicalPuzzle_->resultadoValidacion());
		const int doses = ChemicalDoseTotal();
		const bool card = chemicalPuzzle_->tarjetaVerdeRecogida();
		if (puzzle2StateKnown_) {
			if (doses > puzzle2PrevDoses_) PulseHaptic(0.28f, 0.045f);   // one accepted dose, one tap
			if (result != puzzle2PrevResult_) {
				if (result == static_cast<int>(Result::Correcto) && !card)
					ShowPuzzleNotice("Mezcla correcta. Recoge la tarjeta verde del laboratorio.", 9.0);
				else if (result == static_cast<int>(Result::Incorrecto))
					ShowPuzzleNotice("Mezcla incorrecta. El recipiente se ha vaciado: prueba de nuevo.", 6.0);
			}
			if (card && !puzzle2PrevCard_) ShowPuzzleNotice("Tarjeta verde recogida.", 3.0);
		}
		puzzle2StateKnown_ = true;
		puzzle2PrevDoses_ = doses; puzzle2PrevResult_ = result; puzzle2PrevCard_ = card;
		// Puzzle 3 (broom -> stain -> code -> device): the same authoritative state on host and clients.
		if (broomPuzzle_) {
			const bool clean = broomPuzzle_->manchaLimpia(), solved = broomPuzzle_->codigoResuelto();
			if (puzzle3StateKnown_) {
				if (clean && !puzzle3PrevClean_) { ShowPuzzleNotice("La mancha está limpia. Lee el código que ha aparecido.", 8.0); PulseHaptic(0.35f, 0.08f); }
				if (solved && !puzzle3PrevSolved_) ShowPuzzleNotice("Código correcto.", 4.0);
			}
			puzzle3StateKnown_ = true; puzzle3PrevClean_ = clean; puzzle3PrevSolved_ = solved;
		} else puzzle3StateKnown_ = false;

		// Highlight: the green card once the mix is validated, the television while the full mix is carried.
		const bool cardWaiting = chemicalPuzzle_->usaValidacionEnTelevision() &&
			result == static_cast<int>(Result::Correcto) && !card;
		const int heldIndex = physicsScene_ ? physicsScene_->GrabbedObject() : -1;
		const bool holdsVessel = chemicalPuzzle_->esVasoPrincipal(heldIndex);
		const bool carryingMix = chemicalPuzzle_->usaValidacionEnTelevision() && holdsVessel &&
			result != static_cast<int>(Result::Correcto) && ChemicalAllColoursPresent();
		puzzle2HighlightObjects_ = {-1, -1};
		if (cardWaiting) puzzle2HighlightObjects_[0] = keycardObjectIndex_;
		else if (carryingMix) puzzle2HighlightObjects_[0] = televisionObjectIndex_;
		// The reward appears at its authored place for everybody; if it is out of sight, say which way to look.
		puzzleCardCue_.clear();
		if (!cardWaiting || keycardObjectIndex_ < 0 || !headOrientationValid_) puzzle2CardSeenSeconds_ = 0.0f;
		else if (puzzle2CardSeenSeconds_ < 1.0f) {
			glm::vec3 target = sceneRenderer_.SceneForGameplay().objetos[static_cast<std::size_t>(keycardObjectIndex_)].position;
			if (physicsScene_) physicsScene_->DynamicObjectPosition(keycardObjectIndex_, target);
			glm::vec2 toward(target.x - lastHeadGamePosition_.x, target.y - lastHeadGamePosition_.y);
			const glm::vec2 forward(lastHeadGameForward_.x, lastHeadGameForward_.y);
			const float distance = glm::length(toward);
			if (distance > 1.0e-3f && glm::length(forward) > 1.0e-3f) {
				toward /= distance;
				const float facing = glm::dot(toward, glm::normalize(forward));
				if (facing > 0.64f) puzzle2CardSeenSeconds_ += deltaSeconds;
				else {
					const float side = forward.x * toward.y - forward.y * toward.x;   // > 0: to the left
					puzzleCardCue_ = facing < -0.4f ? "La tarjeta verde está a tu espalda"
						: side > 0.0f ? "La tarjeta verde está a tu izquierda" : "La tarjeta verde está a tu derecha";
				}
			}
		}
		const bool wanted = puzzle2HighlightObjects_[0] >= 0;
		puzzle2Highlight_ = wanted ? std::min(0.75f, puzzle2Highlight_ + deltaSeconds / 0.4f)
			: std::max(0.0f, puzzle2Highlight_ - deltaSeconds / 0.4f);
	}

	// Contextual label for the mixing vessel: six colours, all counts (zero included), no targets.
	std::vector<entornvgi::platform::android::HudLine> ChemicalContextLines(const glm::vec4& accent, const glm::vec4& dim) const
	{
		using entornvgi::platform::android::HudLine;
		std::vector<HudLine> lines;
		if (!chemicalPuzzle_ || !physicsScene_ || !gameplayReady_) return lines;
		const int heldIndex = physicsScene_->GrabbedObject();
		const bool holdsFlask = heldIndex >= 0 && chemicalPuzzle_->indiceQuimicoDeObjeto(heldIndex) >= 0;
		const bool holdsVessel = chemicalPuzzle_->esVasoPrincipal(heldIndex);
		const bool aimsVessel = hintTarget_.indiceDinamico >= 0 && chemicalPuzzle_->esVasoPrincipal(hintTarget_.indiceDinamico);
		if (!holdsFlask && !holdsVessel && !aimsVessel) return lines;
		if (chemicalPuzzle_->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Correcto) return lines;
		static const char* kLabels[ChemicalPuzzle::NUM_QUIMICOS] = {"Rojo", "Verde", "Azul", "Amarillo", "Blanco", "Morado"};
		const auto& doses = chemicalPuzzle_->puzzle().getActuales();
		std::string first = "Mezcla: ", second;
		for (int i = 0; i < ChemicalPuzzle::NUM_QUIMICOS; ++i) {
			std::string& row = i < 3 ? first : second;
			if (!row.empty() && row.back() != ' ') row += "   ";
			row += std::string(kLabels[i]) + " " + std::to_string(doses[static_cast<std::size_t>(i)]);
		}
		lines.push_back({first, accent});
		lines.push_back({second, accent});
		if (holdsVessel && chemicalPuzzle_->usaValidacionEnTelevision() && ChemicalAllColoursPresent())
			lines.push_back({"Lleva la mezcla al escáner (el televisor) del laboratorio", dim});
		return lines;
	}

	// Puzzle 3 while the broom is in hand: how to clean, never the code and never a percentage.
	std::vector<entornvgi::platform::android::HudLine> BroomContextLines(const glm::vec4& accent, const glm::vec4& dim) const
	{
		using entornvgi::platform::android::HudLine;
		std::vector<HudLine> lines;
		if (!broomPuzzle_ || !physicsScene_ || !gameplayReady_ || broomPuzzle_->manchaLimpia()) return lines;
		const bool heldHere = broomPuzzle_->escobaSujeta() ||
			(networkGame_.IsClient() && networkGame_.DynamicOwner(netgame::HashId("obj_escoba")) == networkGame_.LocalPeerId());
		if (!heldHere) return lines;
		lines.push_back({"Pasa las cerdas de la escoba sobre la mancha de sangre", accent});
		if (broomPuzzle_->progresoLimpieza() > 0.0f && broomPuzzle_->progresoLimpieza() < 1.0f)
			lines.push_back({"Sigue limpiando", dim});
		return lines;
	}

	void UpdateDefeatEnding(float deltaSeconds)
	{
		if (runClock_.Result() == game::run::Outcome::Escaped) {
			// Victory keeps the player's view fixed; advance only the shared result timing.
			runClock_.AdvanceEnding(deltaSeconds, sessionState_ == XR_SESSION_STATE_FOCUSED && !menuBlocking_);
			sceneRenderer_.ClearHirityApparition();
			return;
		}
		if (!gameplayReady_ || runClock_.Result() != game::run::Outcome::TimeExpired) {
			sceneRenderer_.ClearHirityApparition();
			endingViewSet_ = false;
			return;
		}
		const bool focused = sessionState_ == XR_SESSION_STATE_FOCUSED && headOrientationValid_ &&
			!menuBlocking_ && !titleMode_;
		if (!runClock_.EndingActive()) { sceneRenderer_.ClearHirityApparition(); return; }
		if (!endingViewSet_) {
			if (!focused) return;
			const glm::quat q(lastGameHeadPose_.orientation.w, lastGameHeadPose_.orientation.x,
				lastGameHeadPose_.orientation.y, lastGameHeadPose_.orientation.z);
			glm::vec3 forward = sceneRenderer_.XrDirectionToGame((virtualOrigin_.orientation * q) * glm::vec3(0, 0, -1));
			forward.z = 0.0f;
			forward = glm::length(forward) > 1.0e-4f ? glm::normalize(forward) : glm::vec3(0, -1, 0);
			endingView_ = glm::lookAt(lastHeadGamePosition_, lastHeadGamePosition_ + forward, glm::vec3(0, 0, 1));
			endingViewSet_ = true;
			endingFadeOut_ = 0.0f;
			ReleaseHeldObject();
			if (audioReady_) audio_.stopAllOneShots();
		}
		if (runClock_.AdvanceEnding(deltaSeconds, focused)) {
			const char* path = "assets/audio/hirity/dialogue/search/come_55.ogg";
			if (audioReady_ && std::filesystem::exists(path)) audio_.playOneShot(path, 0.8f);
			PulseHaptic(0.45f, 0.25f, false);
			PulseHaptic(0.45f, 0.25f, true);
		}
		const float time = static_cast<float>(runClock_.EndingTime());
		if (time >= rendering::night::kStageAt) {
			sceneRenderer_.SetHirityPresentation(rendering::night::kScaryFace, 0.0f, glm::quat(1, 0, 0, 0));
			sceneRenderer_.SetHirityApparition(endingView_, time);
		}
	}

	float DefeatFadeAlpha()
	{
		if (!endingViewSet_) return 0.0f;
		if (runClock_.EndingActive()) return rendering::night::DefeatFade(static_cast<float>(runClock_.EndingTime()));
		return std::max(0.0f, 1.0f - endingFadeOut_ / 0.6f); // fade back in behind the result text
	}

	void UpdateHud(float deltaSeconds)
	{
		using entornvgi::platform::android::HudLine;
		std::vector<HudLine> lines;
		const glm::vec4 white(0.95f, 0.95f, 0.9f, 1.0f), accent(1.0f, 0.82f, 0.35f, 1.0f), dim(0.7f, 0.75f, 0.8f, 1.0f);
		namespace gi = game::interaction;
		if (titleMode_ && titleRigReady_ && TitleBoundaryFade() > .15f) {
			lines.push_back({"Vuelve al centro del pasillo", white});
		} else if (menuBlocking_) {
		} else if (puzzleCodeEntryOpen_ && broomPuzzle_) {
			lines.push_back({"CODIGO DEL DISPOSITIVO", accent});
			lines.push_back({"Entrada: " + broomPuzzle_->cerradura().Entry() + (puzzleCodePending_ ? "  ..." : "  [" + std::to_string(puzzleCodeDigit_) + "]"), white});
			lines.push_back({puzzleCodeMessage_.empty() ? "Stick derecho: elegir | A: anadir | B: borrar" : puzzleCodeMessage_, dim});
			lines.push_back({puzzleCodePending_ ? "Esperando al anfitrion" : "Gatillo: validar | Menú: cancelar", dim});
		} else if (puzzleNoticeUntil_ > gameClockSeconds_ && !puzzleNotice_.empty()) {
			lines.push_back({puzzleNotice_, accent});
		} else if (!puzzleCardCue_.empty() && !(physicsScene_ && physicsScene_->HasGrab())) {
			lines.push_back({puzzleCardCue_, accent});
		} else if (teleportAiming_ && hintsEnabled_) {
			lines.push_back({teleportResult_.valid ? "Suelta el joystick: teletransportarte" : "Destino no válido", teleportResult_.valid ? accent : glm::vec4(1.0f, 0.45f, 0.4f, 1.0f)});
		} else if (hintsEnabled_ && hintTarget_.accion == gi::InteractionAction::UseWaterAtServers) {
			lines.push_back({"Grip o gatillo derecho: sacar y usar el vaso en los servidores", accent});
		} else if (hintsEnabled_ && physicsScene_ && gameplayReady_ && physicsScene_->HasGrab()) {
			// The generic "drop / throw" reminder is only for the tutorial; puzzle prompts stay.
			if (rightGripChemicalActionFired_)
				lines.push_back({"Mezcla actualizada", accent});
			else if (hintTarget_.accion == gi::InteractionAction::PourChemical) {
				lines.push_back({input_.rightGrip.down ? "Suelta Grip: verter" : "Grip: verter", accent});
				if (chemicalPuzzle_ && chemicalPuzzle_->usaValidacionEnTelevision())
					lines.push_back({chemicalPuzzle_->resultadoValidacion() == ChemicalPuzzleObj::ResultadoValidacion::Incorrecto
						? "Solución incorrecta. Mezcla reiniciada"
						: "Comprueba la mezcla en el escáner", dim});
			}
			else if (hintTarget_.accion == gi::InteractionAction::ValidateChemical)
				lines.push_back({input_.rightGrip.down ? "Suelta Grip: validar" : "Grip: validar", accent});
			else if (!tutorialDone_)
				lines.push_back({"Grip: soltar", accent});
			if (!tutorialDone_) lines.push_back({"Gatillo (mantener y soltar): lanzar", white});
		} else if (doorNoticeUntil_ > gameClockSeconds_ && !doorNotice_.empty()) {
			lines.push_back({doorNotice_, accent});
		} else if (hintsEnabled_ && hintTarget_.accion == gi::InteractionAction::UseLockedDoor) {
			lines.push_back({keyInventory_.Access(hintTarget_.objetoAnimado ? hintTarget_.objetoAnimado->id : std::string()) ==
				game::inventory::DoorAccess::Locked
				? (hintTarget_.objetoAnimado && hintTarget_.objetoAnimado->id == game::inventory::kKeycardDoorId
					? "Puerta cerrada: falta la tarjeta verde" : "Puerta cerrada: falta la llave")
				: "Gatillo derecho: usar llave", accent});
		} else if (hintsEnabled_ && !tutorialDone_ && hintTarget_.accion == gi::InteractionAction::Open) {
			lines.push_back({"Gatillo derecho: abrir puerta", accent});
		} else if (hintsEnabled_ && !tutorialDone_ && hintTarget_.accion == gi::InteractionAction::Close) {
			lines.push_back({"Gatillo derecho: cerrar puerta", accent});
		} else if (hintsEnabled_ && hintTarget_.accion == gi::InteractionAction::PickUp) {
			if (hintTarget_.indiceDinamico >= 0 && hintTarget_.indiceDinamico <
				static_cast<int>(sceneRenderer_.SceneForGameplay().objetos.size()) &&
				sceneRenderer_.SceneForGameplay().objetos[static_cast<std::size_t>(hintTarget_.indiceDinamico)].id == "obj_water")
				lines.push_back({"Grip derecho: recoger el vaso de agua", accent});
			else
			if (slidingPuzzle_ && slidingPuzzle_->piezaEscondidaPendiente(hintTarget_.indiceDinamico))
				lines.push_back({"Gatillo derecho: recoger pieza escondida", accent});
			else if (hintTarget_.indiceDinamico >= 0 && IsSlidingPuzzlePiece(hintTarget_.indiceDinamico))
				lines.push_back({slidingPuzzle_ && !slidingPuzzle_->todasLasPiezasEncontradas()
					? "Encuentra las piezas escondidas (" + std::to_string(slidingPuzzle_->piezasEncontradas()) + "/" +
						std::to_string(slidingPuzzle_->piezasEscondidas()) + ")"
					: slidingPuzzle_ && slidingPuzzle_->puedeMoverObjeto(hintTarget_.indiceDinamico)
						? "Gatillo derecho: mover pieza" : "Solo piezas junto al hueco", accent});
			else if (slidingPuzzle_ && hintTarget_.indiceDinamico == slidingPuzzle_->keyObjectIndex())
				lines.push_back({"Gatillo derecho: recoger llave", accent});
			else if (!tutorialDone_)
				lines.push_back({"Grip: agarrar", accent});
		} else if (!tutorialDone_ && gameplayReady_ && headOrientationValid_) {
			if (!tutorialYawStartSet_) { tutorialYawStart_ = virtualYawRadians_; tutorialYawStartSet_ = true; }
			if (!tutorialFeetStartSet_) { tutorialFeetStart_ = physicsWorld_.PlayerFeetPosition(); tutorialFeetStartSet_ = true; }
			if (std::abs(virtualYawRadians_ - tutorialYawStart_) > 0.7f) tutorialTurned_ = true;
			if (glm::length(physicsWorld_.PlayerFeetPosition() - tutorialFeetStart_) > 1.5f) ObserveTutorial(game::tutorial::Event::Move);
			// The instructions themselves are on the controller diagram (BuildControlsPanel).
			if (tutorialTurned_ && !tutorialState_.Prompt(game::tutorial::Platform::QuestControllers)) {
				tutorialDone_ = true;
				std::ofstream file(tutorialPath_, std::ios::trunc);
				if (file) file << "done=1\n";
				Log(ANDROID_LOG_INFO, "Tutorial completed");
			}
			if (!lines.empty()) {
				lines.push_back({"Menú izquierdo: pausa | A confirma | B vuelve", dim});
				lines.push_back({"Linterna y ajustes: menú | Reloj y objetivos: muñecas", dim});
			}
		}
		if (gameplayReady_ && !menuBlocking_ && RunOver()) {
			endingFadeOut_ += runClock_.EndingActive() ? 0.0f : deltaSeconds;
			if (runClock_.EndingActive()) {
				const double t = runClock_.EndingTime();
				if (subtitlesOn_ && runClock_.Result() == game::run::Outcome::TimeExpired && t >= game::run::Clock::kDefeatVoiceAt && t < 4.65)
					lines.push_back({"Hirity: Ven aquí...", accent});
			} else {
				const bool victory = runClock_.Result() == game::run::Outcome::Escaped;
				lines.push_back({victory ? "HAS ESCAPADO" : "FIN", accent});
				lines.push_back({victory ? "Has conseguido salir de la UAB." : "NO HAS HUIDO", accent});
				lines.push_back({"Otra partida: menú izquierdo, MENU PRINCIPAL y JUGAR.", dim});
			}
		}
		// Nothing else follows the eyes while playing: time and sanity are on the left wrist, the mission on
		// the right one and both in the pause menu. Losing the hands never brings a panel back.
		// Head through a wall: the view is black, so say why (drawn above the fade).
		if (headWallGuard_.Behind())
			lines = {{"Tu cabeza está al otro lado de una pared.", accent}, {"Vuelve atrás.", accent}};
		if (!menuBlocking_ && !titleMode_ && !puzzleCodeEntryOpen_ && !RunOver()) {
			auto chemical = ChemicalContextLines(accent, dim);
			lines.insert(lines.end(), chemical.begin(), chemical.end());
			auto broom = BroomContextLines(accent, dim);
			lines.insert(lines.end(), broom.begin(), broom.end());
		}
		// Once the controls have been practised the diagram goes away and one line finishes the tutorial.
		// A few seconds only: the step left (moving a puzzle piece) can be far away, and the mission
		// device and the aiming help already cover it.
		if (!tutorialDone_ && tutorialState_.Has(game::tutorial::Event::Throw) && lines.empty() &&
			gameplayReady_ && !menuBlocking_ && !RunOver() && tutorialFinalLineSeconds_ < 8.0f) {
			if (const char* prompt = tutorialState_.Prompt(game::tutorial::Platform::QuestControllers)) {
				lines.push_back({prompt, accent});
				tutorialFinalLineSeconds_ += deltaSeconds;
			}
		}
		hud_.SetLines(std::move(lines));
	}

	void UpdateGameplay(float deltaSeconds, const XrQuaternionf& headOrientation, bool paused)
	{
		if (!gameplayReady_) return;
		if (paused) { sprintState_ = {}; physicsWorld_.SetPlayerVelocity(glm::vec3(0.0f)); return; }   // single-player pause: nothing advances
		if (!headOrientationValid_) {
			sprintState_ = {};
			physicsWorld_.SetPlayerVelocity(glm::vec3(0.0f));
			physicsScene_->SyncKinematics(sceneRenderer_.AnimatedScene());
			physicsWorld_.Update(deltaSeconds);
			return;
		}
		const glm::quat orientation(headOrientation.w, headOrientation.x, headOrientation.y, headOrientation.z);
		const glm::vec3 xrForward = vr::space::HorizontalHeadForward(orientation);
		glm::vec3 gameForward = sceneRenderer_.XrDirectionToGame(xrForward);
		gameForward.z = 0.0f;
		const float forwardLength = glm::length(gameForward);
		if (!std::isfinite(forwardLength) || forwardLength < 1.0e-5f) {
			gameForward = { sceneRenderer_.Spawn().direccion.x, sceneRenderer_.Spawn().direccion.y, 0.0f };
		}
		const glm::vec2 movement = gameplay::player::VrMovementVector(input_.moveActive
			? glm::vec2(input_.move.x, input_.move.y) : glm::vec2(0.0f),
			glm::vec2(gameForward.x, gameForward.y));
		// Walking speed is a comfort preference (balanced 1.4 m/s); teleport mode never walks continuously.
		// L3 held while the stick is pushed: run. Never in teleport mode, in menus, without head tracking or
		// when the match is over; the multiplier ramps in and out and is dropped at once when any of that fails.
		const bool sprintAllowed = comfort_.locomotion == vr::input::LocomotionMode::Continuous && !menuBlocking_ && !RunOver() &&
			sessionState_ == XR_SESSION_STATE_FOCUSED && !teleportAiming_ && input_.moveActive && input_.aimTracked[0] &&
			std::hypot(input_.move.x, input_.move.y) > vr::sprint::kStickThreshold;
		const float sprintMultiplier = vr::sprint::Step(sprintState_, input_.leftStickClick.down, sprintAllowed, deltaSeconds);
		const float walkSpeed = (comfort_.locomotion == vr::input::LocomotionMode::Teleport || menuBlocking_ || RunOver()) ? 0.0f : comfort_.moveSpeed * sprintMultiplier;
		physicsWorld_.SetPlayerVelocity(glm::vec3(movement * walkSpeed, 0.0f));
		physicsScene_->SyncKinematics(sceneRenderer_.AnimatedScene());
		physicsWorld_.Update(deltaSeconds);
	}

	bool IsSlidingPuzzlePiece(int objectIndex) const
	{
		const auto& objects = sceneRenderer_.Scene().objetos;
		return objectIndex >= 0 && objectIndex < static_cast<int>(objects.size()) &&
			objects[objectIndex].id.rfind("obj_pieza", 0) == 0;
	}

	glm::vec3 PlayerOffsetXr() const
	{
		if (!gameplayReady_) return glm::vec3(0.0f);
		return sceneRenderer_.GameDirectionToXr(physicsWorld_.PlayerFeetPosition() - spawnFeet_);
	}

	void UpdateVirtualHeadDerivedState()
	{
		if (!headOrientationValid_) return;
		const XrPosef head = WithVirtualOrigin(lastGameHeadPose_, virtualOrigin_, PlayerOffsetXr());
		lastGameHeadOrientation_ = head.orientation;
		lastHeadGamePosition_ = sceneRenderer_.XrPositionToGame(
			glm::vec3(head.position.x, head.position.y, head.position.z));
		const glm::quat rotation(head.orientation.w, head.orientation.x, head.orientation.y, head.orientation.z);
		lastHeadGameForward_ = sceneRenderer_.XrDirectionToGame(rotation * glm::vec3(0.0f, 0.0f, -1.0f));
		lastHeadGameForward_.z = 0.0f;
		const float length = glm::length(lastHeadGameForward_);
		if (length > 1.0e-5f && std::isfinite(length)) lastHeadGameForward_ /= length;
		if (!gameplayReady_ || titleMode_) { headWallGuard_.Reset(); return; }
		const glm::vec3 feet = physicsWorld_.PlayerFeetPosition();
		headWallGuard_.Update(glm::vec3(feet.x, feet.y, lastHeadGamePosition_.z), lastHeadGamePosition_,
			[this](const glm::vec3& from, const glm::vec3& to) { return physicsWorld_.SolidBetween(from, to); });
	}

	// A hand is on the far side of a wall only if neither the eyes nor the body can reach it: that keeps
	// reaching under a table or behind a chair working.
	bool HandBeyondWall(int hand) const
	{
		const XrPosef pose = WithVirtualOrigin(input_.aimPose[hand], virtualOrigin_, PlayerOffsetXr());
		const glm::vec3 point = sceneRenderer_.XrPositionToGame(glm::vec3(pose.position.x, pose.position.y, pose.position.z));
		const glm::vec3 feet = physicsWorld_.PlayerFeetPosition();
		return headWallGuard_.Behind() || (physicsWorld_.SolidBetween(lastHeadGamePosition_, point) &&
			physicsWorld_.SolidBetween(glm::vec3(feet.x, feet.y, point.z), point));
	}

	bool PollStick(XrAction action, XrPath hand, vr::input::Stick& output)
	{
		XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
		info.action = action;
		info.subactionPath = hand;
		XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
		if (XR_FAILED(xrGetActionStateVector2f(session_, &info, &state)) || state.isActive != XR_TRUE) {
			output = {};
			return false;
		}
		output = vr::input::ApplyRadialDeadzone(state.currentState.x, state.currentState.y, 0.15f);
		return true;
	}

	// Short pulse on the right controller when an interaction completes (door, puzzle piece, grab).
	void PulseHaptic(float amplitude = 0.55f, float seconds = 0.035f, bool left = false)
	{
		const XrAction action = left ? leftHapticAction_ : rightHapticAction_;
		if (action == XR_NULL_HANDLE || sessionState_ != XR_SESSION_STATE_FOCUSED) return;
		XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
		info.action = action;
		info.subactionPath = left ? leftHandPath_ : rightHandPath_;
		XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
		vibration.amplitude = amplitude;
		vibration.duration = static_cast<XrDuration>(seconds * 1.0e9);
		vibration.frequency = XR_FREQUENCY_UNSPECIFIED;
		xrApplyHapticFeedback(session_, &info, reinterpret_cast<const XrHapticBaseHeader*>(&vibration));
	}

	void DestroyMsaaTarget()
	{
		if (msaaFramebuffer_) glDeleteFramebuffers(1, &msaaFramebuffer_);
		if (msaaColor_) glDeleteRenderbuffers(1, &msaaColor_);
		if (msaaDepth_) glDeleteRenderbuffers(1, &msaaDepth_);
		msaaFramebuffer_ = msaaColor_ = msaaDepth_ = 0;
		msaaWidth_ = msaaHeight_ = 0;
		msaaActiveSamples_ = 0;
	}

	bool EnsureMsaaTarget(GLsizei width, GLsizei height)
	{
		if (msaaRequestedSamples_ < 2 || glMaxSamples_ < 2 || msaaDisabledForSession_) return false;
		if (msaaFramebuffer_ && msaaWidth_ == width && msaaHeight_ == height) return true;
		if (msaaAttempted_ && msaaAttemptWidth_ == width && msaaAttemptHeight_ == height) return false;
		DestroyMsaaTarget();
		msaaAttempted_ = true;
		msaaAttemptWidth_ = width;
		msaaAttemptHeight_ = height;
		int samples = msaaRequestedSamples_ >= 4 && glMaxSamples_ >= 4 ? 4 : glMaxSamples_ >= 2 ? 2 : 0;
		for (; samples >= 2; samples = samples == 4 ? 2 : 0) {
			glGenFramebuffers(1, &msaaFramebuffer_);
			glBindFramebuffer(GL_FRAMEBUFFER, msaaFramebuffer_);
			glGenRenderbuffers(1, &msaaColor_);
			glBindRenderbuffer(GL_RENDERBUFFER, msaaColor_);
			glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, static_cast<GLenum>(format_), width, height);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaaColor_);
			glGenRenderbuffers(1, &msaaDepth_);
			glBindRenderbuffer(GL_RENDERBUFFER, msaaDepth_);
			glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msaaDepth_);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
				msaaWidth_ = width;
				msaaHeight_ = height;
				msaaActiveSamples_ = samples;
				glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
				__android_log_print(ANDROID_LOG_INFO, kLogTag, "MSAA target ready: %dx%d x%d", width, height, samples);
				return true;
			}
			DestroyMsaaTarget();
		}
		msaaDisabledForSession_ = true;
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
		__android_log_print(ANDROID_LOG_WARN, kLogTag,
			"MSAA target unsupported at %dx%d; rendering continues without MSAA", width, height);
		return false;
	}

	void ResolveMsaa(GLuint destinationFramebuffer, GLsizei width, GLsizei height)
	{
		glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFramebuffer_);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, destinationFramebuffer);
		glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
			GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_FRAMEBUFFER, destinationFramebuffer);
	}

	void PollBooleanButton(XrAction action, XrPath hand, bool& previous, vr::input::ButtonEdges& output)
	{
		XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
		info.action = action;
		info.subactionPath = hand;
		XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
		const XrResult result = xrGetActionStateBoolean(session_, &info, &state);
		const bool active = XR_SUCCEEDED(result) && state.isActive == XR_TRUE;
		output = vr::input::UpdateButton(active, active && state.currentState == XR_TRUE, previous);
	}

	static const char* ProfileName(vr::input::ComfortProfile profile)
	{
		switch (profile) {
		case vr::input::ComfortProfile::Comfort: return "Confort";
		case vr::input::ComfortProfile::Free: return "Libre";
		case vr::input::ComfortProfile::Custom: return "Personalizado";
		default: return "Equilibrado";
		}
	}

	void LogComfort(const char* prefix) const
	{
		char message[260];
		std::snprintf(message, sizeof(message), "%s: profile=%s turn=%s snap=%.0f deg speed=%.0f deg/s deadzone=%.2f vignette=%.0f%% walk=%.1f m/s %s %s",
			prefix, ProfileName(comfort_.profile), comfort_.turn.mode == vr::input::TurnMode::Snap ? "snap" : "smooth",
			comfort_.turn.snapDegrees, comfort_.turn.smoothDegreesPerSecond, comfort_.turn.deadzone, comfort_.vignette * 100.0f, comfort_.moveSpeed,
			comfort_.seated ? "seated" : "standing", comfort_.locomotion == vr::input::LocomotionMode::Teleport ? "teleport" : "continuous");
		Log(ANDROID_LOG_INFO, message);
	}

	void LoadTurnSettings(const std::string& directory)
	{
		turnSettingsPath_ = directory + "/vr_turn_settings.ini";
		std::ifstream file(turnSettingsPath_);
		const bool loaded = static_cast<bool>(file);
		comfort_ = vr::quest_comfort::Defaults();
		if (file) {
			std::ostringstream text; text << file.rdbuf();
			const std::string stored = text.str();
			file.close();
			comfort_ = vr::quest_comfort::Parse(stored);
			if (!vr::quest_comfort::HasCurrentVersion(stored)) {
				SaveTurnSettings();
				Log(ANDROID_LOG_INFO, "Quest comfort migrated to snap turning; smooth remains optional");
			}
		}
		LogComfort(loaded ? "Comfort preferences (loaded)" : "Comfort preferences (defaults)");
	}

	void SaveTurnSettings() const
	{
		if (turnSettingsPath_.empty()) return;
		std::ofstream file(turnSettingsPath_, std::ios::trunc);
		if (file) file << vr::quest_comfort::Serialize(comfort_);
	}

	// Moves the tracking origin to the current head position (x/z always, height only when seated) by
	// re-creating the reference space with an offset: the physical head and hand tracking are untouched.
	void ApplyRecenter()
	{
		if (!recenterRequested_) return;
		recenterRequested_ = false;
		if (!headOrientationValid_) { Log(ANDROID_LOG_WARN, "Recenter skipped: head pose not valid yet"); return; }
		const XrVector3f previousOffset = appSpaceOffset_;
		XrVector3f offset = appSpaceOffset_;
		offset.x += lastGameHeadPose_.position.x;
		offset.z += lastGameHeadPose_.position.z;
		if (comfort_.seated) offset.y += lastGameHeadPose_.position.y;
		XrReferenceSpaceCreateInfo info{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
		info.referenceSpaceType = referenceSpaceType_;
		info.poseInReferenceSpace.orientation.w = 1.0f;
		info.poseInReferenceSpace.position = offset;
		XrSpace fresh = XR_NULL_HANDLE;
		if (XR_FAILED(xrCreateReferenceSpace(session_, &info, &fresh))) { Log(ANDROID_LOG_WARN, "Recenter failed: could not create the reference space"); return; }
		const glm::vec3 delta(offset.x - previousOffset.x, offset.y - previousOffset.y, offset.z - previousOffset.z);
		vr::space::RebaseVirtualOrigin(virtualOrigin_, delta);
		if (titleRigReady_) vr::space::RebaseVirtualOrigin(titleOrigin_, delta);
		if (appSpace_ != XR_NULL_HANDLE) xrDestroySpace(appSpace_);
		appSpace_ = fresh;
		appSpaceOffset_ = offset;
		headOrientationValid_ = false;   // views are located again against the new origin this frame
		char line[160];
		std::snprintf(line, sizeof(line), "Recentered (%s): origin offset (%.2f, %.2f, %.2f), head height was %.2f m",
			comfort_.seated ? "seated, height included" : "standing, horizontal only", offset.x, offset.y, offset.z, lastGameHeadPose_.position.y);
		Log(ANDROID_LOG_INFO, line);
	}

	gameplay::player::TeleportQueries MakeTeleportQueries()
	{
		gameplay::player::TeleportQueries queries;
		queries.segmentHit = [this](const glm::vec3& a, const glm::vec3& b, glm::vec3& hit) {
			const glm::vec3 delta = b - a;
			const float length = glm::length(delta);
			if (length < 1.0e-5f) return false;
			float distance = 0.0f;
			if (physicsWorld_.BodyAtRayEnd(a, delta / length, length, &distance) == physics::CuerpoInvalido) return false;
			hit = a + delta / length * distance;
			return true;
		};
		queries.validateFeet = [this](const glm::vec3& candidate, glm::vec3& adjusted) {
			glm::vec3 normal; std::string why;
			return physicsWorld_.ValidatePlayerSpawn(candidate, adjusted, normal, why);
		};
		return queries;
	}

	// Left stick forward aims an arc from the left controller (aim pose); releasing it teleports if the
	// destination is valid. Orientation is preserved; a short fade hides the cut. Physics decides validity.
	void UpdateTeleport(float deltaSeconds)
	{
		const bool teleportMode = comfort_.locomotion == vr::input::LocomotionMode::Teleport;
		if (RunOver()) { teleportAiming_ = false; teleportArcXr_.clear(); fadePhase_ = FadePhase::None; fadeAlpha_ = 0.0f; return; }
		if (menuBlocking_ && fadePhase_ == FadePhase::Out) fadePhase_ = FadePhase::In;   // a pending warp never completes through the menu
		if (fadePhase_ == FadePhase::Out) {
			fadeAlpha_ = std::min(1.0f, fadeAlpha_ + deltaSeconds / 0.12f);
			if (fadeAlpha_ >= 1.0f) {
				// The world may have changed during the fade (a door moved, an object rolled in): check again.
				glm::vec3 adjusted;
				if (!gameplay::player::ValidateTeleportTarget(MakeTeleportQueries(), gameplay::player::TeleportConfig{}, physicsWorld_.PlayerFeetPosition(), teleportPendingFeet_, adjusted)) {
					Log(ANDROID_LOG_INFO, "Teleport cancelled: destination no longer valid after the fade");
					fadePhase_ = FadePhase::In;
					return;
				}
				teleportPendingFeet_ = adjusted;
				physicsWorld_.TeleportPlayer(teleportPendingFeet_);
				char line[160];
				std::snprintf(line, sizeof(line), "Teleport: moved to (%.2f, %.2f, %.2f)", teleportPendingFeet_.x, teleportPendingFeet_.y, teleportPendingFeet_.z);
				Log(ANDROID_LOG_INFO, line);
				fadePhase_ = FadePhase::In;
			}
		} else if (fadePhase_ == FadePhase::In) {
			fadeAlpha_ = std::max(0.0f, fadeAlpha_ - deltaSeconds / 0.18f);
			if (fadeAlpha_ <= 0.0f) fadePhase_ = FadePhase::None;
		}
		const bool canAim = teleportMode && gameplayReady_ && physicsScene_ && headOrientationValid_ && !menuBlocking_ &&
			input_.aimTracked[0] && input_.moveActive && fadePhase_ == FadePhase::None && !snapFade_.Busy() && !HandBeyondWall(0);
		// Hysteresis: start aiming past 0.6, keep aiming until the stick falls below 0.3 (that is the release).
		const bool pushing = canAim && (input_.move.y > 0.6f || (teleportAiming_ && input_.move.y >= 0.3f));
		const bool trackingLost = teleportAiming_ && !canAim;                  // losing tracking/focus/menu cancels, never commits
		const bool released = teleportAiming_ && canAim && !pushing;           // only a tracked stick release commits
		if (trackingLost) Log(ANDROID_LOG_INFO, "Teleport aim cancelled (tracking, focus or menu)");
		if (released && teleportResult_.valid) {
			teleportPendingFeet_ = teleportResult_.feet;
			fadePhase_ = FadePhase::Out;
			PulseHaptic(0.3f, 0.02f);
		}
		if (!pushing) { teleportAiming_ = false; teleportArcXr_.clear(); return; }
		const XrPosef aim = WithVirtualOrigin(input_.aimPose[0], virtualOrigin_, PlayerOffsetXr());
		const glm::vec3 origin = sceneRenderer_.XrPositionToGame(glm::vec3(aim.position.x, aim.position.y, aim.position.z));
		const glm::quat orientation(aim.orientation.w, aim.orientation.x, aim.orientation.y, aim.orientation.z);
		const glm::vec3 direction = sceneRenderer_.XrDirectionToGame(glm::mat3_cast(orientation) * glm::vec3(0.0f, 0.0f, -1.0f));
		teleportResult_ = gameplay::player::EvaluateTeleport(MakeTeleportQueries(), gameplay::player::TeleportConfig{},
			physicsWorld_.PlayerFeetPosition(), origin, direction);
		teleportArcXr_.clear();
		for (const glm::vec3& point : teleportResult_.arc) teleportArcXr_.push_back(sceneRenderer_.GamePositionToXr(point));
		teleportAiming_ = true;
	}

	void AdjustPreference(int step)
	{
		using namespace vr::input;
		switch (menuRow_) {
		case 0: {
			const ComfortProfile order[] = {ComfortProfile::Comfort, ComfortProfile::Balanced, ComfortProfile::Free};
			int index = 1;
			for (int i = 0; i < 3; ++i) if (comfort_.profile == order[i]) index = i;
			if (comfort_.profile == ComfortProfile::Custom) index = step > 0 ? 0 : 2;
			index = (index + step + 3) % 3;
			const bool seated = comfort_.seated;
			const LocomotionMode locomotion = comfort_.locomotion;
			comfort_ = vr::quest_comfort::ProfileSettings(order[index]);
			comfort_.seated = seated;           // posture and locomotion are independent of the profile
			comfort_.locomotion = locomotion;
			break;
		}
		case 1:
			comfort_.locomotion = comfort_.locomotion == LocomotionMode::Continuous ? LocomotionMode::Teleport : LocomotionMode::Continuous;
			teleportAiming_ = false; teleportArcXr_.clear();
			break;
		case 2:
			comfort_.moveSpeed = std::clamp(std::round((comfort_.moveSpeed + 0.2f * step) * 10.0f) / 10.0f, kMinMoveSpeed, kMaxMoveSpeed);
			comfort_.profile = ComfortProfile::Custom;
			break;
		case 3:
			comfort_.turn.mode = comfort_.turn.mode == TurnMode::Smooth ? TurnMode::Snap : TurnMode::Smooth;
			comfort_.profile = ComfortProfile::Custom;
			break;
		case 4:
			vr::quest_comfort::AdjustTurn(comfort_.turn, step);
			comfort_.profile = ComfortProfile::Custom;
			break;
		case 5:
			comfort_.vignette = std::clamp(std::round((comfort_.vignette + 0.1f * step) * 10.0f) / 10.0f, 0.0f, 1.0f);
			comfort_.profile = ComfortProfile::Custom;
			break;
		case 6:
			comfort_.seated = !comfort_.seated;
			recenterRequested_ = true;          // switching posture recalibrates the height
			break;
		default:
			recenterRequested_ = true;          // "Recentrar": left or right applies it
			break;
		}
		SaveTurnSettings();
		LogComfort("Comfort preferences changed");
	}

	// ------------------------------------------------------------------------------------------------
	// Immersive pause menu (VR-MENU). The model/navigation is shared logic (src/vr/VrMenuModel.h); this
	// is only its VR presentation: a floating panel, the right-hand pointer, haptics and the pause rules.
	// ------------------------------------------------------------------------------------------------
	using MenuRect = vr::menu::layout::Rect;
	using MenuRowLayout = vr::menu::layout::Row;
	static constexpr float kMenuWidth = vr::menu::layout::Width, kMenuHeight = vr::menu::layout::Height;

	float TextScaleFactor() const { static const float f[] = {1.0f, 1.25f, 1.5f}; return f[std::clamp(textScaleIndex_, 0, 2)]; }

	void LoadMenuPrefs(const std::string& directory)
	{
		privateFilesDir_ = directory;
		menuPrefsPath_ = directory + "/vr_menu_prefs.ini";
		std::ifstream file(menuPrefsPath_);
		std::string line, address;
		bool immersiveMarker = false;
		std::optional<bool> savedSubtitles, savedCaptions;
		while (std::getline(file, line)) {
			const auto eq = line.find('=');
			if (eq == std::string::npos) continue;
			const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
			if (key == "pointer") pointerMode_ = value == "1" ? 1 : 0;
			else if (key == "scene_shader_v2") shaderMode_ = value == "1" ? 1 : 0; // migrate old experimental settings to the native profile
			else if (key == "headlamp") headlampEnabled_ = value != "0";
			else if (key == "dust") dustLevel_ = std::clamp(std::atoi(value.c_str()), 0, 2);
			else if (key == "exposure") exposureLevel_ = std::clamp(std::atoi(value.c_str()), 0, 2);
			else if (key == "effects") audioMix_.effects = vr::audio_prefs::ParseGain(value);
			else if (key == "ambience") audioMix_.ambience = vr::audio_prefs::ParseGain(value);
			else if (key == "music") audioMix_.music = vr::audio_prefs::ParseGain(value);
			else if (key == "hints") hintsEnabled_ = value != "0";
			else if (key == "scares") intenseScares_ = value != "0";
			else if (key == "textscale") textScaleIndex_ = std::clamp(std::atoi(value.c_str()), 0, 2);
			else if (key == "master") masterVolume_ = vr::audio_prefs::ParseGain(value).value_or(0.5f);
			else if (key == "voices") voiceVolume_ = vr::audio_prefs::ParseGain(value).value_or(1.0f);
			else if (key == "address") address = value;
			else if (key == "subtitles") savedSubtitles = value != "0";
			else if (key == "captions") savedCaptions = value != "0";
			else if (key == vr::immersive::kPrefsMarker) immersiveMarker = true;
			else if (key == "watch_sound") watchSound_ = value != "0";
			else if (key == "watch_haptic") watchHaptic_ = value != "0";
		}
		// The former HUD choices (watch_mode, missions_mode) are no longer read.
		const auto textPrefs = vr::immersive::ResolveTextPrefs(immersiveMarker, savedSubtitles, savedCaptions);
		subtitlesOn_ = textPrefs.subtitles;
		captionsOn_ = textPrefs.captions;
		if (!address.empty()) menu_.SetAddress(address);
		hud_.SetTextScale(TextScaleFactor());
		vr::menu::Bindings bindings;
		bindings.start = [this] {
			if (runClock_.Finished()) RestartRun();
			BeginPlay();
		};
		bindings.returnTitle = [this] { ReturnTitle(); };
		bindings.resume = [] {};
		bindings.quit = [this] { Log(ANDROID_LOG_INFO, "Menu: quit requested"); if (app_ && app_->activity) ANativeActivity_finish(app_->activity); };
		bindings.adjust = [this](const std::string& id, int step) { MenuAdjust(id, step); };
		bindings.activate = [this](const std::string& id) { MenuActivate(id); };
		bindings.enabled = [this](const std::string& id) { return MenuEnabled(id); };
		bindings.addressValid = [](const std::string& address) {
			const std::string full = address.find(':') == std::string::npos ? address + ":" + std::to_string(netgame::kPuertoPorDefecto) : address;
			std::string host, error; uint16_t port = 0; return netgame::ParseEndpoint(full, host, port, error);
		};
		menu_.SetBindings(std::move(bindings));
	}

	void SaveMenuPrefs() const
	{
		if (menuPrefsPath_.empty()) return;
		std::ofstream file(menuPrefsPath_, std::ios::trunc);
		if (!file) return;
		file << "scene_shader_v2=" << shaderMode_ << "\npointer=" << pointerMode_ << "\nhints=" << (hintsEnabled_ ? 1 : 0) << "\nscares=" << intenseScares_ << "\ntextscale=" << textScaleIndex_
			<< "\nsubtitles=" << (subtitlesOn_ ? 1 : 0) << "\ncaptions=" << (captionsOn_ ? 1 : 0) << "\nmaster=" << masterVolume_ << "\nvoices=" << voiceVolume_ << "\naddress=" << menu_.Address()
			<< '\n' << vr::immersive::kPrefsMarker << "=1" << "\nwatch_sound=" << watchSound_
			<< "\nwatch_haptic=" << watchHaptic_ << "\nheadlamp=" << headlampEnabled_ << "\ndust=" << dustLevel_ << "\nexposure=" << exposureLevel_ << "\n";
		// Missing channels inherit the project's editor_mix.json, including future changes.
		if (audioMix_.effects) file << "effects=" << *audioMix_.effects << '\n';
		if (audioMix_.ambience) file << "ambience=" << *audioMix_.ambience << '\n';
		if (audioMix_.music) file << "music=" << *audioMix_.music << '\n';
	}

	void ApplyAudioPrefs()
	{
		if (!audioReady_) return;
		audio_.setMasterVolume(masterVolume_);
		audio_.setOneShotVolume(voiceVolume_);
		const auto& settings = audio_.editorSettings();
		audio_.setMix(audioMix_.effects.value_or(settings.effects), audioMix_.ambience.value_or(settings.ambience),
			audioMix_.music.value_or(settings.musicGain));
	}

	bool MenuEnabled(const std::string& id) const
	{
		if (id == "net.host" || id == "net.connect") return !networkGame_.IsOnline();
		if (id == "net.disconnect") return networkGame_.IsOnline();
		if (id == "net.join") return !networkGame_.IsOnline();
		if (id == "gfx.exposure") return !sceneRenderer_.SharedShaderActive();
		if (id == "audio.music") return audioReady_ && (audio_.hasSound("editor_music") ||
			audio_.hasSound("editor_music_start") || audio_.hasSound("editor_music_middle") ||
			audio_.hasSound("editor_music_end"));
		if (id == "acc.tutorial.reset") return true;
		if (id == "notes") return !storyJournal_.Empty();
		return true;
	}

	std::string MenuValue(const std::string& id) const
	{
		char text[64];
		if (id == "vr.profile") return ProfileName(comfort_.profile);
		if (id == "vr.locomotion") return comfort_.locomotion == vr::input::LocomotionMode::Teleport ? "Teletransporte" : "Continuo";
		if (id == "vr.walkspeed") { std::snprintf(text, sizeof(text), "%.1f m/s", comfort_.moveSpeed); return text; }
		if (id == "vr.turnmode") return comfort_.turn.mode == vr::input::TurnMode::Snap ? "Por saltos" : "Continuo";
		if (id == "vr.turnspeed") {
			if (comfort_.turn.mode == vr::input::TurnMode::Snap) std::snprintf(text, sizeof(text), "%.0f grados", comfort_.turn.snapDegrees);
			else std::snprintf(text, sizeof(text), "%.0f grados/s", comfort_.turn.smoothDegreesPerSecond);
			return text;
		}
		if (id == "vr.vignette") { std::snprintf(text, sizeof(text), "%.0f %%", comfort_.vignette * 100.0f); return text; }
		if (id == "vr.posture") return comfort_.seated ? "Sentado" : "De pie";
		if (id == "gfx.shader") return shaderMode_ == 0 ? "Quest (atmósfera)" : (sceneRenderer_.SharedShaderAvailable() ? "PC (pruebas, lento)" : "PC (no disponible)");
		if (id == "gfx.headlamp") return headlampEnabled_ ? "Encendida" : "Apagada";
		if (id == "gfx.dust") return dustLevel_ == 0 ? "No" : dustLevel_ == 1 ? "Suave (64)" : "Normal (96)";
		if (id == "gfx.exposure") return exposureLevel_ == 0 ? "Más oscuro" : exposureLevel_ == 1 ? "Original" : "Más claro";
		if (id == "gfx.pointer") return pointerMode_ == 0 ? "Siempre" : "Al apuntar a algo";
		if (id == "audio.master") { std::snprintf(text, sizeof(text), "%.0f %%", masterVolume_ * 100.0f); return text; }
		if (id == "audio.voices") { std::snprintf(text, sizeof(text), "%.0f %%", voiceVolume_ * 100.0f); return text; }
		if (id == "audio.effects" || id == "audio.ambience" || id == "audio.music") {
			const auto& settings = audio_.editorSettings();
			if (id == "audio.music" && !MenuEnabled(id)) return "Sin pista disponible";
			const float gain = id == "audio.effects" ? audioMix_.effects.value_or(settings.effects)
				: id == "audio.ambience" ? audioMix_.ambience.value_or(settings.ambience)
				: audioMix_.music.value_or(settings.musicGain);
			std::snprintf(text, sizeof(text), "%.0f %%", gain * 100.0f); return text;
		}
		if (id == "acc.textsize") return textScaleIndex_ == 0 ? "Normal" : textScaleIndex_ == 1 ? "Grande" : "Muy grande";
		if (id == "watch.sound") return watchSound_ ? "Sí" : "No";
		if (id == "watch.haptic") return watchHaptic_ ? "Sí" : "No";
		if (id == "acc.hints") return hintsEnabled_ ? "Activadas" : "Desactivadas";
		if (id == "acc.scares") return intenseScares_ ? "Activados" : "Desactivados";
		if (id == "acc.subtitles") return subtitlesOn_ ? "Sí" : "No";
		if (id == "acc.captions") return captionsOn_ ? "Sí" : "No";
		if (id == "acc.tutorial") return tutorialDone_ ? "Completado" : "Activo";
		return "";
	}

	std::string MenuInfoText(const std::string& id, const std::string& fallback) const
	{
		if (id == "net.status") {
			const auto d = networkGame_.GetDiagnosticInfo();
			std::string text = "Estado: " + d.modo + " - " + d.estado;
			if (!d.endpoint.empty()) text += " (" + d.endpoint + ")";
			return menuNetMessage_.empty() ? text : text + " | " + menuNetMessage_;
		}
		if (id == "update.status") return updateNotice_;
		if (id == "run.status") return runClock_.NightText() + " | Tiempo real " + runClock_.Text()
			+ (runClock_.Overtime() ? " (EXTRA)" : " / 10:00")
			+ " | Cordura " + std::to_string(static_cast<int>(sanity_.Percent() + .5f)) + "%";
		if (id == "net.players") {
			const auto d = networkGame_.GetDiagnosticInfo();
			char text[96]; std::snprintf(text, sizeof(text), "Jugadores remotos conectados: %zu   Tu número: %u", d.remotos, static_cast<unsigned>(d.peerLocal));
			return text;
		}
		return fallback;
	}

	void MenuAdjust(const std::string& id, int step)
	{
		static const std::pair<const char*, int> vrRows[] = {{"vr.profile", 0}, {"vr.locomotion", 1}, {"vr.walkspeed", 2}, {"vr.turnmode", 3}, {"vr.turnspeed", 4}, {"vr.vignette", 5}, {"vr.posture", 6}};
		for (const auto& [name, row] : vrRows) if (id == name) { menuRow_ = row; AdjustPreference(step); if (row == 6) PlaceMenu(); return; }
		if (id == "gfx.shader") { shaderMode_ = 1 - shaderMode_; sceneRenderer_.SetSharedShader(shaderMode_ == 1); }
		else if (id == "gfx.headlamp") headlampEnabled_ = !headlampEnabled_;
		else if (id == "gfx.dust") dustLevel_ = (dustLevel_ + step + 3) % 3;
		else if (id == "gfx.exposure") {
			exposureLevel_ = (exposureLevel_ + step + 3) % 3;
			sceneRenderer_.SetAtmosphereExposure(vr::atmosphere::Exposure(exposureLevel_));
		}
		else if (id == "gfx.pointer") pointerMode_ = 1 - pointerMode_;
		else if (id == "audio.master") { masterVolume_ = std::clamp(std::round((masterVolume_ + 0.1f * step) * 10.0f) / 10.0f, 0.0f, 1.0f); ApplyAudioPrefs(); }
		else if (id == "audio.voices") { voiceVolume_ = std::clamp(std::round((voiceVolume_ + 0.1f * step) * 10.0f) / 10.0f, 0.0f, 1.0f); ApplyAudioPrefs(); }
		else if (id == "audio.effects" || id == "audio.ambience" || id == "audio.music") {
			const auto& settings = audio_.editorSettings();
			auto& gain = id == "audio.effects" ? audioMix_.effects : id == "audio.ambience" ? audioMix_.ambience : audioMix_.music;
			const float fallback = id == "audio.effects" ? settings.effects : id == "audio.ambience" ? settings.ambience : settings.musicGain;
			gain = vr::audio_prefs::StepGain(gain.value_or(fallback), step);
			ApplyAudioPrefs();
		}
		else if (id == "acc.textsize") { textScaleIndex_ = (textScaleIndex_ + step + 3) % 3; hud_.SetTextScale(TextScaleFactor()); }
		else if (id == "watch.sound") watchSound_ = !watchSound_;
		else if (id == "watch.haptic") watchHaptic_ = !watchHaptic_;
		else if (id == "acc.hints") hintsEnabled_ = !hintsEnabled_;
		else if (id == "acc.scares") intenseScares_ = !intenseScares_;
		else if (id == "acc.subtitles") subtitlesOn_ = !subtitlesOn_;
		else if (id == "acc.captions") captionsOn_ = !captionsOn_;
		else if (id == "acc.tutorial") {
			tutorialDone_ = !tutorialDone_;
			std::ofstream file(tutorialPath_, std::ios::trunc);
			if (file && tutorialDone_) file << "done=1\n";
			if (!tutorialDone_) ResetTutorial();
		}
		else return;
		SaveMenuPrefs();
		char line[120]; std::snprintf(line, sizeof(line), "Menu: %s -> %s", id.c_str(), MenuValue(id).c_str());
		Log(ANDROID_LOG_INFO, line);
	}

	void MenuActivate(const std::string& id)
	{
		if (id == "notes") {
			if (!storyJournal_.Empty()) { openNote_ = storyJournal_.Step(game::story::kNoteCount - 1, 1); noteAnchored_ = false; }
		}
		else if (id == "vr.recenter") { recenterRequested_ = true; menuReplace_ = true; Log(ANDROID_LOG_INFO, "Menu: recenter"); }
		else if (id == "acc.tutorial.reset") {
			tutorialDone_ = false; ResetTutorial();
			std::ofstream file(tutorialPath_, std::ios::trunc);
			Log(ANDROID_LOG_INFO, "Menu: tutorial reset");
		}
		else if (id == "net.host") {
			netgame::NetworkConfig config; std::string error;
			if (runtimeui::BuildNetworkStartRequest(1, "Quest", "", static_cast<int>(netgame::kPuertoPorDefecto), config, error)) { StartNetwork(config); menuNetMessage_.clear(); Log(ANDROID_LOG_INFO, "Menu: hosting LAN game"); }
			else menuNetMessage_ = error;
		}
		else if (id == "net.join") {
			const std::string address = menu_.Address();
			const auto colon = address.rfind(':');
			const std::string ip = colon == std::string::npos ? address : address.substr(0, colon);
			const int port = colon == std::string::npos ? static_cast<int>(netgame::kPuertoPorDefecto) : std::atoi(address.c_str() + colon + 1);
			netgame::NetworkConfig config; std::string error;
			if (runtimeui::BuildNetworkStartRequest(2, "Quest", ip.c_str(), port, config, error)) {
				StartNetwork(config); menuNetMessage_.clear(); SaveMenuPrefs();
				Log(ANDROID_LOG_INFO, ("Menu: connecting to " + address).c_str());
			} else menuNetMessage_ = error;
		}
		else if (id == "net.disconnect") { StopNetwork(); menuNetMessage_.clear(); Log(ANDROID_LOG_INFO, "Menu: disconnected"); }
	}

	// Title camera is independent of the physics player, but uses the same
	// stereo poses and a single rigid tracking-space transform for both eyes.
	const vr::space::VirtualOriginTransform& MenuViewOrigin() const
	{
		return titleMode_ && titleRigReady_ ? titleOrigin_ : virtualOrigin_;
	}
	glm::vec3 MenuViewOffset() const { return titleMode_ && titleRigReady_ ? glm::vec3(0) : PlayerOffsetXr(); }
	vr::space::RigPose RawHead() const
	{
		const auto& p = lastGameHeadPose_;
		return {{p.position.x,p.position.y,p.position.z},{p.orientation.w,p.orientation.x,p.orientation.y,p.orientation.z}};
	}
	void EstablishTitleRig()
	{
		if (!titleMode_ || titleRigReady_ || !headOrientationValid_) return;
		namespace corridor = vr::menu::corridor;
		titleRigReady_ = vr::menu::space::EstablishTitle(titleOrigin_, RawHead(),
			sceneRenderer_.GamePositionToXr(corridor::Eye), sceneRenderer_.GameDirectionToXr(corridor::Heading));
	}
	void PlaceMenu()
	{
		if (!headOrientationValid_ || (titleMode_ && !titleRigReady_)) { menuReplace_ = true; return; }
		if (titleMode_) {
			// Presentation anchor is attached to the corridor, never to the user's gaze.
			namespace corridor = vr::menu::corridor;
			const auto heading = sceneRenderer_.GameDirectionToXr(corridor::Heading);
			const auto orientation = glm::angleAxis(std::atan2(-heading.x, -heading.z), glm::vec3(0,1,0));
			menuPanelWorld_ = vr::menu::space::Place(
				{sceneRenderer_.GamePositionToXr(corridor::Eye), orientation}, corridor::MenuDistance);
		} else {
			menuPanelWorld_ = vr::menu::space::Place(
				vr::space::ApplyVirtualOrigin(RawHead(), MenuViewOrigin(), MenuViewOffset()));
		}
		menuPanelPlaced_ = true;
		menuReplace_ = false;
	}
	float TitleBoundaryFade() const
	{
		if (!titleMode_) return 0.0f;
		if (!titleRigReady_ || !headOrientationValid_) return 1.0f;
		const auto head = vr::space::ApplyVirtualOrigin(RawHead(), titleOrigin_, glm::vec3(0));
		return vr::menu::corridor::BoundaryFade(sceneRenderer_.XrPositionToGame(head.position));
	}

	void BeginPlay()
	{
		const bool first = !runClock_.Running() && !runClock_.Finished();
		if (first) {
			runClock_.Start();
			hiritiDirector_.ResetHorror();
			horrorKeyRequested_ = false;
			if (networkGame_.IsHosting() && networkGame_.HasSessionPhase() &&
				networkGame_.CurrentSessionPhase() == netgame::SessionPhase::Waiting) {
				networkGame_.PublishSessionPhase(netgame::SessionPhase::Intro);
				// Quest has no forced camera or phone cinematic; its host explicitly starts directly into play.
				networkGame_.PublishSessionPhase(netgame::SessionPhase::Active);
			}
			endingMusicStarted_ = false;
			if (audioReady_) audio_.resetMusicCursor();
			// Same greeting as the desktop intro (Quest has no phone to pick up). Late joiners skip it.
			if (!networkGame_.IsClient()) TriggerQuestHirityDialogue("intro.awake_new");
		}
		// V7.2: seat the real head over the spawn capsule once per match. This used to live inside the
		// "first play" branch, so a LAN client whose authoritative clock was already running (late join, or
		// the host started while the client sat in the title) kept an arbitrary tracking offset: the head
		// ended up inside a wall, the head guard blacked the view out and the player looked "stuck".
		if (!spawnPlaced_ && headOrientationValid_) {
			spawnHeadingAligned_ = vr::space::AlignSpawnHeading(virtualOrigin_, RawHead());
			const auto head = vr::space::ApplyVirtualOrigin(RawHead(), virtualOrigin_, glm::vec3(0));
			virtualOrigin_.translation -= glm::vec3(head.position.x, comfort_.seated ? head.position.y : 0.0f, head.position.z);
			spawnPlaced_ = true;
			UpdateVirtualHeadDerivedState();
		}
		titleMode_ = titleRigReady_ = menuPanelPlaced_ = false;
		menuVisibility_ = 0;
		menuTransitionFade_ = 1.0f;
		watchDelta_.Reset();
	}
	void ReturnTitle()
	{
		// V7.2: MENU PRINCIPAL ends the local match (leaves/closes the LAN session, drops the held object,
		// rebuilds the authored world). Pausing and resuming is the REANUDAR path, which never reaches here.
		RestartRun();
		titleMode_ = true;
		titleRigReady_ = menuPanelPlaced_ = false;
		menuReplace_ = true;
		menuVisibility_ = 0;
		menuTransitionFade_ = 1.0f;
	}

	float MenuPixelToMeter() const { return 0.00115f * (1.0f + 0.5f * (TextScaleFactor() - 1.0f)); }

	void OpenMenu()
	{
		PlaceMenu();
		RefreshUpdateNotice();
		menu_.Open();
		ResetMenuPagePresentation();
		throwChargeActive_ = false; throwChargeSeconds_ = 0.0f;   // no throw can fire from the menu
		teleportAiming_ = false; teleportArcXr_.clear();
		Log(ANDROID_LOG_INFO, networkGame_.IsOnline() ? "Menu opened (online: local pause, simulation continues)" : "Menu opened (single player: simulation paused)");
	}

	void OnMenuClosed()
	{
		SaveMenuPrefs();
		menuCloseGuard_ = true; menuGuardSeconds_ = 0.0f;   // neutralize held inputs until they are released
		throwChargeActive_ = false; throwChargeSeconds_ = 0.0f;
		Log(ANDROID_LOG_INFO, "Menu closed");
	}

	void LayoutMenu(const std::vector<vr::menu::Row>& rows)
	{
		menuLayout_ = vr::menu::layout::MakePage(rows.size(), menu_.CurrentPage() == vr::menu::Page::Connect,
			menu_.CurrentPage() == vr::menu::Page::Main, menu_.CurrentPage() == vr::menu::Page::Title);
	}

	static bool Inside(const MenuRect& r, float x, float y) { return vr::menu::layout::Inside(r, x, y); }

	void ResetMenuPagePresentation()
	{
		menuHover_ = -1;
		menuHoverSide_ = 0;
		menuPointerOnPanel_ = false;
		std::fill(menuRowAnim_.begin(), menuRowAnim_.end(), 0.0f);
	}

	void UpdateMenu(float deltaSeconds)
	{
		namespace vm = vr::menu;
		const auto initialPage = menu_.CurrentPage();
		// Debug aid for visual checks without controllers: `adb shell setprop debug.escapetheuab.menu 1` opens the menu once.
		if (!menuDebugChecked_ && gameplayReady_ && headOrientationValid_) {
			menuDebugChecked_ = true;
			char value[PROP_VALUE_MAX] = {};
			if (!menu_.IsOpen() && __system_property_get("debug.escapetheuab.menu", value) > 0 && value[0] == '1') OpenMenu();
		}
		if (input_.leftMenu.pressed && gameplayReady_ && sessionState_ == XR_SESSION_STATE_FOCUSED) {
			if (puzzleCodeEntryOpen_) {
				puzzleCodeEntryOpen_ = false; puzzleCodePending_ = false; puzzleCodeMessage_.clear();
				if (broomPuzzle_) broomPuzzle_->cerradura().Clear();
			}
			else if (menu_.IsOpen()) menu_.Back();
			else if (headOrientationValid_) OpenMenu();
		}
		if (menu_.IsOpen() && input_.rightB.pressed && sessionState_ == XR_SESSION_STATE_FOCUSED) menu_.Back();
		if (menuWasOpen_ && !menu_.IsOpen()) OnMenuClosed();
		menuWasOpen_ = menu_.IsOpen();
		if (titleMode_ && gameplayReady_ && sessionState_ == XR_SESSION_STATE_FOCUSED) EstablishTitleRig();
		if (menu_.IsOpen() && menuReplace_ && sessionState_ == XR_SESSION_STATE_FOCUSED) PlaceMenu();

		const float target = menu_.IsOpen() ? 1.0f : 0.0f;
		if (menuVisibility_ < target) menuVisibility_ = std::min(target, menuVisibility_ + deltaSeconds / 0.18f);
		else if (menuVisibility_ > target) menuVisibility_ = std::max(target, menuVisibility_ - deltaSeconds / 0.12f);

		if (menuCloseGuard_ && !menu_.IsOpen()) {
			menuGuardSeconds_ += deltaSeconds;
			const bool neutral = !input_.rightTrigger.down && !input_.rightGrip.down && !input_.rightA.down && !input_.rightB.down &&
				std::abs(input_.turnStickX) < comfort_.turn.deadzone && std::abs(input_.turnStickY) < comfort_.turn.deadzone && std::hypot(input_.move.x, input_.move.y) < 0.15f;
			if (neutral && menuVisibility_ <= 0.0f && menuTransitionFade_ <= 0.0f) menuCloseGuard_ = false;   // no timeout: held input stays ignored until released
		}
		menuBlocking_ = titleMode_ || menu_.IsOpen() || menuVisibility_ > 0.001f || menuCloseGuard_;
		menuPointerOnPanel_ = menuRayValid_ = false;
		if (!menu_.IsOpen()) { menuStickX_.Update(false, 0.0f); menuStickY_.Update(false, 0.0f); menuHover_ = -1; return; }

		// Do not change the matrix on head motion, page navigation or fade.
		if (!menuPanelPlaced_ || !headOrientationValid_ || sessionState_ != XR_SESSION_STATE_FOCUSED) return;
		const auto menuHead = vr::space::ApplyVirtualOrigin(RawHead(), MenuViewOrigin(), MenuViewOffset());
		const bool facingPanel = TitleBoundaryFade() < 0.5f && vr::menu::space::FrontSide(menuPanelWorld_, menuHead.position)
			&& glm::dot(vr::space::HorizontalHeadForward(menuHead.orientation),
				glm::normalize(glm::vec3(menuPanelWorld_[3]) - menuHead.position)) > 0.1f;

		const auto rows = menu_.Rows();
		const auto laidOutPage = menu_.CurrentPage();
		if (laidOutPage != initialPage) ResetMenuPagePresentation();
		LayoutMenu(rows);
		const int previousHover = menuHover_;
		menuHover_ = -1; menuHoverSide_ = 0;
		if (input_.aimTracked[1] && facingPanel) {
			menuRayValid_ = true;
			const XrPosef aim = WithVirtualOrigin(input_.aimPose[1], MenuViewOrigin(), MenuViewOffset());
			const glm::vec3 origin(aim.position.x, aim.position.y, aim.position.z);
			const glm::quat aq(aim.orientation.w, aim.orientation.x, aim.orientation.y, aim.orientation.z);
			const glm::vec3 direction = aq * glm::vec3(0.0f, 0.0f, -1.0f);
			const glm::mat4 inverse = glm::inverse(menuPanelWorld_);
			const glm::vec3 lo = glm::vec3(inverse * glm::vec4(origin, 1.0f)), ld = glm::vec3(inverse * glm::vec4(direction, 0.0f));
			menuRayOrigin_ = origin; menuRayTip_ = origin + direction * 1.6f;
			if (ld.z < -1.0e-4f) {
				const float t = -lo.z / ld.z;
				if (t > 0.05f && t < 4.0f) {
					const glm::vec3 hit = lo + ld * t;
					// `inverse` already maps world space to the un-scaled panel space, so only the pixel size remains.
					const float px = hit.x / MenuPixelToMeter(), py = -hit.y / MenuPixelToMeter();
					if (std::abs(px) < kMenuWidth * 0.5f && std::abs(py) < kMenuHeight * 0.5f) {
						const int hitRow = vr::menu::layout::HitRow(menuLayout_, px, py);
						if (hitRow >= 0 && static_cast<std::size_t>(hitRow) < rows.size() &&
							vm::Model::Selectable(rows[static_cast<std::size_t>(hitRow)])) {
							menuHover_ = hitRow;
							menuPointerOnPanel_ = true;
							menuRayTip_ = origin + direction * t;
							if (rows[static_cast<std::size_t>(hitRow)].kind == vm::RowKind::Choice)
								menuHoverSide_ = Inside(menuLayout_[static_cast<std::size_t>(hitRow)].left, px, py) ? -1 : 1;
						}
					}
				}
			}
		}
		if (menuHover_ >= 0) {
			menu_.Select(menuHover_);
			if (menuHover_ != previousHover) PulseHaptic(0.12f, 0.008f);
		}

		// Joystick alternative: up/down moves, left/right adjusts the selected choice (or moves on the keypad).
		const int vertical = menuStickY_.Update(input_.turnActive && facingPanel, -input_.turnStickY);
		const int horizontal = menuStickX_.Update(input_.turnActive && facingPanel, input_.turnStickX);
		if (vertical) menu_.Move(0, vertical);
		if (horizontal) {
			const auto current = menu_.Rows();
			const int selected = menu_.Selected();
			if (selected >= 0 && selected < static_cast<int>(current.size()) && current[static_cast<std::size_t>(selected)].kind == vm::RowKind::Choice) { menu_.Adjust(selected, horizontal); PulseHaptic(0.3f, 0.02f); }
			else menu_.Move(horizontal, 0);
		}
		// Confirm: right trigger (on the pointed row) or A (on the selected row).
		const bool confirmPointer = input_.rightTrigger.pressed && menuHover_ >= 0;
		const bool confirmButton = input_.rightA.pressed && facingPanel;
		if (confirmPointer || confirmButton) {
			const int index = confirmPointer ? menuHover_ : menu_.Selected();
			const auto current = menu_.Rows();
			if (index >= 0 && index < static_cast<int>(current.size())) {
				if (current[static_cast<std::size_t>(index)].kind == vm::RowKind::Choice) menu_.Adjust(index, confirmPointer ? (menuHoverSide_ < 0 ? -1 : 1) : 1);
				else menu_.Activate(index);
				PulseHaptic(0.4f, 0.03f);
			}
		}
		if (!menu_.IsOpen()) {
			if (menuWasOpen_) { OnMenuClosed(); menuWasOpen_ = false; }
			// Preserve the previous canvas for its closing fade.
			return;
		}
		if (!menuPanelPlaced_) return; // returning to title places a fresh anchor next frame
		if (menu_.CurrentPage() != laidOutPage) {
			ResetMenuPagePresentation();
			LayoutMenu(menu_.Rows());
		}
		BuildMenuCanvas(deltaSeconds);
	}

	void BuildMenuCanvas(float deltaSeconds)
	{
		namespace vm = vr::menu;
		const glm::vec4 paper(230.f/255,227.f/255,216.f/255,1), quiet(170.f/255,178.f/255,166.f/255,1),
			faint(.53f,.53f,.51f,1), warm(233.f/255,193.f/255,110.f/255,1), danger(.99f,.47f,.37f,1);
		const auto rows=menu_.Rows();
		const auto page=menu_.CurrentPage();
		const bool title=page==vm::Page::Title, pause=page==vm::Page::Main;
		const bool root=title||pause, keypad=page==vm::Page::Connect;
		const bool online=networkGame_.IsOnline();
		if (menuRowAnim_.size()<rows.size()) menuRowAnim_.resize(rows.size(),0);
		hud_.CanvasBegin();
		// Rasterise only the letters and their small outline: no backdrop plane,
		// not even a translucent gradient. Real room details remain visible.
		const auto text=[&](float x,float y,float w,float h,const std::string& value,float scale,const glm::vec4& c,bool centered) {
			scale=vr::menu::layout::FitScale(scale,hud_.CanvasTextWidth(value,scale),
				hud_.CanvasLineHeight(scale),w-6,h-6);
			const float left=centered?x-hud_.CanvasTextWidth(value,scale)*.5f:x;
			const float top=y+(h-hud_.CanvasLineHeight(scale))*.5f;
			const float edge=std::clamp(scale*.7f,1.0f,2.2f);
			const glm::vec4 shadow(.008f,.009f,.012f,.94f*c.a);
			for (const glm::vec2& offset : {glm::vec2(-edge,0),glm::vec2(edge,0),glm::vec2(0,-edge),glm::vec2(0,edge)})
				hud_.CanvasText(left+offset.x,top+offset.y,value,scale,shadow);
			hud_.CanvasText(left,top,value,scale,c);
		};
		const auto label=[&](float x,float y,float w,float h,const std::string& value,float scale,const glm::vec4& c){
			text(x,y,w,h,value,scale,c,false);
		};
		const auto center=[&](float x,float y,float w,float h,const std::string& value,float scale,const glm::vec4& c){
			text(x,y,w,h,value,scale,c,true);
		};
		if (title) {
			center(0,-332,560,26,"UAB  /  VGI",1.85f,quiet);
			center(0,-300,820,70,"ESCAPE",4.9f,paper);
			center(0,-230,820,70,"THE UAB",4.9f,warm);
		} else if (pause) {
			center(0,-310,760,26,online?"PAUSA  /  LAN EN CURSO":"PAUSA",1.85f,quiet);
			center(0,-274,820,75,"SECTOR EN PAUSA",4.15f,paper);
		} else {
			center(0,-320,840,31,"ESCAPE THE UAB",1.85f,warm);
			center(0,-277,850,66,vm::PageTitle(page),3.7f,paper);
		}

		if (keypad) {
			hud_.CanvasRect(-290,-137,290,-135,glm::vec4(quiet.r,quiet.g,quiet.b,.62f));
			center(0,-187,670,48,menu_.Address().empty()?"Introduce IP:puerto":menu_.Address(),2.45f,paper);
			center(0,-127,820,34,"Misma red Wi-Fi o Tailscale",1.6f,quiet);
		}
		// Voluntary consultation: the pause page repeats what the wrists show (the clock is in run.status).
		if (pause && gameplayReady_) {
			const auto mission=CurrentMission();
			center(0,-200,860,34,std::string("MISIÓN: ")+mission.title+(mission.progress.empty()?"":"  ("+mission.progress+")"),2.0f,warm);
			center(0,-168,860,30,!missionHint_.empty()&&mission.id==game::objectives::Id::Chemical
				?"PISTA: "+missionHint_:std::string(mission.detail),1.6f,paper);
		}
		for (std::size_t i=0;i<rows.size() && i<menuLayout_.size();++i) {
			const auto& row=rows[i];
			const auto& cell=menuLayout_[i];
			const auto r=cell.rect;
			const float cx=(r.x0+r.x1)*.5f, w=r.x1-r.x0, h=r.y1-r.y0;
			const bool selected=static_cast<int>(i)==menu_.Selected() && vm::Model::Selectable(row);
			float& anim=menuRowAnim_[i];
			anim+=((selected?1.0f:0.0f)-anim)*std::min(1.0f,14.0f*std::max(0.0f,deltaSeconds));
			if (row.kind==vm::RowKind::Info) {
				const auto info=MenuInfoText(row.id,row.label);
				if (!info.empty()) center(cx,r.y0,w-16,h,info,1.7f,paper);
				continue;
			}
			const glm::vec4 active=row.danger && !root?danger:warm;
			const glm::vec4 idle=row.danger?glm::vec4(.78f,.69f,.65f,1):quiet;
			const glm::vec4 ink=!row.enabled?faint:glm::mix(idle,paper,anim);
			if (row.kind==vm::RowKind::Choice) {
				// Flat settings table: no nested boxes or decorative tiles.
				hud_.CanvasRect(r.x0+14,r.y1+2,r.x1-14,r.y1+3,glm::vec4(quiet.r,quiet.g,quiet.b,.15f));
				if (selected) {
					hud_.CanvasRect(r.x0+14,r.y1+2,r.x1-14,r.y1+3,glm::vec4(active.r,active.g,active.b,.70f));
				}
				label(r.x0+20,r.y0+3,cell.left.x0-r.x0-38,h-6,row.label,2.25f,ink);
				const bool hoverLeft=menuHover_==static_cast<int>(i)&&menuHoverSide_<0;
				const bool hoverRight=menuHover_==static_cast<int>(i)&&menuHoverSide_>0;
				center((cell.left.x0+cell.left.x1)*.5f,r.y0+3,cell.left.x1-cell.left.x0-8,h-6,"<",2.65f,hoverLeft?active:quiet);
				center((cell.right.x0+cell.right.x1)*.5f,r.y0+3,cell.right.x1-cell.right.x0-8,h-6,">",2.65f,hoverRight?active:quiet);
				center((cell.left.x1+cell.right.x0)*.5f,r.y0+3,cell.right.x0-cell.left.x1-12,h-6,MenuValue(row.id),2.1f,selected?active:ink);
			} else if (keypad) {
				// The keypad alone has individual key surfaces, as required
				// to indicate its actual three-column spatial hit regions.
				hud_.CanvasRect(r.x0,r.y0,r.x1,r.y1,glm::vec4(.09f,.09f,.09f,.80f));
				if (selected) hud_.CanvasRect(r.x0+8,r.y1-3,r.x1-8,r.y1,active);
				center(cx,r.y0+3,w-20,h-6,row.label,2.5f,selected?active:ink);
			} else {
				// The same lettering and gold selection, balanced for the binocular field of view.
				const float offset=5.0f*anim;
				center(cx+offset,r.y0+1,w-24-offset,h-6,row.label,root?3.4f:2.75f,
					row.enabled?glm::mix(paper,warm,anim):faint);
			}
		}
#ifdef ENTORNVGI_VERSION
		const std::string versionText=std::string("v")+ENTORNVGI_VERSION+"  /  "+ENTORNVGI_COMMIT;
#else
		const std::string versionText="EscapeTheUAB";
#endif
		center(0,291,820,20,title?versionText + "  " + MenuInfoText("update.status", ""):versionText,1.4f,quiet);
		center(0,324,850,23,title?"GATILLO / A   Seleccionar     JOYSTICK   Navegar":"GATILLO / A   Seleccionar     B   Volver",1.62f,paper);
	}

	// Measurement of the virtual turn (VR-LOCO-06): what the stick gave, what the dead zone left, and the
	// angular speed actually applied, averaged over the frames where the stick was deflected.
	void TraceTurn(float rawX, float appliedYawRadians, float deltaSeconds)
	{
		namespace vi = vr::input;
		const float magnitude = std::min(std::abs(rawX), 1.0f);
		const float dz = comfort_.turn.deadzone;
		const float scaled = magnitude <= dz ? 0.0f : (magnitude - dz) / (1.0f - dz);
		turnTraceTimer_ += deltaSeconds;
		if (magnitude > 0.05f) {
			++turnTraceFrames_;
			turnTraceRawMax_ = std::max(turnTraceRawMax_, magnitude);
			turnTraceScaledSum_ += scaled;
			turnTraceYawSum_ += std::abs(appliedYawRadians);
			turnTraceDtSum_ += deltaSeconds;
			turnTraceDtMax_ = std::max(turnTraceDtMax_, deltaSeconds);
		}
		if (turnTraceTimer_ < 2.0f) return;
		turnTraceTimer_ = 0.0f;
		if (turnTraceFrames_ > 0) {
			char line[300];
			std::snprintf(line, sizeof(line),
				"Turn trace: stick raw max %.2f, after dead zone avg %.2f, configured %.0f deg/s (%s), effective %.1f deg/s over %u frames, dt avg %.4f max %.4f s, focused=%d tracked=%d menu=%d",
				turnTraceRawMax_, turnTraceScaledSum_ / turnTraceFrames_, comfort_.turn.smoothDegreesPerSecond,
				comfort_.turn.mode == vi::TurnMode::Snap ? "snap" : "smooth",
				turnTraceDtSum_ > 0.0f ? turnTraceYawSum_ * 57.29578f / turnTraceDtSum_ : 0.0f, turnTraceFrames_,
				turnTraceDtSum_ / turnTraceFrames_, turnTraceDtMax_,
				sessionState_ == XR_SESSION_STATE_FOCUSED ? 1 : 0, input_.turnActive ? 1 : 0, menuBlocking_ ? 1 : 0);
			Log(ANDROID_LOG_INFO, line);
		}
		turnTraceFrames_ = 0; turnTraceRawMax_ = turnTraceScaledSum_ = turnTraceYawSum_ = turnTraceDtSum_ = turnTraceDtMax_ = 0.0f;
	}

	void PollAnalogButton(XrAction action, XrPath hand, bool& previous, vr::input::ButtonEdges& output, bool& active)
	{
		XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
		info.action = action;
		info.subactionPath = hand;
		XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
		const XrResult result = xrGetActionStateFloat(session_, &info, &state);
		active = XR_SUCCEEDED(result) && state.isActive == XR_TRUE;
		output = vr::input::UpdateAnalogButton(active, state.currentState, previous);
	}

	void PollTrackedPose(XrAction action, XrPath handPath, XrSpace handSpace, XrTime displayTime,
		XrPosef& poseOut, bool& tracked, const char* label, bool& logged)
	{
		XrActionStateGetInfo getInfo{XR_TYPE_ACTION_STATE_GET_INFO};
		getInfo.action = action;
		getInfo.subactionPath = handPath;
		XrActionStatePose poseState{XR_TYPE_ACTION_STATE_POSE};
		if (XR_FAILED(xrGetActionStatePose(session_, &getInfo, &poseState)) || poseState.isActive != XR_TRUE) {
			tracked = false;
			return;
		}
		XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
		if (XR_FAILED(xrLocateSpace(handSpace, appSpace_, displayTime, &location))) { tracked = false; return; }
		const XrSpaceLocationFlags requiredFlags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT |
			XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
		tracked = (location.locationFlags & requiredFlags) == requiredFlags;
		if (!tracked) return;
		const glm::vec3 position(location.pose.position.x, location.pose.position.y, location.pose.position.z);
		const glm::quat orientation(location.pose.orientation.w, location.pose.orientation.x,
			location.pose.orientation.y, location.pose.orientation.z);
		if (!vr::space::IsUsablePose(position, orientation)) { tracked = false; return; }
		poseOut = location.pose;
		const glm::quat normalized = glm::normalize(orientation);
		poseOut.orientation = {normalized.x, normalized.y, normalized.z, normalized.w};
		if (!logged) {
			__android_log_print(ANDROID_LOG_INFO, kLogTag, "OpenXR %s pose is tracked", label);
			logged = true;
		}
	}

	void CreateViewsAndSwapchain()
	{
		uint32_t viewCount = 0;
		CheckXr(xrEnumerateViewConfigurationViews(instance_, systemId_, kViewConfiguration, 0, &viewCount, nullptr), "xrEnumerateViewConfigurationViews", instance_);
		if (viewCount != 2) throw std::runtime_error("Quest primary stereo view count is not two");
		std::vector<XrViewConfigurationView> configViews(viewCount, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
		CheckXr(xrEnumerateViewConfigurationViews(instance_, systemId_, kViewConfiguration, viewCount, &viewCount, configViews.data()), "xrEnumerateViewConfigurationViews", instance_);
		width_ = configViews[0].recommendedImageRectWidth;
		height_ = configViews[0].recommendedImageRectHeight;
		for (const auto& view : configViews) {
			width_ = std::max(width_, view.recommendedImageRectWidth);
			height_ = std::max(height_, view.recommendedImageRectHeight);
		}
		glGetIntegerv(GL_MAX_SAMPLES, &glMaxSamples_);
		char msaaProperty[PROP_VALUE_MAX] = {};
		const int requestedMsaa = __system_property_get("debug.escapetheuab.msaa", msaaProperty) > 0
			? std::atoi(msaaProperty) : 0;
		msaaRequestedSamples_ = requestedMsaa == 4 ? 4 : requestedMsaa == 2 ? 2 : 0;
		__android_log_print(ANDROID_LOG_INFO, kLogTag,
			"MSAA capability: GLES max=%d; OpenXR recommended/max views L=%u/%u R=%u/%u; requested=%d (debug.escapetheuab.msaa)",
			glMaxSamples_, configViews[0].recommendedSwapchainSampleCount, configViews[0].maxSwapchainSampleCount,
			configViews[1].recommendedSwapchainSampleCount, configViews[1].maxSwapchainSampleCount, msaaRequestedSamples_);

		uint32_t formatCount = 0;
		CheckXr(xrEnumerateSwapchainFormats(session_, 0, &formatCount, nullptr), "xrEnumerateSwapchainFormats", instance_);
		std::vector<int64_t> formats(formatCount);
		CheckXr(xrEnumerateSwapchainFormats(session_, formatCount, &formatCount, formats.data()), "xrEnumerateSwapchainFormats", instance_);
		const auto chooseFormat = [&formats](int64_t candidate) { return std::find(formats.begin(), formats.end(), candidate) != formats.end(); };
		if (chooseFormat(GL_SRGB8_ALPHA8)) format_ = GL_SRGB8_ALPHA8;
		else if (chooseFormat(GL_RGBA8)) format_ = GL_RGBA8;
		else throw std::runtime_error("OpenXR runtime exposes no supported GLES color format");

		XrSwapchainCreateInfo swapchainInfo{XR_TYPE_SWAPCHAIN_CREATE_INFO};
		swapchainInfo.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
		swapchainInfo.format = format_;
		swapchainInfo.sampleCount = 1;
		swapchainInfo.width = width_;
		swapchainInfo.height = height_;
		swapchainInfo.faceCount = 1;
		swapchainInfo.arraySize = viewCount;
		swapchainInfo.mipCount = 1;
		CheckXr(xrCreateSwapchain(session_, &swapchainInfo, &swapchain_), "xrCreateSwapchain", instance_);
		uint32_t imageCount = 0;
		CheckXr(xrEnumerateSwapchainImages(swapchain_, 0, &imageCount, nullptr), "xrEnumerateSwapchainImages", instance_);
		swapchainImages_.resize(imageCount, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
		CheckXr(xrEnumerateSwapchainImages(swapchain_, imageCount, &imageCount, reinterpret_cast<XrSwapchainImageBaseHeader*>(swapchainImages_.data())), "xrEnumerateSwapchainImages", instance_);
		__android_log_print(ANDROID_LOG_INFO, kLogTag, "OpenXR stereo swapchain ready: %u views, %u images, %u x %u",
			viewCount, imageCount, width_, height_);
	}

	void CreateReferenceSpace()
	{
		XrReferenceSpaceCreateInfo spaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
		spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
		spaceInfo.poseInReferenceSpace.orientation.w = 1.0f;
		referenceSpaceType_ = spaceInfo.referenceSpaceType;
		XrResult result = xrCreateReferenceSpace(session_, &spaceInfo, &appSpace_);
		if (XR_FAILED(result)) {
			spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
			referenceSpaceType_ = spaceInfo.referenceSpaceType;
			CheckXr(xrCreateReferenceSpace(session_, &spaceInfo, &appSpace_), "xrCreateReferenceSpace(LOCAL/STAGE)", instance_);
		}
		Log(ANDROID_LOG_INFO, "OpenXR local tracking space created");
	}

	void CreateCubeResources()
	{
		const GLuint vertex = CompileShader(GL_VERTEX_SHADER, kVertexShader);
		const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, kFragmentShader);
		if (!vertex || !fragment) throw std::runtime_error("XR cube shader compilation failed");
		program_ = glCreateProgram();
		glAttachShader(program_, vertex);
		glAttachShader(program_, fragment);
		glLinkProgram(program_);
		glDeleteShader(vertex);
		glDeleteShader(fragment);
		GLint linked = GL_FALSE;
		glGetProgramiv(program_, GL_LINK_STATUS, &linked);
		if (linked != GL_TRUE) throw std::runtime_error("XR cube shader link failed");
		mvpLocation_ = glGetUniformLocation(program_, "uMvp");
		glGenVertexArrays(1, &vertexArray_);
		glBindVertexArray(vertexArray_);
		glGenBuffers(1, &vertexBuffer_);
		glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
		glBufferData(GL_ARRAY_BUFFER, sizeof(kCubeVertices), kCubeVertices.data(), GL_STATIC_DRAW);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(GLfloat), nullptr);
		glGenFramebuffers(1, &framebuffer_);
		glGenRenderbuffers(1, &depthBuffer_);
		glBindRenderbuffer(GL_RENDERBUFFER, depthBuffer_);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
	}

	void DeviceText(float x, float y, float width, float height, const std::string& value,
		float scale, const glm::vec4& color, bool centered = true)
	{
		scale = vr::menu::layout::FitScale(scale,hud_.CanvasTextWidth(value,scale),
			hud_.CanvasLineHeight(scale),width,height);
		hud_.CanvasText(centered ? x - hud_.CanvasTextWidth(value,scale)*.5f : x,
			y + (height-hud_.CanvasLineHeight(scale))*.5f,value,scale,color);
	}

	// Screen of the wrist watch, from the authoritative run clock. Rebuilt only when something shown changes.
	void BuildWatchCanvas()
	{
		vr::watch::ScreenState state;
		state.hour = std::clamp(runClock_.NightHour(), 0, 6);
		state.overtime = runClock_.Overtime();
		state.seconds = static_cast<int>(state.overtime ? runClock_.Elapsed() - game::run::kTargetSeconds
			: std::ceil(runClock_.Remaining()));
		state.progressPixels = static_cast<int>(std::clamp(runClock_.Elapsed() / 100.0, 0.0, 6.0) * 25.0);
		state.sanity = static_cast<int>(sanity_.Percent() + .5f);
		state.alert = watchAlertSeconds_ > 0.0;
		state.lit = watchLit_;
		if (watchScreenBuilt_ && state == watchScreen_) return;
		watchScreen_ = state;
		watchScreenBuilt_ = true;
		hud_.CanvasBegin(entornvgi::platform::android::CanvasLayer::Watch);
		for (const auto& q : vr::watch::ScreenQuads(state)) hud_.CanvasRect(q.x0, q.y0, q.x1, q.y1, q.color);
	}

	void BuildMissionCanvas()
	{
		using entornvgi::platform::android::CanvasLayer;
		const glm::vec4 caseColor(.13f,.19f,.20f,1), dark(.020f,.034f,.036f,1);
		const glm::vec4 mint(.46f,.90f,.77f,1), gold(.98f,.80f,.40f,1), gray(.72f,.79f,.80f,1);
		const auto mission = CurrentMission();
		hud_.CanvasBegin(CanvasLayer::Missions);
		hud_.CanvasChamferedRect(-134,-60,134,60,10,caseColor);
		hud_.CanvasChamferedRect(-129,-55,129,55,8,dark);
		DeviceText(-118,-52,150,20,"MISIÓN",1.4f,mint,false);
		if (missionNew_) DeviceText(84,-52,68,20,"NUEVA",1.4f,gold);
		DeviceText(-118,-30,236,28,mission.title,1.9f,gold,false);
		DeviceText(-118,0,236,22,mission.detail,1.3f,gray,false);
		if (!missionHint_.empty() && mission.id == game::objectives::Id::Chemical)
			DeviceText(-118,26,236,22,"PISTA: " + missionHint_,1.3f,mint,false);
		else if (!mission.progress.empty())
			DeviceText(-118,26,236,22,mission.progress,1.4f,mint,false);
	}

	// The watch is an object on the left wrist: drawn wherever that wrist is tracked and nowhere otherwise.
	// The right wrist reader exists only while the player turns that wrist to look at it.
	void BuildWristDevices(const glm::vec3& playerOffset, glm::mat4& watch, glm::mat4& mission,
		bool& showWatch, bool& showMission)
	{
		showWatch = showMission = false;
		const bool wasReading = missionVisible_;
		missionVisible_ = false;
		if (!gameplayReady_ || titleMode_ || !headOrientationValid_ || sessionState_ != XR_SESSION_STATE_FOCUSED) {
			watchLit_ = false;
			return;
		}
		const auto& raw = lastGameHeadPose_;
		const vr::space::RigPose head = vr::space::ApplyVirtualOrigin(
			{{raw.position.x,raw.position.y,raw.position.z},{raw.orientation.w,raw.orientation.x,raw.orientation.y,raw.orientation.z}},
			virtualOrigin_,playerOffset);
		vr::space::RigPose pose;
		vr::wrist::Anchor anchor{};
		// Poses are read this frame only: tracking loss, recentre or resume never leave a device behind.
		showWatch = WristAnchor(0,pose,anchor) && vr::watch::Mount(vr::space::ApplyVirtualOrigin(pose,virtualOrigin_,playerOffset),
			anchor == vr::wrist::Anchor::Joint, watch);
		watchLit_ = showWatch && !menuBlocking_ && vr::watch::Consulting(head,watch,watchLit_);
		if (!hud_.IsAvailable()) return;
		if (showWatch) BuildWatchCanvas();
		if (menuBlocking_ || menuVisibility_ > .001f) return;
		showMission = missionVisible_ = WristAnchor(1,pose,anchor) &&
			vr::wrist::Panel(head,vr::space::ApplyVirtualOrigin(pose,virtualOrigin_,playerOffset),true,anchor,wasReading,mission);
		if (wasReading && !showMission) missionNew_ = false;   // read, so no longer new
		if (showMission) BuildMissionCanvas();
	}

	void RenderViews(XrTime displayTime, const std::array<XrView, 2>& views,
		std::array<XrCompositionLayerProjectionView, 2>& projectionViews)
	{
		XrSwapchainImageAcquireInfo acquireInfo{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
		uint32_t imageIndex = 0;
		CheckXr(xrAcquireSwapchainImage(swapchain_, &acquireInfo, &imageIndex), "xrAcquireSwapchainImage", instance_);
		XrSwapchainImageWaitInfo waitInfo{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
		waitInfo.timeout = XR_INFINITE_DURATION;
		const XrResult waitResult = xrWaitSwapchainImage(swapchain_, &waitInfo);
		if (XR_FAILED(waitResult)) {
			XrSwapchainImageReleaseInfo failedWaitRelease{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
			xrReleaseSwapchainImage(swapchain_, &failedWaitRelease);
			CheckXr(waitResult, "xrWaitSwapchainImage", instance_);
		}

		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
		glBindRenderbuffer(GL_RENDERBUFFER, depthBuffer_);
		glEnable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program_);
		glBindVertexArray(vertexArray_);
		const XrTime rotationPeriod = 1'000'000'000;
		const float angle = static_cast<float>(displayTime % rotationPeriod) / static_cast<float>(rotationPeriod);
		Mat4 model = Identity();
		model.at(2, 3) = -2.0f;
		const float radians = angle * 2.0f * 3.14159265f;
		Mat4 rotate = Identity();
		rotate.at(0, 0) = std::cos(radians);
		rotate.at(0, 2) = std::sin(radians);
		rotate.at(2, 0) = -std::sin(radians);
		rotate.at(2, 2) = std::cos(radians);
		model = Multiply(model, rotate);
		const glm::vec3 playerOffset = MenuViewOffset();
		const auto& renderOrigin = MenuViewOrigin();
		const float boundaryFade = TitleBoundaryFade();

		glm::mat4 hudPanel(1.0f), subtitlePanel(1.0f), watchPanel(1.0f), missionPanel(1.0f), notePanel(1.0f), controlsPanel(1.0f);
		bool showNote = false, showControls = false;
		bool drawWatch=false, drawMissions=false;
		BuildWristDevices(playerOffset,watchPanel,missionPanel,drawWatch,drawMissions);
		glm::vec3 virtualPointerOrigin(0.0f), virtualPointerTip(0.0f);
		if (pointerValid_) {
			// Game-space points are already in the virtual world (physics offset + yaw included): to XR render space only.
			virtualPointerOrigin = pointerOriginXr_;
			virtualPointerTip = pointerTipXr_;
		}
		if (!gpuTimerTried_) { gpuTimerTried_ = true; Log(ANDROID_LOG_INFO, gpuTimer_.Initialize() ? "GPU timer: EXT_disjoint_timer_query enabled" : "GPU timer: EXT_disjoint_timer_query unavailable"); }
		// VR renders at native swapchain resolution for both eyes; no desktop PSX downsampling.
		gpuTimer_.Begin();
		{
			const XrPosef head = WithVirtualOrigin(lastGameHeadPose_, renderOrigin, playerOffset);
			sceneRenderer_.PrepareDust(glm::vec3(head.position.x, head.position.y, head.position.z),
				static_cast<float>(runClock_.Elapsed()), headOrientationValid_ ? vr::atmosphere::DustBudget(dustLevel_) : 0);
			const glm::quat q(head.orientation.w, head.orientation.x, head.orientation.y, head.orientation.z);
			// Centre pose, including virtual yaw, physical pitch and the current player
			// translation. Prepared once before drawing either eye, never from a controller.
			const bool headlampActive = vr::headlamp::Active(headlampEnabled_,
				gameplayReady_ && !titleMode_, menuBlocking_, headOrientationValid_,
				sessionState_ == XR_SESSION_STATE_FOCUSED);
			sceneRenderer_.PrepareHeadlamp({{head.position.x, head.position.y, head.position.z}, q},
				headlampActive, physicsScene_.get());
			hudPanel = glm::translate(glm::mat4(1.0f), glm::vec3(head.position.x, head.position.y, head.position.z)) *
				glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, subtitleLines_.empty() ? -0.24f : -0.08f, -0.9f));
			subtitlePanel = glm::translate(glm::mat4(1.0f), glm::vec3(head.position.x, head.position.y, head.position.z)) *
				glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.39f, -0.95f));
			showControls = BuildControlsPanel(glm::vec3(head.position.x, head.position.y, head.position.z), q, controlsPanel);
			showNote = !menuBlocking_ && NotePanelPose(glm::vec3(head.position.x, head.position.y, head.position.z), q, notePanel);
		}
		// One contact query per frame, shared by both eyes; never alter the OpenXR pose.
		const float headSafetyFade = gameplayReady_ && headOrientationValid_ && !titleMode_
			? (headWallGuard_.Behind() ? 1.0f : physicsWorld_.HeadObstacleProximity(lastHeadGamePosition_)) : 0.0f;
		for (uint32_t eye = 0; eye < views.size(); ++eye) {
			// World-space camera for our shaders: virtual yaw about the head plus the physics offset.
			const XrPosef renderPose = WithVirtualOrigin(views[eye].pose, renderOrigin, playerOffset);
			glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, swapchainImages_[imageIndex].image, 0, static_cast<GLint>(eye));
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthBuffer_);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
				glBindFramebuffer(GL_FRAMEBUFFER, 0);
				XrSwapchainImageReleaseInfo failedFramebufferRelease{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
				xrReleaseSwapchainImage(swapchain_, &failedFramebufferRelease);
				throw std::runtime_error("OpenXR eye framebuffer is incomplete");
			}
			glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
			glClearColor(0.035f, 0.045f, 0.075f, 1.0f);
			glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
			if (sceneRenderer_.IsLoaded()) {
				const glm::mat4 projectionMatrix = ToGlm(ProjectionFromFov(views[eye].fov)), viewMatrix = ToGlm(ViewFromPose(renderPose));
				const glm::mat4 viewProjection = projectionMatrix * viewMatrix;
				{ // full-resolution scene and depth, including hands
					const bool useMsaa = EnsureMsaaTarget(static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
					if (useMsaa) {
						glBindFramebuffer(GL_FRAMEBUFFER, msaaFramebuffer_);
						glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
						glClearColor(0.035f, 0.045f, 0.075f, 1.0f);
						glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
					}
					sceneRenderer_.Draw(viewProjection, gameplayReady_ ? physicsScene_.get() : nullptr, &projectionMatrix, &viewMatrix);
					handRenderer_.Draw(viewProjection, playerOffset, renderOrigin);
					if (drawWatch) watchRenderer_.Draw(viewProjection, watchPanel);
					DrawRemotePlayers(viewProjection);
					sceneRenderer_.DrawDust(viewProjection);
					const glm::vec3 eyePosition(renderPose.position.x,renderPose.position.y,renderPose.position.z);
					if (titleMode_ && menuPanelPlaced_ && menuVisibility_ > .001f &&
						vr::menu::space::FrontSide(menuPanelWorld_, eyePosition)) {
						hud_.CanvasDraw(viewProjection, menuPanelWorld_, MenuPixelToMeter(), menuVisibility_,
							entornvgi::platform::android::CanvasLayer::Main, true);
					}
					// World-space devices use the opaque scene/hand depth, before MSAA resolve and comfort fade.
					if (drawWatch) hud_.CanvasDraw(viewProjection,vr::watch::ScreenTransform(watchPanel),vr::watch::kScreenPixelToMeter,1,
						entornvgi::platform::android::CanvasLayer::Watch);
					if (drawMissions) hud_.CanvasDraw(viewProjection,missionPanel,.00050f * (1+.35f*(TextScaleFactor()-1)) * (1+.35f*(TextScaleFactor()-1)),1,
						entornvgi::platform::android::CanvasLayer::Missions);
					if (useMsaa) {
						ResolveMsaa(framebuffer_, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
						glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
					}
				}
				{
					float cx = 0.0f, cy = 0.0f;
					vr::input::VignetteCenterNdc(views[eye].fov.angleLeft, views[eye].fov.angleRight, views[eye].fov.angleUp, views[eye].fov.angleDown, cx, cy);
					const float sanityVignette = menuBlocking_ ? 0.0f :
						std::min(0.22f, 0.22f * sanity_.Insanity() * comfort_.vignette);
					const float combinedVignette = 1.0f - (1.0f - vignette_.value) * (1.0f - sanityVignette) * (1.0f - HorrorVignette()) *
						(1.0f - 0.45f * serverDread_);
					hud_.DrawVignette(cx, cy, combinedVignette);
				}
				if (menuPanelPlaced_ && menuVisibility_ > 0.001f && vr::menu::space::FrontSide(menuPanelWorld_,
					glm::vec3(renderPose.position.x,renderPose.position.y,renderPose.position.z))) {
					// Pause remains reachable even with the player's nose against a wall.
					if (!titleMode_) hud_.CanvasDraw(viewProjection, menuPanelWorld_, MenuPixelToMeter(), menuVisibility_);
					if (menu_.IsOpen() && menuRayValid_)
						hud_.DrawPointer(viewProjection, glm::vec3(renderPose.position.x, renderPose.position.y, renderPose.position.z),
							menuRayOrigin_, menuRayTip_, menuPointerOnPanel_, menuHover_ >= 0);
				}
				if (!menuBlocking_ && !subtitleLines_.empty())
					hud_.CanvasDraw(viewProjection, subtitlePanel, 0.0018f * TextScaleFactor(), 1.0f,
						entornvgi::platform::android::CanvasLayer::Subtitle);
				if (showControls)
					hud_.CanvasDraw(viewProjection, controlsPanel, 0.00080f * TextScaleFactor(), 0.96f,
						entornvgi::platform::android::CanvasLayer::Controls);
				if (showNote)
					hud_.CanvasDraw(viewProjection, notePanel, 0.0014f * TextScaleFactor(), 1.0f,
						entornvgi::platform::android::CanvasLayer::Note);
				if (teleportAiming_ && !teleportArcXr_.empty())
					hud_.DrawArc(viewProjection, glm::vec3(renderPose.position.x, renderPose.position.y, renderPose.position.z), teleportArcXr_, teleportResult_.hasHit, teleportResult_.valid);
				if (pointerValid_ && !menuBlocking_ && (pointerMode_ == 0 || pointerInteractable_))
					hud_.DrawPointer(viewProjection, glm::vec3(renderPose.position.x, renderPose.position.y, renderPose.position.z),
						virtualPointerOrigin, virtualPointerTip, pointerHasCursor_, pointerInteractable_);
				const bool boundaryHint = (titleMode_ && titleRigReady_ && boundaryFade > .15f) || (!titleMode_ && headWallGuard_.Behind());
			if (!boundaryHint) hud_.Draw(viewProjection, hudPanel);
				hud_.DrawFade(std::max({fadeAlpha_, snapFade_.alpha, menuTransitionFade_, boundaryFade, headSafetyFade, menuBlocking_ ? 0.0f : DefeatFadeAlpha()}));   // never black over the menu
				if (boundaryHint) hud_.Draw(viewProjection, hudPanel);
			} else {
				const Mat4 mvp = Multiply(ProjectionFromFov(views[eye].fov), Multiply(ViewFromPose(renderPose), model));
				glUseProgram(program_);
				// Hand rendering unbinds the VAO after each eye. Restore it for this view.
				glBindVertexArray(vertexArray_);
				glUniformMatrix4fv(mvpLocation_, 1, GL_FALSE, mvp.data());
				glDrawArrays(GL_TRIANGLES, 0, 36);
				const glm::mat4 viewProjection = ToGlm(ProjectionFromFov(views[eye].fov)) * ToGlm(ViewFromPose(renderPose));
				handRenderer_.Draw(viewProjection, playerOffset, renderOrigin);
			}

			projectionViews[eye] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
			// The compositor reprojects against the real head pose, so it must receive the raw tracked pose.
			projectionViews[eye].pose = views[eye].pose;
			projectionViews[eye].fov = views[eye].fov;
			projectionViews[eye].subImage.swapchain = swapchain_;
			projectionViews[eye].subImage.imageRect.offset = {0, 0};
			projectionViews[eye].subImage.imageRect.extent = {static_cast<int32_t>(width_), static_cast<int32_t>(height_)};
			projectionViews[eye].subImage.imageArrayIndex = eye;
		}
		gpuTimer_.End();
		{ double gpuMs = 0.0; if (gpuTimer_.Collect(gpuMs)) { perfGpu_.Add(gpuMs); lastGpuMs_ = gpuMs; } }
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glFlush();
		XrSwapchainImageReleaseInfo releaseInfo{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
		CheckXr(xrReleaseSwapchainImage(swapchain_, &releaseInfo), "xrReleaseSwapchainImage", instance_);
	}

	XrInstance instance_{XR_NULL_HANDLE};
	XrSystemId systemId_{XR_NULL_SYSTEM_ID};
	XrSession session_{XR_NULL_HANDLE};
	XrSessionState sessionState_{XR_SESSION_STATE_UNKNOWN};
	XrSpace appSpace_{XR_NULL_HANDLE};
	XrSwapchain swapchain_{XR_NULL_HANDLE};
	XrActionSet controllerActionSet_{XR_NULL_HANDLE};
	XrAction leftControllerPoseAction_{XR_NULL_HANDLE};
	XrAction rightControllerPoseAction_{XR_NULL_HANDLE};
	XrAction leftAimAction_{XR_NULL_HANDLE}, rightAimAction_{XR_NULL_HANDLE};
	XrAction leftMoveAction_{XR_NULL_HANDLE}, rightTurnAction_{XR_NULL_HANDLE};
	XrAction leftTriggerAction_{XR_NULL_HANDLE}, rightTriggerAction_{XR_NULL_HANDLE};
	XrAction leftGripAction_{XR_NULL_HANDLE}, rightGripAction_{XR_NULL_HANDLE};
	XrPath leftHandPath_{XR_NULL_PATH};
	XrPath rightHandPath_{XR_NULL_PATH};
	XrSpace leftControllerSpace_{XR_NULL_HANDLE};
	XrSpace rightControllerSpace_{XR_NULL_HANDLE};
	XrSpace leftAimSpace_{XR_NULL_HANDLE}, rightAimSpace_{XR_NULL_HANDLE};
	std::vector<XrSwapchainImageOpenGLESKHR> swapchainImages_;
	XrEnvironmentBlendMode blendMode_{XR_ENVIRONMENT_BLEND_MODE_OPAQUE};
	bool sessionRunning_{};
	bool loggedStereo_{};
	bool controllerBindingsAvailable_{};
	bool loggedActionSyncFailure_{};
	bool loggedLeftControllerPose_{};
	bool loggedRightControllerPose_{};
	bool loggedLeftAim_{}, loggedRightAim_{};
	QuestInputFrame input_{};
	vr::input::SnapTurnState snapTurnState_{};
	vr::quest_comfort::SnapFade snapFade_{};
	bool leftTriggerDown_{}, rightTriggerDown_{}, leftGripDown_{}, rightGripDown_{};
	bool rightGripChemicalActionFired_{};
	bool throwChargeActive_{};
	vr::input::ComfortSettings comfort_{vr::quest_comfort::Defaults()};
	vr::input::StickStepper menuStickX_, menuStickY_;
	vr::input::VignetteState vignette_;
	float serverDread_{};
	int menuRow_{0};
	android_app* app_{};
	vr::menu::Model menu_;
	bool shaderApplied_{}, menuWasOpen_{}, menuBlocking_{}, menuCloseGuard_{}, menuReplace_{}, menuDebugChecked_{};
	float menuVisibility_{}, menuGuardSeconds_{}, menuTransitionFade_{};
	bool titleMode_{}, titleRigReady_{}, menuPanelPlaced_{};
	vr::space::VirtualOriginTransform titleOrigin_{};
	glm::mat4 menuPanelWorld_{1.0f};
	int menuHover_{-1}, menuHoverSide_{0};
	bool menuPointerOnPanel_{}, menuRayValid_{};
	glm::vec3 menuRayOrigin_{0.0f}, menuRayTip_{0.0f};
	std::vector<MenuRowLayout> menuLayout_;
	std::vector<float> menuRowAnim_ = std::vector<float>(16, 0.0f);
	bool rightADown_{}, rightBDown_{};
	XrAction rightAAction_{XR_NULL_HANDLE}, rightBAction_{XR_NULL_HANDLE};
	// Persisted menu preferences (vr_menu_prefs.ini).
	bool headlampEnabled_{true};
	int shaderMode_{0};             // 0 native atmosphere, 1 full-resolution desktop shader (profiling only)
	int pointerMode_{0};            // 0 always visible, 1 only over interactable targets
	bool hintsEnabled_{true};
	bool intenseScares_ = true;
	game::help::ChemistryHelp chemistryHelp_;
	game::hiriti::BehindScare behindScare_;
	unsigned int behindPlayback_ = 0;
	glm::mat4 behindView_{1.0f};
	int textScaleIndex_{0};         // 0 normal, 1 large, 2 extra large
	float masterVolume_{0.5f}, voiceVolume_{1.0f};
	int dustLevel_{vr::atmosphere::kDefaultDustLevel};
	int exposureLevel_{vr::atmosphere::kDefaultExposureLevel};
	vr::audio_prefs::Mix audioMix_;
	std::string menuPrefsPath_, menuNetMessage_;
	// Shared subtitles (SubtitleManager + the desktop catalogue); only the presentation is Quest-specific.
	subtitles::Manager subtitles_;
	bool subtitlesOn_{false}, captionsOn_{false};   // immersive default; Accessibility turns them on
	std::vector<std::string> subtitleLines_;
	rendering::infection::ActivityEnvelope infectionActivity_;
	bool hiritySpeaking_{};
	bool puzzle1EffectSent_{}, puzzle2EffectSent_{}, puzzle3EffectSent_{};
	std::string privateFilesDir_, updateNotice_;
	static constexpr int kMenuRows = 8;
	XrReferenceSpaceType referenceSpaceType_{XR_REFERENCE_SPACE_TYPE_LOCAL};
	XrVector3f appSpaceOffset_{0.0f, 0.0f, 0.0f};
	bool recenterRequested_{}, autoRecentered_{};
	// Teleport locomotion (left stick): aim arc, validated landing, brief fade.
	bool teleportAiming_{};
	gameplay::player::TeleportResult teleportResult_;
	std::vector<glm::vec3> teleportArcXr_;
	enum class FadePhase { None, Out, In } fadePhase_{FadePhase::None};
	float fadeAlpha_{};
	glm::vec3 teleportPendingFeet_{0.0f};
	float turnTraceTimer_{}, turnTraceRawMax_{}, turnTraceScaledSum_{}, turnTraceYawSum_{}, turnTraceDtSum_{}, turnTraceDtMax_{};
	uint32_t turnTraceFrames_{};
	std::string turnSettingsPath_;
	XrAction leftStickClickAction_{XR_NULL_HANDLE}, rightStickClickAction_{XR_NULL_HANDLE};
	bool leftStickClickDown_{}, rightStickClickDown_{}, leftMenuDown_{};
	XrAction leftMenuAction_{XR_NULL_HANDLE}, rightHapticAction_{XR_NULL_HANDLE}, leftHapticAction_{XR_NULL_HANDLE};
	bool pointerValid_{}, pointerHasCursor_{}, pointerInteractable_{};
	glm::vec3 pointerOriginXr_{0.0f}, pointerTipXr_{0.0f};
	entornvgi::platform::android::QuestHud hud_;
	bool hudTried_{};
	AudioManager audio_;
	audio::EnvironmentAudio environmentAudio_;
	bool endingMusicStarted_ = false;
	std::minstd_rand pickupPitchRng_{20261213};
	bool audioReady_{}, audioInitAttempted_{};
	game::HiritiAnimator hiritiAnimator_;
	entornvgi::platform::android::QuestAvatarRenderer avatarRenderer_;
	game::HiritiAudioTimer hiritiAudioTimer_;
	game::hiriti::HiritiDirector hiritiDirector_{subtitles_, audio_, hiritiAnimator_};
	bool horrorKeyRequested_{false};
	float horrorHapticSeconds_{0.0f};
	bool hiritiFollowEnabled_{false};
	float hiritiStopDistance_{1.8f}, hiritiMaxSpeed_{2.4f};
	double gameClockSeconds_{};
	int hiritiIndex_{-2};
	glm::vec3 hiritiLastPosition_{0.0f};
	bool hiritiHasLast_{};
	float hiritiTraceTimer_{};
	uint32_t hiritiTeleportLogs_{};
	std::string assetRoot_;
	game::interaction::InteractionTarget hintTarget_{};
	// Tutorial progress (persisted as done=1 once all four steps were completed once).
	bool tutorialDone_{}, tutorialTurned_{};
	game::tutorial::State tutorialState_;
	game::story::Journal storyJournal_;
	game::plaques::Queue plaques_;
	int openNote_{-1};
	bool noteAnchored_{}, storyDoorOpened_{};
	std::uint64_t storyGeneration_{};
	glm::mat4 noteWorld_{1.0f};
	glm::vec3 noteOrigin_{0.0f};
	float tutorialYawStart_{}; bool tutorialYawStartSet_{};
	glm::vec3 tutorialFeetStart_{}; bool tutorialFeetStartSet_{};
	std::string tutorialPath_;
	entornvgi::platform::android::PerfSeries perfPeriod_, perfWait_, perfSim_, perfRender_, perfEnd_, perfGpu_, perfPoll_, perfHands_, perfAnim_, perfInteract_, perfPhysics_, perfNet_;
	entornvgi::platform::android::PerfClock::time_point perfLastFrameStart_{};
	entornvgi::platform::android::GpuTimer gpuTimer_;
	platform::SystemUsageSampler systemUsageSampler_;
	bool gpuTimerTried_{};
	entornvgi::platform::android::SessionStats sessionStats_;
	entornvgi::platform::android::FrameSample perfPrevSample_{};
	entornvgi::platform::android::PerfClock::time_point perfSessionLogAt_{};
	double lastGpuMs_{};
	uint32_t perfSpikeLogs_{};
	uint32_t perfMissed_{};
	bool interactionDebugPanels_{};
	game::interaction::InteractionTarget interactionTarget_{};
	glm::vec3 interactionRayOrigin_{0.0f};
	glm::vec3 interactionRayDirection_{0.0f, 1.0f, 0.0f};
	float throwChargeSeconds_{};
	XrPosef controllerPoses_[2]{};
	bool controllerPoseValid_[2]{};
	physics::PhysicsWorld physicsWorld_;
	std::unique_ptr<physics::PhysicsScene> physicsScene_;
	std::unique_ptr<SlidingPuzzleObj> slidingPuzzle_;
		std::unique_ptr<BroomPuzzleObj> broomPuzzle_;
	std::unique_ptr<ChemicalPuzzleObj> chemicalPuzzle_;
		bool puzzleCodeEntryOpen_{}, puzzleCodePending_{};
		bool waterStoredAnnounced_{};
		game::run::FinalCueTracker finalCueTracker_;
		bool broomDiagEnabled_{}; double broomDiagPropertyCheck_ = -10.0, broomDiagNextLog_ = 0.0;
		int puzzleCodeDigit_{}, puzzleCodePreviousFailures_{};
		float puzzleCodeRepeatSeconds_{};
		std::string puzzleCodeMessage_;
	game::run::Clock runClock_;
	glm::mat4 endingView_{1.0f};
	bool endingViewSet_{};
	float endingFadeOut_{};
	vr::watch::ActiveDelta watchDelta_;
	double watchAlertSeconds_{};
	glm::mat4 controlsWorld_{1.0f};
	bool controlsAnchored_{};
	float serverHapticPulseSeconds_{};
	bool watchSound_{true}, watchHaptic_{true}, hourChimeReady_{};
	entornvgi::platform::android::QuestWatchRenderer watchRenderer_;
	vr::watch::ScreenState watchScreen_{};
	bool watchScreenBuilt_{}, watchLit_{}, missionVisible_{}, missionNew_{};
	float tutorialFinalLineSeconds_{};
	std::string missionHint_;
	// V7.2 puzzle 2 feedback: transient contextual notice, previous authoritative state and the highlight.
	std::string puzzleNotice_;
	double puzzleNoticeUntil_{};
	int puzzle2PrevResult_{0}, puzzle2PrevDoses_{0};
	bool puzzle2PrevCard_{false}, puzzle2StateKnown_{false};
	int keycardObjectIndex_{-2}, televisionObjectIndex_{-2};
	bool puzzle3PrevClean_{false}, puzzle3PrevSolved_{false}, puzzle3StateKnown_{false};
	vr::sprint::State sprintState_{};
	float puzzle2Highlight_{0.0f}, puzzle2CardSeenSeconds_{0.0f};
	std::string puzzleCardCue_;
	std::array<int, 2> puzzle2HighlightObjects_{-1, -1};
	sanity::SanitySystem sanity_;
	netgame::NetworkGame networkGame_;
	std::unique_ptr<netgame::GlbDoors> networkDoors_;
	game::inventory::KeyInventory keyInventory_;   // mirrors the shared sliding-puzzle state (see UpdateSlidingPuzzleNetwork)
	std::string doorNotice_;
	double doorNoticeUntil_{};
	netgame::session::SessionRuntimeState networkSessionState_;
	std::unique_ptr<netgame::session::SessionContext> networkContext_;
	glm::vec3 spawnFeet_{};
	game::help::ExitHint exitHint_;
	game::help::PieceHelp pieceHelp_;
	bool gameplayReady_{};
	EGLDisplay display_{EGL_NO_DISPLAY};
	EGLConfig config_{};
	EGLSurface surface_{EGL_NO_SURFACE};
	EGLContext context_{EGL_NO_CONTEXT};
	uint32_t width_{};
	uint32_t height_{};
	int64_t format_{};
	GLuint program_{};
	GLuint vertexArray_{};
	GLuint vertexBuffer_{};
	GLuint framebuffer_{};
	GLuint depthBuffer_{};
	GLuint msaaFramebuffer_{}, msaaColor_{}, msaaDepth_{};
	GLsizei msaaWidth_{}, msaaHeight_{}, msaaAttemptWidth_{}, msaaAttemptHeight_{};
	GLint glMaxSamples_{};
	int msaaRequestedSamples_{}, msaaActiveSamples_{};
	bool msaaAttempted_{}, msaaDisabledForSession_{};
	GLint mvpLocation_{-1};
	XrTime lastDisplayTime_{};
	XrViewStateFlags lastViewStateFlags_{};
	vr::space::VirtualOriginTransform virtualOrigin_{};
	XrQuaternionf lastGameHeadOrientation_{0.0f, 0.0f, 0.0f, 1.0f};
	XrPosef lastGameHeadPose_{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
	glm::vec3 lastHeadGamePosition_{0.0f};
	vr::HeadWallGuard headWallGuard_;
	glm::vec3 lastHeadGameForward_{0.0f, 1.0f, 0.0f};
	double networkTimeSeconds_{};
	bool headOrientationValid_{}, spawnHeadingAligned_{}, spawnPlaced_{};
	float virtualYawRadians_{};
	bool handTrackingExtensionsEnabled_{};
	bool simultaneousHandsExtensionEnabled_{};
	entornvgi::platform::android::QuestSceneRenderer sceneRenderer_;
	entornvgi::platform::android::QuestHandRenderer handRenderer_;
};

void HandleCommand(android_app* app, int32_t command)
{
	switch (command) {
	case APP_CMD_RESUME:
		Log(ANDROID_LOG_INFO, "Android activity resumed; OpenXR session lifecycle remains event driven");
		break;
	case APP_CMD_PAUSE:
	case APP_CMD_STOP:
		Log(ANDROID_LOG_INFO, "Android activity paused/stopped; polling OpenXR lifecycle events");
		break;
	case APP_CMD_GAINED_FOCUS:
		Log(ANDROID_LOG_INFO, "Android NativeActivity gained input focus");
		break;
	case APP_CMD_LOST_FOCUS:
		Log(ANDROID_LOG_INFO, "Android NativeActivity lost input focus");
		break;
	case APP_CMD_INIT_WINDOW:
	case APP_CMD_TERM_WINDOW:
		// Immersive frames use OpenXR swapchains and EGL, not the Android window surface.
		break;
	default:
		break;
	}
	(void)app;
}

} // namespace

extern "C" void android_main(android_app* app)
{
	JNIEnv* environment = nullptr;
	const bool attached = app->activity->vm->AttachCurrentThread(&environment, nullptr) == JNI_OK;
	const bool enetInitialized = enet_initialize() == 0;
	__android_log_write(enetInitialized ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR,
		kLogTag, enetInitialized ? "ENet initialized" : "ENet initialization failed");
	QuestOpenXr xr;
	entornvgi::platform::android::QuestAssetBundle assetBundle;
	std::string assetError;
	std::atomic<bool> assetStagingFinished{false};
	std::thread assetStagingThread;
	app->onAppCmd = HandleCommand;
	__android_log_write(ANDROID_LOG_INFO, kLogTag, "NativeActivity entry started");
	try {
		if (!attached) throw std::runtime_error("Could not attach native activity thread to the Java VM");
		xr.Initialize(app);
		assetStagingThread = std::thread([&] {
			bool staged = false;
			try {
				staged = entornvgi::platform::android::StageQuestAssets(*app, assetBundle, assetError);
			} catch (const std::exception& exception) {
				assetError = exception.what();
			}
			if (!staged) {
				__android_log_print(ANDROID_LOG_ERROR, kLogTag, "Quest scene assets could not be staged (%s); retaining XR cube fallback", assetError.c_str());
			} else {
				__android_log_print(ANDROID_LOG_INFO, kLogTag,
					"Quest asset bundle staged and SHA-256 verified: %zu files, %.12s",
					assetBundle.assetCount, assetBundle.sha256.c_str());
			}
			assetStagingFinished.store(true, std::memory_order_release);
		});
		bool shouldExit = false;
		bool assetBundleHandled = false;
		while (!app->destroyRequested && !shouldExit) {
			int events = 0;
			android_poll_source* source = nullptr;
			const int timeoutMs = xr.IsSessionRunning() ? 0 : 50;
			while (ALooper_pollOnce(timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
				if (source) source->process(app, source);
				if (app->destroyRequested) break;
				if (timeoutMs == 0) continue;
			}
			xr.PollEvents(shouldExit);
			if (!assetBundleHandled && assetStagingFinished.load(std::memory_order_acquire)) {
				assetBundleHandled = true;
				if (assetStagingThread.joinable()) assetStagingThread.join();
				if (assetError.empty()) {
					std::string sceneError;
					xr.SetAssetRoot(assetBundle.rootPath);
					if (xr.LoadSceneBundle(assetBundle.scenePath, sceneError)) {
						__android_log_print(ANDROID_LOG_INFO, kLogTag, "Quest scene loaded: %zu objects (OBJ and animated GLB)",
							xr.SceneObjectCount());
						if (!xr.InitializeGameplay(sceneError))
							__android_log_print(ANDROID_LOG_ERROR, kLogTag, "Quest shared Bullet gameplay unavailable; scene remains view-only: %s", sceneError.c_str());
					} else {
						__android_log_print(ANDROID_LOG_ERROR, kLogTag, "Quest scene load failed; retaining XR cube fallback: %s", sceneError.c_str());
					}
				}
			}
			if (xr.IsSessionRunning()) xr.RenderFrame();
		}
		if (assetStagingThread.joinable()) assetStagingThread.join();
		if (assetStagingFinished.load(std::memory_order_acquire) && !assetError.empty())
			__android_log_print(ANDROID_LOG_ERROR, kLogTag, "Quest asset staging failed: %s", assetError.c_str());
	} catch (const std::exception& exception) {
		__android_log_print(ANDROID_LOG_ERROR, kLogTag, "Quest OpenXR startup/runtime failure: %s", exception.what());
		ANativeActivity_finish(app->activity);
	} catch (...) {
		Log(ANDROID_LOG_ERROR, "Quest OpenXR startup/runtime failure: unknown exception");
		ANativeActivity_finish(app->activity);
	}
	if (assetStagingThread.joinable()) assetStagingThread.join();
	xr.Shutdown();
	if (enetInitialized) enet_deinitialize();
	app->userData = nullptr;
	if (attached) app->activity->vm->DetachCurrentThread();
	Log(ANDROID_LOG_INFO, "NativeActivity entry stopped");
}
