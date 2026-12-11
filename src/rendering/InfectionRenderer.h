#pragma once
// HIRITY_CORRUPTION_V9 desktop renderer: surface-mask uniforms for the Phong program + 3D roots.
// Pure state lives in InfectionTimeline.h / InfectionData.h; this file only talks to OpenGL.
#include "framework.h"
#include "src/rendering/InfectionTimeline.h"

#include <glm/glm.hpp>
#include <string_view>

namespace rendering::infection
{
	struct FrameInput
	{
		double runSeconds = 0.0;   // gameplay run clock (paused/reset with the run)
		float activity = 0.0f;     // temporary Hirity reaction 0..1
		float fogDensity = 0.0f;
		bool enabled = true;       // false in editor / stereo previews that must not show the infection
	};

	bool IsReceiver(std::string_view objectId);

	// Uploads the constant tables and per-frame uniforms to the Phong program and binds the atlas. Leaves
	// uInfectionTime at 0 (no object receives anything until SetObjectActive is called).
	void BeginFrame(GLuint phongProgram, const FrameInput& input);
	void SetObjectActive(GLuint phongProgram, bool active);
	// Opaque tubes (sectors are frustum-culled). Call after the scene objects, before transparent decals.
	void DrawRoots(const glm::mat4& projection, const glm::mat4& view, const FrameInput& input);
	void Release();
	// Statistics of the last DrawRoots call (draw calls / triangles), for the performance report.
	struct Stats { int drawCalls = 0; int triangles = 0; };
	Stats LastStats();
}
