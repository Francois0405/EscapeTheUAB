#pragma once

// Lighting parameters shared by every renderer (desktop OpenGL and Quest GLES). Pure: no GL, no globals.
// The values come from the scene JSON (lamps, indirect light) and from the approved desktop look, so
// both platforms feed phong_shdrML with the same numbers. Slots follow the desktop convention:
// 0 = cool fill light, 1-2 = general lights (off), 3 = phone flashlight, 4..16 = scene lamps.

#include "src/physics/PhysicsScene.h"
#include "src/rendering/RetroSettings.h"
#include "src/rendering/ServerActivity.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace rendering
{
	constexpr int kMaxLights = 17;          // MaxLights in phong_shdrML
	constexpr int kFirstSceneLightSlot = 4;

	struct SceneLight
	{
		glm::vec4 position{0.0f, 0.0f, 0.0f, 1.0f};   // w = 1 point light, w = 0 directional
		glm::vec4 diffuse{0.0f}, specular{0.0f};
		glm::vec3 attenuation{0.0f, 0.0f, 1.0f};       // x quadratic, y linear, z constant
		bool restricted = false;
		glm::vec3 spotDirection{0.0f, 0.0f, -1.0f};
		float spotCosCutoff = -1.0f, spotInnerCosCutoff = -1.0f, spotExponent = 1.0f;
		bool areaSource = false;
		glm::vec3 areaAxisU{1.0f, 0.0f, 0.0f}, areaAxisV{0.0f, 0.0f, 1.0f};
		glm::vec2 areaHalfSize{0.0f};
		bool on = false;
		std::string id;   // scene object that owns the lamp: stable identity for baked data and the editor
	};

	// Global parameters sent once per frame.
	struct SceneLighting
	{
		glm::vec4 ambient{0.26f, 0.27f, 0.30f, 1.0f};   // LightModelAmbient (desktop "ll_amb")
		float indirectIntensity = 0.16f, indirectAmbientBase = 0.025f, directLightScale = 1.0f;
		glm::vec3 indirectFloorColor{0.42f, 0.46f, 0.43f}, indirectSkyColor{0.24f, 0.28f, 0.34f};
		float fogDensity = retro::Settings{}.fogDensity;   // official PSX Classic value
	};

	inline SceneLighting LightingFromScene(const SceneData& scene)
	{
		SceneLighting lighting;
		lighting.indirectIntensity = scene.indirectIntensity;
		lighting.indirectAmbientBase = scene.indirectAmbientBase;
		lighting.indirectFloorColor = scene.indirectFloorColor;
		lighting.indirectSkyColor = scene.indirectSkyColor;
		return lighting;
	}

	// Slot 0: cool low fill from +Z (PlayerAdapters.cpp sets this when gameplay starts).
	inline SceneLight FillLight()
	{
		SceneLight light;
		light.position = {0.0f, 0.0f, 1.0f, 0.0f};
		light.diffuse = {0.12f, 0.15f, 0.18f, 1.0f};
		light.specular = {0.03f, 0.03f, 0.03f, 1.0f};
		light.on = true;
		return light;
	}

	// The lamp of one scene object, regardless of its on/off state (geometry and colour only).
	inline SceneLight MakeSceneLight(const SceneObject& object)
	{
		const glm::mat4 model = physics::ObjectMatrix(object);
		const glm::vec3 axisU = glm::normalize(glm::vec3(model[0]));
		const glm::vec3 axisV = glm::normalize(glm::vec3(model[2]));
		const glm::vec3 direction = glm::normalize(glm::mat3(model) * glm::vec3(0.0f, -1.0f, 0.0f));
		const glm::vec3 position(model * glm::vec4(object.luz.desplazamiento, 1.0f));
		const bool dimmedCorridorLamp = object.id == "obj_Prop_Light_Wide_mesa_copy_copy_copy";
		const glm::vec3 tint = object.luz.color;
		const float intensity = object.luz.intensidad * (dimmedCorridorLamp ? 0.42f : 1.0f);
		SceneLight light;
		light.position = {position.x, position.y, position.z, 1.0f};
		light.diffuse = {tint.r * intensity, tint.g * intensity, tint.b * intensity, 1.0f};
		light.specular = {0.14f, 0.16f, 0.16f, 1.0f};
		// The violet fixture must not introduce a separate white specular highlight.
		if (object.id == "hirity_core_violet_light")
			light.specular = glm::vec4(tint * 0.08f, 1.0f);
		light.attenuation = {0.018f, 0.08f, 1.0f};
		light.restricted = true;
		light.spotDirection = direction;
		light.spotCosCutoff = std::cos(glm::radians(68.0f));
		light.spotInnerCosCutoff = std::cos(glm::radians(48.0f));
		light.spotExponent = 1.0f;
		light.areaSource = object.luz.areaSize.x > 0.0f && object.luz.areaSize.y > 0.0f;
		light.areaAxisU = axisU;
		light.areaAxisV = axisV;
		light.areaHalfSize = {object.luz.areaSize.x * glm::length(glm::vec3(model[0])) * 0.5f,
			object.luz.areaSize.y * glm::length(glm::vec3(model[2])) * 0.5f};
		light.on = object.luz.encendida;
		light.id = object.id;
		return light;
	}

	// Every lamp declared in the scene, lit or not, in scene order. Baked data is keyed on this list so that
	// switching a lamp off (or flickering it) never changes which channel belongs to which lamp.
	inline std::vector<SceneLight> BuildDeclaredLamps(const std::vector<SceneObject>& objects)
	{
		std::vector<SceneLight> lamps;
		for (const SceneObject& object : objects)
			if (object.luz.presente) lamps.push_back(MakeSceneLight(object));
		return lamps;
	}

	// Which lit lamps receive the shader slots when there are more than the shader holds.
	// DeclarationOrder keeps the approved look; NearestToViewer keeps the lamps closest to `viewer`.
	enum class LampSlotPolicy { DeclarationOrder, NearestToViewer };

	// Slots 4+: the lamps declared in the scene. Exactly the rules desktop used in updateSceneLights():
	// one dimmed lamp in the corridor (same white tint as its neighbours), 68/48 degree cone, 0.018/0.08/1 attenuation, area lamps sampled
	// over their rectangle. `unslotted` counts lamps that did not fit.
	inline std::vector<SceneLight> BuildSceneLights(const std::vector<SceneObject>& objects, bool lampsEnabled, std::size_t* unslotted = nullptr,
		LampSlotPolicy policy = LampSlotPolicy::DeclarationOrder, const glm::vec3& viewer = glm::vec3(0.0f))
	{
		std::vector<SceneLight> lights;
		if (unslotted) *unslotted = 0;
		if (!lampsEnabled) return lights;
		for (const SceneObject& object : objects) {
			if (!object.luz.presente || !object.luz.encendida) continue;
			lights.push_back(MakeSceneLight(object));
		}
		const std::size_t capacity = static_cast<std::size_t>(kMaxLights - kFirstSceneLightSlot);
		if (lights.size() > capacity) {
			if (unslotted) *unslotted = lights.size() - capacity;
			if (policy == LampSlotPolicy::NearestToViewer) {
				// stable: equal distances keep scene order; the survivors keep scene order too (slot = scene order)
				std::vector<std::size_t> order(lights.size());
				for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
				std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
					return glm::distance(glm::vec3(lights[a].position), viewer) < glm::distance(glm::vec3(lights[b].position), viewer); });
				order.resize(capacity);
				std::sort(order.begin(), order.end());
				std::vector<SceneLight> kept;
				for (const std::size_t i : order) kept.push_back(lights[i]);
				lights = std::move(kept);
			} else {
				// Lamps that change over time (flicker, hue) always keep a slot; the static ones fill the rest, the
				// brightest first (scene order breaks ties), and the survivors go back to scene order. Static light
				// is the part that would be baked; only the dynamic lamps need the live slot.
				std::vector<std::size_t> order(lights.size());
				for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
				const auto dynamic = [&](std::size_t i) { return server_activity::IsDynamicLamp(lights[i].id); };
				const auto strength = [&](std::size_t i) { return lights[i].diffuse.r + lights[i].diffuse.g + lights[i].diffuse.b; };
				std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
					if (dynamic(a) != dynamic(b)) return dynamic(a);
					return strength(a) > strength(b); });
				order.resize(capacity);
				std::sort(order.begin(), order.end());
				std::vector<SceneLight> kept;
				for (const std::size_t i : order) kept.push_back(lights[i]);
				lights = std::move(kept);
			}
		}
		return lights;
	}

	// The lamp slots are full and the dimmed corridor lamp is the one left over, so its stretch stayed dark under a
	// glowing tube. During play it borrows a general slot that only the menu storm uses; the 17 slots do not change.
	inline constexpr int kCorridorSpillSlot = 2;
	inline constexpr std::string_view kCorridorLampId = "obj_Prop_Light_Wide_mesa_copy_copy_copy";
	inline bool CorridorSpillLamp(const std::vector<SceneObject>& objects, bool lampsEnabled, SceneLight& out)
	{
		if (!lampsEnabled) return false;
		for (const SceneLight& light : BuildSceneLights(objects, true))
			if (light.id == kCorridorLampId) return false;
		for (const SceneObject& object : objects)
			if (object.id == kCorridorLampId && object.luz.presente && object.luz.encendida) {
				out = MakeSceneLight(object);
				return true;
			}
		return false;
	}

	// Phong exponent from the material roughness (same mapping the desktop renderer uses per instance).
	inline float ShininessFromRoughness(float roughness)
	{
		const float r = std::clamp(roughness, 0.0f, 1.0f);
		return 4.0f + std::pow(1.0f - r, 4.0f) * 124.0f;
	}

	// 1 for ordinary meshes; for lamp meshes the emission follows the lamp switch.
	inline float LampEmissionScale(const SceneObject& object, bool lampsEnabled)
	{
		return object.luz.presente ? (object.luz.encendida && lampsEnabled ? 1.0f : 0.0f) : 1.0f;
	}
}
