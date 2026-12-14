#include "src/platform/android/QuestHandRenderer.h"

#include <GLES3/gl3.h>
#include <android/log.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace entornvgi::platform::android {
namespace {

constexpr char kTag[] = "EntornVGI_quest";
constexpr uint32_t kMaxMeshVertices = 65535;
constexpr uint32_t kMaxMeshIndices = 196605;

void LogOpenXr(const char* label, XrResult result)
{
	__android_log_print(ANDROID_LOG_WARN, kTag, "%s unavailable (OpenXR %d)", label, result);
}

GLuint CompileShader(GLenum type, const char* source)
{
	const GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint compiled = GL_FALSE;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (compiled == GL_TRUE) return shader;
	std::array<char, 1024> message{};
	glGetShaderInfoLog(shader, static_cast<GLsizei>(message.size()), nullptr, message.data());
	__android_log_print(ANDROID_LOG_ERROR, kTag, "Quest hand shader compilation failed: %s", message.data());
	glDeleteShader(shader);
	return 0;
}

glm::mat4 PoseMatrix(const XrPosef& pose)
{
	const glm::quat rotation(pose.orientation.w, pose.orientation.x, pose.orientation.y, pose.orientation.z);
	return glm::translate(glm::mat4(1.0f), {pose.position.x, pose.position.y, pose.position.z}) * glm::mat4_cast(rotation);
}

bool Finite(const glm::vec3& v)
{
	return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace

QuestHandRenderer::~QuestHandRenderer() { Shutdown(); }

bool QuestHandRenderer::Initialize(XrInstance instance, XrSystemId system, XrSession session,
	bool handExtensionsEnabled, bool simultaneousExtensionEnabled)
{
	Shutdown();
	if (!handExtensionsEnabled || instance == XR_NULL_HANDLE || session == XR_NULL_HANDLE) return false;
	instance_ = instance;
	session_ = session;
	const auto load = [this](const char* name, PFN_xrVoidFunction* function) {
		const XrResult result = xrGetInstanceProcAddr(instance_, name, function);
		if (XR_FAILED(result) || !*function) { LogOpenXr(name, result); return false; }
		return true;
	};
	PFN_xrVoidFunction function{};
	if (!load("xrCreateHandTrackerEXT", &function)) { Shutdown(); return false; }
	createHandTracker_ = reinterpret_cast<PFN_xrCreateHandTrackerEXT>(function);
	if (!load("xrDestroyHandTrackerEXT", &function)) { Shutdown(); return false; }
	destroyHandTracker_ = reinterpret_cast<PFN_xrDestroyHandTrackerEXT>(function);
	if (!load("xrLocateHandJointsEXT", &function)) { Shutdown(); return false; }
	locateHandJoints_ = reinterpret_cast<PFN_xrLocateHandJointsEXT>(function);
	if (!load("xrGetHandMeshFB", &function)) { Shutdown(); return false; }
	getHandMesh_ = reinterpret_cast<PFN_xrGetHandMeshFB>(function);

	const char* vertexSource = R"(
		#version 300 es
		layout(location=0) in vec3 aPosition;
		layout(location=1) in vec3 aNormal;
		uniform mat4 uViewProjection;
		uniform vec3 uPlayerOffset;
		uniform mat3 uOriginRotation;
		uniform vec3 uOriginTranslation;
		out float vLight;
		void main() {
			vec3 rotatedNormal = normalize(uOriginRotation * aNormal);
			vLight = 0.68 + 0.32 * max(dot(rotatedNormal, normalize(vec3(-0.3, 0.7, 0.6))), 0.0);
			vec3 worldPosition = uOriginRotation * aPosition + uOriginTranslation + uPlayerOffset;
			gl_Position = uViewProjection * vec4(worldPosition, 1.0);
		}
	)";
	const char* fragmentSource = R"(
		#version 300 es
		precision mediump float;
		uniform vec3 uColor;
		in float vLight;
		out vec4 outColor;
		void main() { outColor = vec4(uColor * vLight, 1.0); }
	)";
	const GLuint vertexShader = CompileShader(GL_VERTEX_SHADER, vertexSource);
	const GLuint fragmentShader = CompileShader(GL_FRAGMENT_SHADER, fragmentSource);
	if (!vertexShader || !fragmentShader) {
		if (vertexShader) glDeleteShader(vertexShader);
		if (fragmentShader) glDeleteShader(fragmentShader);
		Shutdown();
		return false;
	}
	program_ = glCreateProgram();
	glAttachShader(program_, vertexShader);
	glAttachShader(program_, fragmentShader);
	glLinkProgram(program_);
	glDeleteShader(vertexShader);
	glDeleteShader(fragmentShader);
	GLint linked = GL_FALSE;
	glGetProgramiv(program_, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) { Shutdown(); return false; }
	viewProjectionLocation_ = glGetUniformLocation(program_, "uViewProjection");
	playerOffsetLocation_ = glGetUniformLocation(program_, "uPlayerOffset");
	originRotationLocation_ = glGetUniformLocation(program_, "uOriginRotation");
	originTranslationLocation_ = glGetUniformLocation(program_, "uOriginTranslation");
	colorLocation_ = glGetUniformLocation(program_, "uColor");

