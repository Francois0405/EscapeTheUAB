#pragma once

// Physical wrist watch for the Quest client: procedural mesh (original geometry, no third-party asset),
// how it sits on the left wrist and what its screen shows. Pure data, so it is testable on the desktop.
//
// Watch frame (metres): origin on the wrist axis; +X along the forearm towards the fingers (screen right),
// +Y across the wrist (screen up), +Z out of the back of the hand (screen normal).

#include "VrSpaceTransforms.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace vr::watch {

// ---------------------------------------------------------------------------------------------------
// Dimensions
// ---------------------------------------------------------------------------------------------------
inline constexpr float kWristHalfWidth = 0.029f, kWristHalfDepth = 0.020f;   // strap ellipse (Y, Z)
inline constexpr float kStrapHalfWidth = 0.011f, kStrapThickness = 0.0028f;
inline constexpr float kCaseHalfX = 0.022f, kCaseHalfY = 0.023f, kCaseBackZ = 0.0205f, kCaseTopZ = 0.0325f;
inline constexpr float kScreenHalfX = 0.016f, kScreenHalfY = 0.013f;
inline constexpr float kGlassZ = kCaseTopZ + 0.0003f;
inline constexpr float kBezelZ = kCaseTopZ + 0.0012f;
// The dynamic canvas floats just above the glass (depth tested against it) and below the bezel.
inline constexpr float kScreenZ = kGlassZ + 0.0004f;
inline constexpr float kScreenPixelToMeter = 0.0002f;
inline constexpr float kScreenPixelsX = 2.0f * kScreenHalfX / kScreenPixelToMeter;   // 160
inline constexpr float kScreenPixelsY = 2.0f * kScreenHalfY / kScreenPixelToMeter;   // 130

// ---------------------------------------------------------------------------------------------------
// Mesh: flat shaded triangle list, built once
// ---------------------------------------------------------------------------------------------------
struct Vertex {
	glm::vec3 position;
	glm::vec3 normal;
	glm::vec4 color;   // rgb = albedo, a = self lit fraction (never adds a scene light)
};

