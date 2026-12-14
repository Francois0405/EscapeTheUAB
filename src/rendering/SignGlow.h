#pragma once
// Green halo of the damaged UAB sign, shared by the desktop and Quest renderers: one additive quad on the
// wall behind the letters. No Phong light slot, no texture and no vertex buffer (gl_VertexID).
#include <string_view>

namespace rendering::sign
{
	inline constexpr std::string_view kObjectId = "obj_logo_uab_aula";
	inline constexpr std::string_view kLitMaterial = "uab_luz";

	// Needs an empty vertex array and additive blending. Model space of the sign: front towards -Y, Z up;
	// 0.0205 is 4 mm in front of the wall. Draw six vertices. Without the #version line.
	inline constexpr char kGlowVertexBody[] = R"(
uniform mat4 uViewProjection;
uniform mat4 uModel;
out vec2 vLocal;
out vec3 vPosition;
void main() {
    vec2 corners[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(1,1), vec2(-1,-1), vec2(1,1), vec2(-1,1));
    vLocal = corners[gl_VertexID] * vec2(1.65, 0.85);
    vec4 world = uModel * vec4(vLocal.x, 0.0205, vLocal.y, 1.0);
    vPosition = world.xyz;
    gl_Position = uViewProjection * world;
})";
	// GlowColor(float) is supplied per platform (gamma space on desktop, linear on Quest).
	inline constexpr char kGlowFragmentBody[] = R"(
in vec2 vLocal;
in vec3 vPosition;
uniform float uLevel;
uniform vec3 uEyeGame;
uniform float uFogDensity;
out vec4 outColor;
float blob(float x) {
    vec2 d = (vLocal - vec2(x, 0.0)) / vec2(0.42, 0.44);
    return exp(-dot(d, d));
}
void main() {
    // One soft lobe per letter; the subtraction makes it vanish before the quad edges.
    float glow = clamp(max(blob(-0.74), max(blob(0.0), blob(0.74))) - 0.03, 0.0, 1.0);
    float clear = exp(-uFogDensity * max(length(vPosition - uEyeGame) - 3.0, 0.0));
    outColor = GlowColor(glow * uLevel * clear);
})";
}