	if (!InitializeHand(hands_[0], XR_HAND_LEFT_EXT) || !InitializeHand(hands_[1], XR_HAND_RIGHT_EXT)) {
		Shutdown();
		return false;
	}
	if (simultaneousExtensionEnabled) {
		XrSystemSimultaneousHandsAndControllersPropertiesMETA simultaneous{
			XR_TYPE_SYSTEM_SIMULTANEOUS_HANDS_AND_CONTROLLERS_PROPERTIES_META};
		XrSystemHandTrackingPropertiesEXT tracking{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
		tracking.next = &simultaneous;
		XrSystemProperties properties{XR_TYPE_SYSTEM_PROPERTIES};
		properties.next = &tracking;
		const XrResult result = xrGetSystemProperties(instance_, system, &properties);
		if (XR_SUCCEEDED(result) && tracking.supportsHandTracking && simultaneous.supportsSimultaneousHandsAndControllers) {
			if (load("xrResumeSimultaneousHandsAndControllersTrackingMETA", &function)) {
				resumeSimultaneous_ = reinterpret_cast<PFN_xrResumeSimultaneousHandsAndControllersTrackingMETA>(function);
				if (load("xrPauseSimultaneousHandsAndControllersTrackingMETA", &function))
					pauseSimultaneous_ = reinterpret_cast<PFN_xrPauseSimultaneousHandsAndControllersTrackingMETA>(function);
			}
		}
	}
	available_ = true;
	__android_log_print(ANDROID_LOG_INFO, kTag, "Quest runtime hand meshes initialized (%zu/%zu vertices)",
		hands_[0].bindVertices.size(), hands_[1].bindVertices.size());
	return true;
}

bool QuestHandRenderer::InitializeHand(Hand& hand, XrHandEXT side)
{
	XrHandTrackerCreateInfoEXT createInfo{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
	createInfo.hand = side;
	createInfo.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
	XrResult result = createHandTracker_(session_, &createInfo, &hand.tracker);
	if (XR_FAILED(result)) { LogOpenXr("xrCreateHandTrackerEXT", result); return false; }

	XrHandTrackingMeshFB mesh{XR_TYPE_HAND_TRACKING_MESH_FB};
	result = getHandMesh_(hand.tracker, &mesh);
	if (XR_FAILED(result) || mesh.jointCountOutput == 0 || mesh.vertexCountOutput == 0 ||
		mesh.indexCountOutput == 0 || mesh.vertexCountOutput > kMaxMeshVertices || mesh.indexCountOutput > kMaxMeshIndices) {
		LogOpenXr("xrGetHandMeshFB(size query)", result);
		return false;
	}
	hand.bindPoses.resize(mesh.jointCountOutput);
	hand.jointRadii.resize(mesh.jointCountOutput);
	hand.jointParents.resize(mesh.jointCountOutput);
	hand.bindVertices.resize(mesh.vertexCountOutput);
	hand.bindNormals.resize(mesh.vertexCountOutput);
	hand.uvs.resize(mesh.vertexCountOutput);
	hand.blendIndices.resize(mesh.vertexCountOutput);
	hand.blendWeights.resize(mesh.vertexCountOutput);
	hand.sourceIndices.resize(mesh.indexCountOutput);
	hand.joints.resize(mesh.jointCountOutput);
	hand.jointMatrices.resize(mesh.jointCountOutput);
	hand.inverseBindPoses.resize(mesh.jointCountOutput);
	hand.skinnedVertices.resize(mesh.vertexCountOutput);
	mesh.jointCapacityInput = mesh.jointCountOutput;
	mesh.jointBindPoses = hand.bindPoses.data();
	mesh.jointRadii = hand.jointRadii.data();
	mesh.jointParents = hand.jointParents.data();
	mesh.vertexCapacityInput = mesh.vertexCountOutput;
	mesh.vertexPositions = hand.bindVertices.data();
	mesh.vertexNormals = hand.bindNormals.data();
	mesh.vertexUVs = hand.uvs.data();
	mesh.vertexBlendIndices = hand.blendIndices.data();
	mesh.vertexBlendWeights = hand.blendWeights.data();
	mesh.indexCapacityInput = static_cast<uint32_t>(hand.sourceIndices.size());
	mesh.indices = hand.sourceIndices.data();
	result = getHandMesh_(hand.tracker, &mesh);
	if (XR_FAILED(result) || mesh.jointCountOutput != hand.bindPoses.size() ||
		mesh.vertexCountOutput != hand.bindVertices.size() || mesh.indexCountOutput != hand.sourceIndices.size()) {
		LogOpenXr("xrGetHandMeshFB(data query)", result);
		return false;
	}
	for (std::size_t joint = 0; joint < hand.bindPoses.size(); ++joint)
		hand.inverseBindPoses[joint] = glm::inverse(PoseMatrix(hand.bindPoses[joint]));
	hand.indices.reserve(hand.sourceIndices.size());
	for (int16_t index : hand.sourceIndices) {
		if (index < 0 || static_cast<std::size_t>(index) >= hand.bindVertices.size()) return false;
		hand.indices.push_back(static_cast<uint16_t>(index));
	}
	glGenVertexArrays(1, &hand.vao);
	glGenBuffers(1, &hand.vertexBuffer);
	glGenBuffers(1, &hand.indexBuffer);
	glBindVertexArray(hand.vao);
	glBindBuffer(GL_ARRAY_BUFFER, hand.vertexBuffer);
	glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(hand.skinnedVertices.size() * sizeof(Vertex)),
		hand.skinnedVertices.data(), GL_DYNAMIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, hand.indexBuffer);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(hand.indices.size() * sizeof(uint16_t)),
		hand.indices.data(), GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, position)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));
	glBindVertexArray(0);
	hand.indexCount = static_cast<GLsizei>(hand.indices.size());
	return true;
}

