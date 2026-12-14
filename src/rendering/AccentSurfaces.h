#pragma once
// Door/board luminaires shared by the desktop and Quest renderers: same surfaces, same housing geometry
// (src/vr/QuestAccentLighting.h) and the same fixture shader body.
#include "src/animation/GlbAnimatedObjects.h"
#include "src/rendering/GlbModel.h"
#include "src/vr/QuestAccentLighting.h"
#include "src/gameplay/interaction/HelpTimers.h"

namespace rendering::accent
{
	inline constexpr char kSignDoorId[] = "hirity_core_server_door";
	inline constexpr float kSignClearance = 0.53f;

	// Only the DoorFrame node, so the fixtures stay on the frame while the leaf opens.
	inline vr::accent::Surface DoorSurface(const glb::AnimatedObject& door)
	{
		if (!door.modelo) return {};
		const glm::mat4 base = glb::ObjectBaseMatrix(door) * glb::YUpToZUpMatrix();
		vr::accent::Bounds bounds(glm::mat3(base) * glm::vec3(0, 0, 1));
		for (std::size_t node = 0; node < door.modelo->nodos.size(); ++node) {
			const auto& frame = door.modelo->nodos[node];
			if (frame.nombre != "DoorFrame" || frame.meshIndex < 0) continue;
			const glm::mat4 matrix = base * glb::NodeWorldMatrix(*door.modelo, door.pose, static_cast<int>(node));
			for (const auto& primitive : door.modelo->mallas[frame.meshIndex].primitivas)
				for (const auto& point : primitive.posiciones) bounds.Include(glm::vec3(matrix * glm::vec4(point, 1)));
		}
		vr::accent::Surface surface = bounds.Finish(true);
		if (door.id == kSignDoorId && surface.Valid()) {
			// The wall sign hangs over this doorway: the housing and the light it
			// casts start higher, and the light still reaches the floor.
			surface.top.z += kSignClearance;
			surface.height += kSignClearance;
		}
		return surface;
	}

	// Without the #version line: desktop uses GLSL 330, Quest GLSL ES 300.
	inline constexpr char kFixtureVertexBody[] = R"(
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aColor;
layout(location=2) in float aBoard;
uniform mat4 uViewProjection;
out vec3 vPosition;
out vec3 vColor;
out float vBoard;
void main() {
    vPosition = aPosition; vColor = aColor; vBoard = aBoard;
    gl_Position = uViewProjection * vec4(aPosition,1.0);
})";
	// uBoost is 0 except while the exit door is being highlighted on desktop.
	inline constexpr char kFixtureFragmentBody[] = R"(
in vec3 vPosition;
in vec3 vColor;
in float vBoard;
uniform float uBoardIntensity;
uniform vec3 uEyeGame;
uniform float uFogDensity;
uniform float uBoost;
out vec4 outColor;
void main() {
    vec3 lit = vColor * mix(1.0,uBoardIntensity,vBoard) * (1.0 + uBoost);
    float clear = exp(-uFogDensity * max(length(vPosition-uEyeGame)-3.0,0.0));
    outColor = FixtureColor(lit, clear);
})";
}
