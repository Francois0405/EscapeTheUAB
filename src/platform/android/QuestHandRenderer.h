#pragma once

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <GLES3/gl3.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include "src/vr/VrSpaceTransforms.h"

#include <array>
#include <cstdint>
#include <vector>

namespace entornvgi::platform::android {

// Renderiza la malla articulada que entrega el runtime OpenXR de Quest.
// No empaqueta una malla de terceros ni dibuja geometría provisional.
class QuestHandRenderer {
public:
	QuestHandRenderer() = default;
	~QuestHandRenderer();
	QuestHandRenderer(const QuestHandRenderer&) = delete;
	QuestHandRenderer& operator=(const QuestHandRenderer&) = delete;

	bool Initialize(XrInstance instance, XrSystemId system, XrSession session,
		bool handExtensionsEnabled, bool simultaneousExtensionEnabled);
	void ResumeSimultaneousTracking();
	void PauseSimultaneousTracking();
	void Update(XrTime displayTime, XrSpace baseSpace);
	void Draw(const glm::mat4& viewProjection, const glm::vec3& playerOffset,
		const vr::space::VirtualOriginTransform& origin);
	void Shutdown();
	// V7.2: a hand that is on the far side of a wall is not drawn this frame (visual only; no collider).
	void SetSuppressed(std::size_t side, bool suppressed) { if (side < suppressed_.size()) suppressed_[side] = suppressed; }
	[[nodiscard]] bool IsAvailable() const { return available_; }
	// Current frame wrist joint, in appSpace; no second locate or extension.
	[[nodiscard]] bool WristPose(std::size_t side, vr::space::RigPose& pose) const;

private:
	std::array<bool, 2> suppressed_{};
	struct Vertex { glm::vec3 position; glm::vec3 normal; };
	struct Hand {
		XrHandTrackerEXT tracker{XR_NULL_HANDLE};
		std::vector<XrPosef> bindPoses;
		std::vector<float> jointRadii;
		std::vector<XrHandJointEXT> jointParents;
		std::vector<XrVector3f> bindVertices, bindNormals;
		std::vector<XrVector2f> uvs;
		std::vector<XrVector4sFB> blendIndices;
		std::vector<XrVector4f> blendWeights;
		std::vector<int16_t> sourceIndices;
		std::vector<uint16_t> indices;
		std::vector<XrHandJointLocationEXT> joints;
		std::vector<glm::mat4> jointMatrices;
		std::vector<glm::mat4> inverseBindPoses;
		std::vector<Vertex> skinnedVertices;
		GLuint vao{}, vertexBuffer{}, indexBuffer{};
		GLsizei indexCount{};
		bool visible{};
	};

	bool InitializeHand(Hand& hand, XrHandEXT side);
	void ReleaseHand(Hand& hand, bool releaseGraphics);

	XrInstance instance_{XR_NULL_HANDLE};
	XrSession session_{XR_NULL_HANDLE};
	PFN_xrCreateHandTrackerEXT createHandTracker_{};
	PFN_xrDestroyHandTrackerEXT destroyHandTracker_{};
	PFN_xrLocateHandJointsEXT locateHandJoints_{};
	PFN_xrGetHandMeshFB getHandMesh_{};
	PFN_xrResumeSimultaneousHandsAndControllersTrackingMETA resumeSimultaneous_{};
	PFN_xrPauseSimultaneousHandsAndControllersTrackingMETA pauseSimultaneous_{};
	std::array<Hand, 2> hands_;
	GLuint program_{};
	GLint viewProjectionLocation_{-1};
	GLint playerOffsetLocation_{-1};
	GLint originRotationLocation_{-1};
	GLint originTranslationLocation_{-1};
	GLint colorLocation_{-1};
	bool available_{};
	bool simultaneousTracking_{};
};

} // namespace entornvgi::platform::android
