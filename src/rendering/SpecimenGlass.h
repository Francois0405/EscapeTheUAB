// Broken glass cylinder of the specimen capsule, shared by the desktop and Quest renderers: additive, no depth
// write, no texture and no vertex buffer (gl_VertexID). Radius and heights match tools/specimen_capsule/generate.py.
#pragma once

namespace rendering::glass
{
	inline constexpr int kSegments = 48;
	inline constexpr int kVertexCount = kSegments * 6;

	// Needs an empty vertex array. Model space of the capsule: axis on the origin, Z up. Without the #version line.
	inline constexpr char kVertexBody[] = R"(
uniform mat4 uViewProjection;
uniform mat4 uModel;
out vec2 vSurface;    // arc around the axis and height, metres
out vec3 vPosition;
out vec3 vNormal;
void main() {
    vec2 corners[6] = vec2[6](vec2(0,0), vec2(1,0), vec2(1,1), vec2(0,0), vec2(1,1), vec2(0,1));
    vec2 c = corners[gl_VertexID % 6];
    float angle = (float(gl_VertexID / 6) + c.x) * 6.28318530718 / 48.0;
    vec3 radial = vec3(cos(angle), sin(angle), 0.0);
    vec4 world = uModel * vec4(radial.xy * 0.74, mix(0.17, 2.12, c.y), 1.0);
    vSurface = vec2(angle * 0.74, mix(0.17, 2.12, c.y));
    vPosition = world.xyz;
    vNormal = mat3(uModel) * radial;
    gl_Position = uViewProjection * world;
})";
	// GlassColor(vec3) is supplied per platform (gamma space on desktop, linear on Quest).
	inline constexpr char kFragmentBody[] = R"(
in vec2 vSurface;
in vec3 vPosition;
in vec3 vNormal;
uniform vec3 uEyeGame;
uniform float uFogDensity;
out vec4 outColor;
float segment(vec2 p, vec2 a, vec2 b) {
    vec2 ab = b - a;
    float t = clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
    return length(p - a - ab * t);
}
void main() {
    // Jagged hole facing south-east (-60 degrees), at chest height.
    vec2 hole = vec2(5.2359878 * 0.74, 1.18);
    vec2 d = (vSurface - hole) * vec2(1.25, 1.0);
    float spoke = atan(d.y, d.x);
    float edge = 0.33 + 0.085 * sin(spoke * 5.0 + 1.3) + 0.06 * sin(spoke * 11.0);
    float r = length(d);
    if (r < edge) discard;
    float crack = 9.0;
    crack = min(crack, segment(vSurface, hole + vec2(0.20, 0.22), hole + vec2(0.46, 0.62)));
    crack = min(crack, segment(vSurface, hole + vec2(0.46, 0.62), hole + vec2(0.40, 0.90)));
    crack = min(crack, segment(vSurface, hole + vec2(-0.24, 0.16), hole + vec2(-0.62, 0.34)));
    crack = min(crack, segment(vSurface, hole + vec2(-0.20, -0.22), hole + vec2(-0.38, -0.70)));
    crack = min(crack, segment(vSurface, hole + vec2(0.25, -0.12), hole + vec2(0.66, -0.36)));
    crack = min(crack, segment(vSurface, hole + vec2(0.46, 0.62), hole + vec2(0.72, 0.66)));
    float facing = abs(dot(normalize(vNormal), normalize(uEyeGame - vPosition)));
    float rim = pow(1.0 - facing, 2.0);
    float angle = vSurface.x / 0.74;
    float streak = pow(max(0.0, cos(angle - 3.9)), 40.0) + 0.5 * pow(max(0.0, cos(angle - 0.7)), 90.0);
    float low = 1.0 - smoothstep(0.17, 0.85, vSurface.y);
    vec3 color = vec3(0.012, 0.038, 0.026) + vec3(0.07, 0.20, 0.14) * rim + vec3(0.07, 0.11, 0.10) * streak +
        vec3(0.012, 0.085, 0.040) * low;
    color += vec3(0.30, 0.46, 0.40) * (1.0 - smoothstep(0.002, 0.009, crack));
    color += vec3(0.34, 0.52, 0.45) * (1.0 - smoothstep(0.0, 0.016, r - edge));
    float clear = exp(-uFogDensity * max(length(vPosition - uEyeGame) - 3.0, 0.0));
    outColor = GlassColor(color * clear);
})";
}
