#pragma once

// A single world-space light for the centre head pose, shared by both eyes.
// No gameplay, hand, battery or network state is changed.
#include "src/rendering/SceneLightUniforms.h"
#include "src/vr/VrSpaceTransforms.h"
#include <glm/gtc/matrix_transform.hpp>

namespace vr::headlamp
{
	inline constexpr int NativeSlot = 0; // compact native list, reserved even when off
	inline constexpr int SharedSlot = 3; // existing handheld-light slot, unused by native Quest
	// Half the PC resolution on each axis (one quarter of its depth texels).
	inline constexpr int ShadowResolution = 512;
	inline constexpr float ShadowNear = 0.04f, ShadowFar = 9.0f;
	inline constexpr float ShadowAperture = 76.0f; // 34-degree half cone + filtering margin
	inline constexpr float Range = ShadowFar;

	inline glm::mat4 ShadowProjection(const glm::vec3& origin, const glm::vec3& direction)
	{
		const glm::vec3 forward = glm::normalize(direction);
		const glm::vec3 up = std::abs(forward.z) < 0.95f ? glm::vec3(0,0,1) : glm::vec3(0,1,0);
		return glm::perspective(glm::radians(ShadowAperture), 1.0f, ShadowNear, ShadowFar) *
			glm::lookAt(origin, origin + forward, up);
	}

	inline bool Active(bool enabled, bool playing, bool menuBlocking, bool trackingValid, bool focused)
	{
		return enabled && playing && !menuBlocking && trackingValid && focused;
	}

	inline rendering::SceneLight Build(const space::RigPose& head, const glm::mat4& xrToGame, bool active)
	{
		rendering::SceneLight light;
		if (!active || !space::IsFinite(head.position)) return light;
		const float length = glm::length(head.orientation);
		if (!std::isfinite(length) || length < 1e-5f) return light;
		const glm::quat rotation = head.orientation / length;
		const glm::vec3 xrPosition = head.position + rotation * glm::vec3(0, .055f, 0);
		const glm::vec3 position = glm::vec3(xrToGame * glm::vec4(xrPosition, 1));
		const glm::vec3 direction = glm::mat3(xrToGame) * (rotation * glm::vec3(0, 0, -1));
		const float dirLength = glm::length(direction);
		if (!space::IsFinite(position) || !space::IsFinite(direction) || dirLength < 1e-5f) return light;
		light.position = glm::vec4(position, 1);
		light.spotDirection = direction / dirLength;
		light.diffuse = {3.15f, 3.25f, 3.4f, 1.0f};
		light.specular = {.055f, .06f, .07f, 1.0f};
		light.attenuation = {.085f, .12f, 1.0f};
		light.restricted = true;
		light.spotCosCutoff = std::cos(glm::radians(34.0f));
		light.spotInnerCosCutoff = std::cos(glm::radians(12.0f));
		light.on = true;
		return light;
	}
}
