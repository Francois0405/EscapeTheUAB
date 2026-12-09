#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace vr::accent
{
	inline constexpr glm::vec3 kUp{0, 0, 1};
	struct Surface
	{
		glm::vec3 top{}, outward{0, -1, 0};
		float halfWidth{}, height{};
		bool twoSided{};
		bool Valid() const { return halfWidth > 0.01f && height > 0.01f; }
		glm::vec3 Right() const { return glm::cross(kUp, outward); }
	};

	// Project actual frame/board geometry onto an upright wall plane. No scene
	// coordinates are hardcoded, so relocating a door/board relocates its fixture.
	struct Bounds
	{
		glm::vec3 outward;
		glm::vec3 right;
		glm::vec3 lo{std::numeric_limits<float>::max()}, hi{-std::numeric_limits<float>::max()};
		bool populated{};
		explicit Bounds(glm::vec3 normal)
		{
			normal.z = 0;
			const float length = glm::length(normal);
			outward = length > 0.001f ? normal / length : glm::vec3(0, -1, 0);
			right = glm::cross(kUp, outward);
		}
		void Include(glm::vec3 p)
		{
			if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return;
			const glm::vec3 coords{glm::dot(p, right), glm::dot(p, outward), p.z};
			lo = glm::min(lo, coords); hi = glm::max(hi, coords); populated = true;
		}
		Surface Finish(bool twoSided) const
		{
			if (!populated) return {};
			const glm::vec3 top = right * ((lo.x + hi.x) * .5f) +
				outward * (twoSided ? (lo.y + hi.y) * .5f : hi.y) + kUp * hi.z;
			return {top, outward, (hi.x - lo.x) * .5f, hi.z - lo.z, twoSided};
		}
	};

	inline float Smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

	// A worn ballast dims irregularly, rather than flashing/strobing a bright VR
	// display. Two isolated dips per 13 s, each with a gradual fade and nonzero light.
	inline float BoardIntensity(double seconds)
	{
		if (!std::isfinite(seconds) || seconds < 0.0) return 1.0f;
		const float t = static_cast<float>(std::fmod(seconds, 13.0));
		const auto dip = [t](float start, float duration) {
			const float p = (t - start) / duration;
			return p <= 0.0f || p >= 1.0f ? 0.0f : Smooth(std::min(p, 1.0f - p) * 2.0f);
		};
		return 1.0f - .69f * dip(4.0f, .9f) - .52f * dip(10.2f, .7f);
	}

	struct FixtureVertex { glm::vec3 position; glm::vec3 color; float board; };

	// Low-poly housing and diffuser. Opaque depth-tested geometry, not an overlay.
	inline void AppendBox(std::vector<FixtureVertex>& vertices, glm::vec3 center, glm::vec3 right,
		glm::vec3 normal, glm::vec3 half, glm::vec3 color, float flicker)
	{
		glm::vec3 points[8];
		for (int i = 0; i < 8; ++i)
			points[i] = center + right * ((i & 1) ? half.x : -half.x) +
				normal * ((i & 2) ? half.y : -half.y) + kUp * ((i & 4) ? half.z : -half.z);
		// right=cross(up,normal), giving a left-handed basis (reverse the
		// usual cube triangles so the outer faces have CCW winding).
		constexpr int faces[] = {0,1,3, 0,3,2, 4,6,7, 4,7,5, 0,4,5, 0,5,1,
			2,3,7, 2,7,6, 0,2,6, 0,6,4, 1,5,7, 1,7,3};
		for (const int index : faces) vertices.push_back({points[index], color, flicker});
	}

	inline void AppendFixtures(std::vector<FixtureVertex>& vertices, const Surface& surface)
	{
		if (!surface.Valid()) return;
		const glm::vec3 right = surface.Right();
		const bool board = !surface.twoSided;
		const float halfWidth = board ? std::min(surface.halfWidth * .6f, 1.45f)
			: std::min(surface.halfWidth * .76f, .45f);
		for (int side : {1, -1}) {
			if (side < 0 && board) break;
			const glm::vec3 facing = surface.outward * static_cast<float>(side);
			const glm::vec3 center = surface.top + facing * (board ? .20f : .27f) +
				kUp * (board ? .047f : .12f);
			AppendBox(vertices, center, right, surface.outward, {halfWidth, .065f, .042f},
				{.105f, .12f, .13f}, 0.0f);
			AppendBox(vertices, center + facing * .066f - kUp * .006f, right, surface.outward,
				{halfWidth * .92f, .012f, .029f}, board ? glm::vec3(.69f,.78f,.82f) : glm::vec3(.78f,.69f,.53f),
				board ? 1.0f : 0.0f);
		}
	}
}