namespace detail {
	// Deterministic wear: the same watch on every run and on both eyes.
	inline float Grain(const glm::vec3& p) {
		const auto q = [](float v) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(v * 20000.0f))); };
		std::uint32_t h = q(p.x) * 73856093u ^ q(p.y) * 19349663u ^ q(p.z) * 83492791u;
		h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
		return static_cast<float>(h & 1023u) / 1023.0f;
	}

	struct Builder {
		std::vector<Vertex> out;
		void Triangle(glm::vec3 a, glm::vec3 b, glm::vec3 c, const glm::vec3& facing, const glm::vec4& color) {
			glm::vec3 n = glm::cross(b - a, c - a);
			const float length = glm::length(n);
			if (length < 1.0e-10f) return;
			n /= length;
			if (glm::dot(n, facing) < 0.0f) { n = -n; std::swap(b, c); }
			const float wear = 0.88f + 0.24f * Grain((a + b + c) / 3.0f);
			const glm::vec4 worn(glm::vec3(color) * wear, color.a);
			out.push_back({a, n, worn}); out.push_back({b, n, worn}); out.push_back({c, n, worn});
		}
		void Quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
			const glm::vec3& facing, const glm::vec4& color) {
			Triangle(a, b, c, facing, color);
			Triangle(a, c, d, facing, color);
		}
		void Box(const glm::vec3& lo, const glm::vec3& hi, const glm::vec4& color) {
			const glm::vec3 p[8]{{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
				{lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
			Quad(p[0], p[1], p[2], p[3], {0, 0, -1}, color);
			Quad(p[4], p[5], p[6], p[7], {0, 0, 1}, color);
			Quad(p[0], p[1], p[5], p[4], {0, -1, 0}, color);
			Quad(p[3], p[2], p[6], p[7], {0, 1, 0}, color);
			Quad(p[0], p[3], p[7], p[4], {-1, 0, 0}, color);
			Quad(p[1], p[2], p[6], p[5], {1, 0, 0}, color);
		}
		// Short cylinder; `axis` 0 = X (side buttons), 2 = Z (screws).
		void Cylinder(const glm::vec3& centre, int axis, float radius, float halfLength, int sides, const glm::vec4& color) {
			glm::vec3 along(0.0f), u(0.0f), v(0.0f);
			along[axis] = 1.0f; u[(axis + 1) % 3] = 1.0f; v[(axis + 2) % 3] = 1.0f;
			for (int i = 0; i < sides; ++i) {
				const float a0 = 6.2831853f * static_cast<float>(i) / static_cast<float>(sides);
				const float a1 = 6.2831853f * static_cast<float>(i + 1) / static_cast<float>(sides);
				const glm::vec3 r0 = (u * std::cos(a0) + v * std::sin(a0)) * radius;
				const glm::vec3 r1 = (u * std::cos(a1) + v * std::sin(a1)) * radius;
				const glm::vec3 low = centre - along * halfLength, high = centre + along * halfLength;
				Quad(low + r0, low + r1, high + r1, high + r0, r0 + r1, color);
				Triangle(low, low + r0, low + r1, -along, color);
				Triangle(high, high + r0, high + r1, along, color);
			}
		}
	};

	inline std::array<glm::vec3, 8> Octagon(float halfX, float halfY, float chamfer, float z) {
		return {{{-halfX + chamfer, -halfY, z}, {halfX - chamfer, -halfY, z}, {halfX, -halfY + chamfer, z},
			{halfX, halfY - chamfer, z}, {halfX - chamfer, halfY, z}, {-halfX + chamfer, halfY, z},
			{-halfX, halfY - chamfer, z}, {-halfX, -halfY + chamfer, z}}};
	}
}

inline std::vector<Vertex> BuildMesh() {
	detail::Builder mesh;
	const glm::vec4 strap(0.135f, 0.118f, 0.096f, 0.0f), strapEdge(0.085f, 0.075f, 0.062f, 0.0f);
	const glm::vec4 body(0.135f, 0.150f, 0.155f, 0.0f), bevel(0.235f, 0.250f, 0.250f, 0.0f);
	const glm::vec4 metal(0.34f, 0.33f, 0.30f, 0.0f), scratch(0.42f, 0.43f, 0.41f, 0.0f);
	const glm::vec4 glass(0.020f, 0.050f, 0.043f, 0.6f);

	// Strap: a flat band swept around the elliptical wrist section.
	constexpr int kSegments = 40;
	const auto ring = [](int i, float x, float grow) {
		const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(kSegments);
		const glm::vec3 p(0.0f, kWristHalfWidth * std::cos(a), kWristHalfDepth * std::sin(a));
		const glm::vec3 n = glm::normalize(glm::vec3(0.0f, std::cos(a) / kWristHalfWidth, std::sin(a) / kWristHalfDepth));
		return p + n * grow + glm::vec3(x, 0.0f, 0.0f);
	};
	for (int i = 0; i < kSegments; ++i) {
		const float w = kStrapHalfWidth, t = kStrapThickness;
		const glm::vec3 out = glm::normalize(ring(i, 0, t) + ring(i + 1, 0, t));
		mesh.Quad(ring(i, -w, t), ring(i + 1, -w, t), ring(i + 1, w, t), ring(i, w, t), out, strap);
		mesh.Quad(ring(i, -w, 0), ring(i + 1, -w, 0), ring(i + 1, w, 0), ring(i, w, 0), -out, strapEdge);
		mesh.Quad(ring(i, -w, 0), ring(i + 1, -w, 0), ring(i + 1, -w, t), ring(i, -w, t), {-1, 0, 0}, strapEdge);
		mesh.Quad(ring(i, w, 0), ring(i + 1, w, 0), ring(i + 1, w, t), ring(i, w, t), {1, 0, 0}, strapEdge);
	}
	// Buckle under the wrist and a keeper loop beside it.
	mesh.Box({-0.0125f, -0.008f, -0.0252f}, {0.0125f, 0.008f, -0.0222f}, metal);
	mesh.Box({-0.0118f, -0.0165f, -0.0240f}, {0.0118f, -0.0125f, -0.0205f}, strapEdge);

	// Case: back plate, wall and top bevel, then the top face under the glass.
	const auto rings = std::array<std::array<glm::vec3, 8>, 4>{{
		detail::Octagon(kCaseHalfX - 0.002f, kCaseHalfY - 0.002f, 0.007f, kCaseBackZ),
		detail::Octagon(kCaseHalfX, kCaseHalfY, 0.008f, kCaseBackZ + 0.0025f),
		detail::Octagon(kCaseHalfX, kCaseHalfY, 0.008f, kCaseTopZ - 0.0025f),
		detail::Octagon(kCaseHalfX - 0.002f, kCaseHalfY - 0.002f, 0.0068f, kCaseTopZ)}};
	for (std::size_t band = 0; band + 1 < rings.size(); ++band)
		for (std::size_t i = 0; i < 8; ++i) {
			const std::size_t j = (i + 1) % 8;
			glm::vec3 facing = rings[band][i] + rings[band][j] + rings[band + 1][i] + rings[band + 1][j];
			facing.z = band == 0 ? -0.04f : band == 2 ? 0.04f : 0.0f;
			mesh.Quad(rings[band][i], rings[band][j], rings[band + 1][j], rings[band + 1][i], facing,
				band == 2 ? bevel : body);
		}
	for (std::size_t i = 0; i < 8; ++i) {
		mesh.Triangle({0, 0, kCaseBackZ}, rings[0][i], rings[0][(i + 1) % 8], {0, 0, -1}, body);
		mesh.Triangle({0, 0, kCaseTopZ}, rings[3][i], rings[3][(i + 1) % 8], {0, 0, 1}, body);
	}
	// Screen glass and the raised bezel that frames it.
	mesh.Quad({-kScreenHalfX, -kScreenHalfY, kGlassZ}, {kScreenHalfX, -kScreenHalfY, kGlassZ},
		{kScreenHalfX, kScreenHalfY, kGlassZ}, {-kScreenHalfX, kScreenHalfY, kGlassZ}, {0, 0, 1}, glass);
	const float bx = kScreenHalfX + 0.002f, by = kScreenHalfY + 0.002f;
	mesh.Box({-bx, kScreenHalfY, kCaseTopZ}, {bx, by, kBezelZ}, bevel);
	mesh.Box({-bx, -by, kCaseTopZ}, {bx, -kScreenHalfY, kBezelZ}, bevel);
	mesh.Box({-bx, -kScreenHalfY, kCaseTopZ}, {-kScreenHalfX, kScreenHalfY, kBezelZ}, bevel);
	mesh.Box({kScreenHalfX, -kScreenHalfY, kCaseTopZ}, {bx, kScreenHalfY, kBezelZ}, bevel);
	// Lugs, side buttons, corner screws.
	for (const float side : {-1.0f, 1.0f}) {
		for (const float x : {-0.0135f, 0.0135f})
			mesh.Box({x - 0.0025f, side > 0 ? 0.0205f : -0.0275f, 0.0175f}, {x + 0.0025f, side > 0 ? 0.0275f : -0.0205f, 0.0262f}, body);
		for (const float x : {-0.0155f, 0.0155f})
			mesh.Cylinder({x, side * 0.0178f, kCaseTopZ + 0.0003f}, 2, 0.0016f, 0.0005f, 6, metal);
	}
	mesh.Cylinder({kCaseHalfX + 0.0012f, 0.009f, 0.0265f}, 0, 0.0028f, 0.0018f, 8, metal);
	mesh.Cylinder({kCaseHalfX + 0.0012f, -0.009f, 0.0265f}, 0, 0.0028f, 0.0018f, 8, metal);
	mesh.Cylinder({-kCaseHalfX - 0.0012f, 0.0f, 0.0265f}, 0, 0.0034f, 0.0018f, 8, metal);
	// Two scratches across the lower bezel and bevel: a used watch, not a new one.
	const float z = kBezelZ + 0.00005f;
	mesh.Quad({-0.012f, -0.0147f, z}, {-0.006f, -0.0137f, z}, {-0.006f, -0.01345f, z}, {-0.012f, -0.01445f, z}, {0, 0, 1}, scratch);
	mesh.Quad({0.004f, -0.0141f, z}, {0.011f, -0.0149f, z}, {0.011f, -0.01468f, z}, {0.004f, -0.01388f, z}, {0, 0, 1}, scratch);
	return mesh.out;
}

// ---------------------------------------------------------------------------------------------------
// Placement: the model follows the tracked wrist and never turns towards the head
// ---------------------------------------------------------------------------------------------------
// Tuning values for the physical check.
inline constexpr float kJointProximalOffset = 0.028f;        // from the wrist joint towards the elbow
inline constexpr float kGripProximalOffset = 0.085f;         // from the palm centre to the watch
inline constexpr float kGripDorsalOffset = 0.004f;

// `pose` must already be in the render world. Left wrist only.
// Hand joint (XR_EXT_hand_tracking): +Y back of the hand, +Z towards the elbow.
// Grip pose, left hand (OpenXR): -X back of the hand; the forearm leaves between +Y and +Z.
inline bool Mount(const space::RigPose& pose, bool handJoint, glm::mat4& world) {
	if (!space::IsUsablePose(pose.position, pose.orientation)) return false;
	const glm::quat q = glm::normalize(pose.orientation);
	const glm::vec3 proximal = handJoint ? glm::vec3(0, 0, 1) : glm::normalize(glm::vec3(0.0f, 0.8f, 0.6f));
	const glm::vec3 dorsal = handJoint ? glm::vec3(0, 1, 0) : glm::vec3(-1, 0, 0);
	const glm::vec3 x = -proximal, y = glm::cross(dorsal, x);
	const glm::vec3 local = handJoint ? proximal * kJointProximalOffset
		: proximal * kGripProximalOffset + dorsal * kGripDorsalOffset;
	const glm::vec3 origin = pose.position + q * local;
	world = glm::mat4(glm::vec4(q * x, 0), glm::vec4(q * y, 0), glm::vec4(q * dorsal, 0), glm::vec4(origin, 1));
	return true;
}

inline glm::mat4 ScreenTransform(const glm::mat4& world) {
	glm::mat4 screen = world;
	screen[3] = world * glm::vec4(0, 0, kScreenZ, 1);
	return screen;
}

// Is the player looking at the watch? Only drives the backlight; the model is always on the wrist.
// Wider limits to stay lit than to light up, so it does not flicker at the edge.
inline bool Consulting(const space::RigPose& head, const glm::mat4& world, bool was) {
	if (!space::IsUsablePose(head.position, head.orientation)) return false;
	const glm::mat4 screen = ScreenTransform(world);
	const glm::vec3 delta = glm::vec3(screen[3]) - head.position;
	const float distance = glm::length(delta);
	if (!std::isfinite(distance) || distance < 0.12f || distance > (was ? 0.95f : 0.80f)) return false;
	const glm::vec3 towards = delta / distance;
	const glm::vec3 forward = glm::normalize(head.orientation) * glm::vec3(0, 0, -1);
	return glm::dot(towards, forward) >= (was ? 0.76f : 0.84f) &&
		glm::dot(glm::vec3(screen[2]), -towards) >= (was ? 0.35f : 0.55f);
}

// ---------------------------------------------------------------------------------------------------
// Screen contents: flat rectangles in canvas pixels (origin at the centre, y down), no font needed
// ---------------------------------------------------------------------------------------------------
struct ScreenState {
	int hour = 0;                // 0..6, the authoritative run clock
	int seconds = 0;             // remaining, or elapsed beyond the target in overtime
	bool overtime = false;
	int progressPixels = 0;      // 0..150, night progress bar
	int sanity = 100;
	bool alert = false;          // hour chime
	bool lit = false;            // the player is looking at it
	bool operator==(const ScreenState&) const = default;
};
struct Quad2 { float x0, y0, x1, y1; glm::vec4 color; };

namespace detail {
	inline constexpr std::array<unsigned, 10> kSevenDigits{0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
	// top, upper right, lower right, bottom, lower left, upper left, middle (26 x 42 cell)
	inline constexpr std::array<std::array<float, 4>, 7> kSegmentCells{{
		{4, 0, 22, 4}, {22, 4, 26, 19}, {22, 23, 26, 38}, {4, 38, 22, 42}, {0, 23, 4, 38}, {0, 4, 4, 19}, {4, 19, 22, 23}}};

	inline void Digit(std::vector<Quad2>& out, int digit, float x, float y, float scale, const glm::vec4& on, const glm::vec4& off) {
		for (std::size_t i = 0; i < kSegmentCells.size(); ++i) {
			const auto& s = kSegmentCells[i];
			out.push_back({x + s[0] * scale, y + s[1] * scale, x + s[2] * scale, y + s[3] * scale,
				(kSevenDigits[static_cast<std::size_t>(digit % 10)] >> i) & 1u ? on : off});
		}
	}
	// 5 x 7 pixel letters, one byte per row, only the ones the screen uses.
	inline std::array<std::uint8_t, 7> Glyph(char c) {
		switch (c) {
			case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
			case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
			case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
			case 'D': return {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E};
			case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
			case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
			case 'N': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
			case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
			case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
			case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
			case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
			case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
			case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
			default: return {};
		}
	}
	inline void Label(std::vector<Quad2>& out, std::string_view text, float x, float y, float pixel, const glm::vec4& color) {
		for (const char c : text) {
			const auto rows = Glyph(c);
			for (int row = 0; row < 7; ++row)
				for (int column = 0; column < 5; ++column)
					if (rows[static_cast<std::size_t>(row)] & (0x10 >> column))
						out.push_back({x + column * pixel, y + row * pixel, x + (column + 1) * pixel, y + (row + 1) * pixel, color});
			x += 6.0f * pixel;
		}
	}
}

inline std::vector<Quad2> ScreenQuads(const ScreenState& s) {
	std::vector<Quad2> out;
	const float level = s.lit || s.alert ? 1.0f : 0.62f;
	const auto dim = [level](float r, float g, float b) { return glm::vec4(r * level, g * level, b * level, 1.0f); };
	const glm::vec4 back = dim(0.030f, 0.085f, 0.070f), ghost = dim(0.060f, 0.135f, 0.115f), soft = dim(0.62f, 0.78f, 0.70f);
	const glm::vec4 main = s.overtime ? dim(1.0f, 0.30f, 0.20f) : s.hour >= 5 ? dim(1.0f, 0.60f, 0.24f) : dim(0.97f, 0.84f, 0.42f);
	const glm::vec4 pink = dim(0.98f, 0.58f, 0.70f);
	const float hx = kScreenPixelsX * 0.5f, hy = kScreenPixelsY * 0.5f;
	out.push_back({-hx, -hy, hx, hy, back});
	detail::Label(out, "UAB", -74, -61, 1.5f, soft);
	detail::Label(out, "AM", 57, -61, 1.5f, main);
	out.push_back({-4, -59, 4, -53, s.alert ? main : ghost});   // alert lamp

	const int hour = std::clamp(s.hour, 0, 6);
	const int digits[]{hour / 10, hour % 10, 0, 0};
	const float xs[]{-68, -37, 11, 42};
	for (int d = 0; d < 4; ++d) detail::Digit(out, digits[d], xs[d], -47, 1.0f, main, ghost);
	out.push_back({-3, -36, 3, -30, main});
	out.push_back({-3, -22, 3, -16, main});

	const int seconds = std::clamp(s.seconds, 0, 99 * 60 + 59);
	detail::Label(out, s.overtime ? "EXTRA" : "RESTAN", -74, 9, 1.6f, s.overtime ? main : soft);
	const int time[]{seconds / 60 / 10, seconds / 60 % 10, seconds % 60 / 10, seconds % 60 % 10};
	const float tx[]{6, 22, 45, 61};
	for (int d = 0; d < 4; ++d) detail::Digit(out, time[d], tx[d], 4, 0.5f, main, ghost);
	out.push_back({39, 10, 42, 13, main});
	out.push_back({39, 18, 42, 21, main});

	const float filled = static_cast<float>(std::clamp(s.progressPixels, 0, 150));
	for (int i = 0; i < 6; ++i) {
		const float x = -75.0f + 25.0f * i, width = std::clamp(filled - 25.0f * i, 0.0f, 22.0f);
		out.push_back({x, 29, x + 22, 34, ghost});
		if (width > 0) out.push_back({x, 29, x + width, 34, main});
	}

	const int sanity = std::clamp(s.sanity, 0, 100);
	detail::Label(out, "CORDURA", -74, 43, 1.5f, pink);
	const int parts[]{sanity / 100, sanity / 10 % 10, sanity % 10};
	for (int d = sanity >= 100 ? 0 : sanity >= 10 ? 1 : 2; d < 3; ++d)
		detail::Digit(out, parts[d], 30.0f + 15.0f * d, 39, 0.44f, pink, ghost);
	out.push_back({-75, 59, 75, 63, ghost});
	if (sanity > 0) out.push_back({-75, 59, -75 + 1.5f * sanity, 63, pink});
	return out;
}

} // namespace vr::watch