void QuestHandRenderer::ResumeSimultaneousTracking()
{
	if (!available_ || !resumeSimultaneous_ || simultaneousTracking_) return;
	XrSimultaneousHandsAndControllersTrackingResumeInfoMETA info{
		XR_TYPE_SIMULTANEOUS_HANDS_AND_CONTROLLERS_TRACKING_RESUME_INFO_META};
	const XrResult result = resumeSimultaneous_(session_, &info);
	if (XR_SUCCEEDED(result)) simultaneousTracking_ = true;
	else LogOpenXr("xrResumeSimultaneousHandsAndControllersTrackingMETA", result);
}

void QuestHandRenderer::PauseSimultaneousTracking()
{
	if (!simultaneousTracking_ || !pauseSimultaneous_) return;
	XrSimultaneousHandsAndControllersTrackingPauseInfoMETA info{
		XR_TYPE_SIMULTANEOUS_HANDS_AND_CONTROLLERS_TRACKING_PAUSE_INFO_META};
	const XrResult result = pauseSimultaneous_(session_, &info);
	if (XR_SUCCEEDED(result)) simultaneousTracking_ = false;
	else LogOpenXr("xrPauseSimultaneousHandsAndControllersTrackingMETA", result);
}

void QuestHandRenderer::Update(XrTime displayTime, XrSpace baseSpace)
{
	if (!available_) return;
	for (Hand& hand : hands_) {
		hand.visible = false;
		if (hand.tracker == XR_NULL_HANDLE || hand.joints.empty()) continue;
		XrHandJointsLocateInfoEXT locateInfo{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
		locateInfo.baseSpace = baseSpace;
		locateInfo.time = displayTime;
		XrHandJointLocationsEXT locations{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
		locations.jointCount = static_cast<uint32_t>(hand.joints.size());
		locations.jointLocations = hand.joints.data();
		const XrResult result = locateHandJoints_(hand.tracker, &locateInfo, &locations);
		if (XR_FAILED(result) || !locations.isActive || locations.jointCount != hand.joints.size()) continue;
		const XrSpaceLocationFlags required = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
		bool allJointsValid = true;
		for (std::size_t joint = 0; joint < hand.joints.size(); ++joint) {
			if ((hand.joints[joint].locationFlags & required) != required) { allJointsValid = false; break; }
			hand.jointMatrices[joint] = PoseMatrix(hand.joints[joint].pose) * hand.inverseBindPoses[joint];
		}
		if (!allJointsValid) continue;
		for (std::size_t vertex = 0; vertex < hand.bindVertices.size(); ++vertex) {
			const auto& ids = hand.blendIndices[vertex];
			const auto& weights = hand.blendWeights[vertex];
			const int16_t boneIds[4]{ids.x, ids.y, ids.z, ids.w};
			const float boneWeights[4]{weights.x, weights.y, weights.z, weights.w};
			glm::vec3 position(0.0f), normal(0.0f);
			float weightSum = 0.0f;
			for (int influence = 0; influence < 4; ++influence) {
				const int16_t bone = boneIds[influence];
				const float weight = boneWeights[influence];
				if (bone < 0 || static_cast<std::size_t>(bone) >= hand.jointMatrices.size() || !std::isfinite(weight) || weight <= 0.0f) continue;
				const glm::mat4& matrix = hand.jointMatrices[static_cast<std::size_t>(bone)];
				position += glm::vec3(matrix * glm::vec4(hand.bindVertices[vertex].x,
					hand.bindVertices[vertex].y, hand.bindVertices[vertex].z, 1.0f)) * weight;
				normal += glm::mat3(matrix) * glm::vec3(hand.bindNormals[vertex].x,
					hand.bindNormals[vertex].y, hand.bindNormals[vertex].z) * weight;
				weightSum += weight;
			}
			if (weightSum > 1.0e-5f) { position /= weightSum; normal /= weightSum; }
			if (!Finite(position) || !Finite(normal) || glm::dot(normal, normal) < 1.0e-8f) { allJointsValid = false; break; }
			hand.skinnedVertices[vertex] = {position, glm::normalize(normal)};
		}
		if (!allJointsValid) continue;
		glBindBuffer(GL_ARRAY_BUFFER, hand.vertexBuffer);
		glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(hand.skinnedVertices.size() * sizeof(Vertex)), hand.skinnedVertices.data());
		hand.visible = true;
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool QuestHandRenderer::WristPose(std::size_t side, vr::space::RigPose& pose) const
{
	if (!available_ || side >= hands_.size()) return false;
	const auto& hand = hands_[side];
	constexpr auto joint = XR_HAND_JOINT_WRIST_EXT;
	if (!hand.visible || hand.joints.size() <= static_cast<std::size_t>(joint)) return false;
	// "Valid" alone may be the runtime's last known pose; a worn device must not stay behind on it.
	const XrSpaceLocationFlags tracked = XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
	if ((hand.joints[joint].locationFlags & tracked) != tracked) return false;
	const auto& p = hand.joints[joint].pose;
	const vr::space::RigPose candidate{{p.position.x,p.position.y,p.position.z},
		{p.orientation.w,p.orientation.x,p.orientation.y,p.orientation.z}};
	if (!vr::space::IsUsablePose(candidate.position,candidate.orientation)) return false;
	pose = candidate;
	return true;
}

void QuestHandRenderer::Draw(const glm::mat4& viewProjection, const glm::vec3& playerOffset,
	const vr::space::VirtualOriginTransform& origin)
{
	if (!available_) return;
	glUseProgram(program_);
	glUniformMatrix4fv(viewProjectionLocation_, 1, GL_FALSE, &viewProjection[0][0]);
	glUniform3fv(playerOffsetLocation_, 1, &playerOffset[0]);
	const glm::mat3 rotation = glm::mat3_cast(origin.orientation);
	glUniformMatrix3fv(originRotationLocation_, 1, GL_FALSE, &rotation[0][0]);
	glUniform3fv(originTranslationLocation_, 1, &origin.translation[0]);
	glEnable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glUniform3f(colorLocation_, 0.78f, 0.57f, 0.47f);
	for (const Hand& hand : hands_) {
		if (!hand.visible) continue;
		glBindVertexArray(hand.vao);
		glDrawElements(GL_TRIANGLES, hand.indexCount, GL_UNSIGNED_SHORT, nullptr);
	}
	glBindVertexArray(0);
	glUseProgram(0);
}

void QuestHandRenderer::ReleaseHand(Hand& hand, bool releaseGraphics)
{
	if (releaseGraphics) {
		if (hand.indexBuffer) glDeleteBuffers(1, &hand.indexBuffer);
		if (hand.vertexBuffer) glDeleteBuffers(1, &hand.vertexBuffer);
		if (hand.vao) glDeleteVertexArrays(1, &hand.vao);
	}
	if (hand.tracker && destroyHandTracker_) destroyHandTracker_(hand.tracker);
	hand = {};
}

void QuestHandRenderer::Shutdown()
{
	PauseSimultaneousTracking();
	for (Hand& hand : hands_) ReleaseHand(hand, true);
	if (program_) glDeleteProgram(program_);
	program_ = 0;
	viewProjectionLocation_ = playerOffsetLocation_ = originRotationLocation_ = originTranslationLocation_ = colorLocation_ = -1;
	createHandTracker_ = nullptr;
	destroyHandTracker_ = nullptr;
	locateHandJoints_ = nullptr;
	getHandMesh_ = nullptr;
	resumeSimultaneous_ = nullptr;
	pauseSimultaneous_ = nullptr;
	instance_ = XR_NULL_HANDLE;
	session_ = XR_NULL_HANDLE;
	available_ = false;
}

} // namespace entornvgi::platform::android
