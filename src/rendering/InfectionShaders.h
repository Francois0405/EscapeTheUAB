#pragma once
// GLSL of the 3D roots (HIRITY_CORRUPTION_V9). One source for desktop (#version 330 core) and Quest: EsVariant()
// rewrites the version line for GLES 3.0 so both backends compile exactly the same body.
#include <string>
#include <string_view>

namespace rendering::infection
{
inline constexpr char kRootsVertexGl [] = R"(#version 330 core
layout(location = 0) in vec3 aCenter;
layout(location = 1) in vec3 aDir;
layout(location = 2) in vec4 aData;   // radius, appear, phase, along
layout(location = 3) in float aAngle;
uniform mat4 uVP;
uniform float uTime;
uniform float uGrowSeconds;
out vec3 vWorld;
out vec3 vNormal;
out vec4 vData;
out float vAngle;
void main() {
	// Reveal by shader: the ring thickens from the centre line once its appearance time has passed.
	float grow = smoothstep(aData.y, aData.y + uGrowSeconds, uTime);
	vec3 p = aCenter + aDir * (aData.x * grow);
	vWorld = p; vNormal = aDir; vData = aData; vAngle = aAngle;
	gl_Position = uVP * vec4(p, 1.0);
})";

inline constexpr char kRootsFragmentGl [] = R"(#version 330 core
in vec3 vWorld;
in vec3 vNormal;
in vec4 vData;
in float vAngle;
uniform float uTime;
uniform vec4 uParams;       // transitionStart, transitionEnd, spatialSpread, unused
uniform vec3 uGreen;
uniform vec3 uLilac;
uniform vec3 uBase;
uniform float uActivity;
uniform vec3 uCamera;
uniform vec3 uLight;
uniform float uFog;
out vec4 FragColor;
float h21(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vn(vec2 p) {
	vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
	return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1)), f.x), f.y);
}
void main() {
	vec3 N = normalize(vNormal);
	vec3 V = normalize(uCamera - vWorld);
	float sp = vn(vec2(vWorld.x + vWorld.y * 0.37, vWorld.z * 1.7 + vWorld.y * 0.61) * 1.15);
	float k = smoothstep(uParams.x, uParams.y, uTime + (sp - 0.5) * uParams.z);
	vec3 glow = mix(uGreen, uLilac, k);
	// Dark, rough biomechanical shell (no leaves, no shine): noise-modulated carbon.
	float rough = vn(vWorld.xy * 46.0 + vWorld.z * 31.0) * 0.6 + vn(vWorld.yz * 120.0 + vWorld.x * 77.0) * 0.4;
	vec3 albedo = uBase * (0.55 + 0.95 * rough);
	vec3 L = normalize(uLight - vWorld);
	float diff = clamp(dot(N, L), 0.0, 1.0);
	vec3 col = albedo * (0.34 + 0.55 * diff);
	// Moderate emissive filament along the outward side + slow pulses travelling along the root.
	float strip = smoothstep(0.45, 0.95, cos(vAngle));
	float travel = 0.5 + 0.5 * sin(vData.w * 13.0 - uTime * 1.6 + vData.z * 6.2831);
	float act = clamp(uActivity, 0.0, 1.0);
	float level = (0.55 + 0.75 * pow(travel, 3.0)) * (0.8 + 0.9 * act);
	float rim = pow(1.0 - abs(dot(N, V)), 3.0);
	col += glow * (strip * level + 0.05 * rim);
	float d = length(uCamera - vWorld);
	if (uFog > 0.0) col = mix(vec3(0.045, 0.055, 0.080), col, exp(-uFog * max(d - 3.0, 0.0)));
	FragColor = vec4(col, 1.0);
})";


	// GLES 3.0 flavour of a "#version 330 core" source (precision qualifiers are required in fragment shaders).
	inline std::string EsVariant(std::string_view gl, bool fragment)
	{
		std::string out(gl);
		const std::string from = "#version 330 core";
		const auto at = out.find(from);
		if (at != std::string::npos)
			out.replace(at, from.size(), fragment ? "#version 300 es\nprecision highp float;" : "#version 300 es\nprecision highp float;");
		return out;
	}
}
