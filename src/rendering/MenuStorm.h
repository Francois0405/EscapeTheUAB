#pragma once

// Presentation-only storm. Shared PC/Quest timing and world-space window lamps.
// No new Phong slots, assets, simulation state or screen-space flashes.
#include "src/rendering/SceneLightUniforms.h"

#include <array>

namespace rendering::menu_storm
{
	inline constexpr int FirstSlot = 1;
	inline constexpr std::size_t SlotCount = 2;
	inline constexpr float VrStrength = .65f;

	inline float Envelope(double seconds)
	{
		if (!std::isfinite(seconds) || seconds < 0.0) return 0.0f;
		const double t = std::fmod(seconds, 49.0);
		const auto smooth = [](double x) {
			x = std::clamp(x, 0.0, 1.0);
			return x * x * (3.0 - 2.0 * x);
		};
		// Isolated, irregular sheet lightning, never a repeated strobe.
		for (double strike : {2.8, 14.6, 28.2, 38.0}) {
			const double p = t - strike;
			if (p >= 0.0 && p < .96)
				return static_cast<float>(smooth(p / .24) * (1.0 - smooth((p - .24) / .72)));
		}
		return 0.0f;
	}

	class Clock
	{
	public:
		float Step(bool active, double dt)
		{
			if (!active) elapsed_ = 0.0;
			else if (std::isfinite(dt) && dt > 0.0)
				elapsed_ = std::fmod(elapsed_ + std::min(dt, .25), 49.0);
			return active ? Envelope(elapsed_) : 0.0f;
		}
	private:
		double elapsed_{};
	};

	inline float GlassGlow(float strength) { return .35f * std::clamp(strength, 0.0f, 1.0f); }

	// The two largest exterior window openings are the long east-corridor
	// windows in the shipped scene. Recompute from the scene's actual openings,
	// not window-mesh origins (these do not coincide with the glass centre).
	// Other windows also catch the flash in the transparent glass pass.
	inline std::array<SceneLight, SlotCount> Lights(const std::vector<SceneObject>& objects, float strength)
	{
		std::array<SceneLight, SlotCount> lights{};
		std::array<float, SlotCount> widths{};
		if (!std::isfinite(strength) || strength <= 0.0f) return lights;
		strength = std::min(strength, 1.0f);
		for (const auto& wall : objects) {
			if (!wall.pared.presente || !wall.fisica.presente ||
				std::abs(wall.eulerRotation.x) > .01f || std::abs(wall.eulerRotation.y) > .01f) continue;
			const float yaw = glm::radians(wall.eulerRotation.z);
			const glm::vec3 horizontal(std::cos(yaw), std::sin(yaw), 0);
			glm::vec3 outward(-horizontal.y, horizontal.x, 0);
			// Exterior walls of this building surround the world origin.
			if (glm::dot(outward, wall.position) < 0.0f) outward = -outward;
			const float halfHeight = std::abs(wall.escala.z) * wall.fisica.halfExtents.z;
			const float halfThickness = std::abs(wall.escala.y) * wall.fisica.halfExtents.y;
			for (const auto& opening : wall.pared.aperturas) {
				if (!opening.id.starts_with("windowCreepy_") || !opening.idPuerta.empty() ||
					opening.ancho <= 0.0f || opening.alto <= 0.0f) continue;
				const glm::vec3 center = wall.position + horizontal * opening.centerU +
					glm::vec3(0, 0, opening.base + .5f * opening.alto - halfHeight);
				const glm::vec3 source = center + outward * (halfThickness + 1.75f) + glm::vec3(0, 0, .30f);

				SceneLight light;
				light.position = glm::vec4(source, 1.0f);
				light.diffuse = glm::vec4(glm::vec3(.76f, .88f, 1.0f) * (2.5f * strength), 1.0f);
				light.specular = glm::vec4(glm::vec3(.10f, .14f, .19f) * strength, 1.0f);
				light.attenuation = {.075f, .18f, 1.0f};
				light.restricted = true;
				light.spotDirection = glm::normalize(center - source);
				light.spotCosCutoff = std::cos(glm::radians(65.0f));
				light.spotInnerCosCutoff = std::cos(glm::radians(42.0f));
				light.on = true;
				// Keep the widest openings; stable ordering for equal widths.
				for (std::size_t i = 0; i < SlotCount; ++i) {
					if (opening.ancho <= widths[i]) continue;
					for (std::size_t j = SlotCount - 1; j > i; --j) {
						widths[j] = widths[j - 1];
						lights[j] = lights[j - 1];
					}
					widths[i] = opening.ancho;
					lights[i] = light;
					break;
				}
			}
		}
		return lights;
	}
}
