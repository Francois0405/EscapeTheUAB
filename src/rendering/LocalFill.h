// Local fill light without Phong slots: a cool lift for the maze and the green glow of the specimen capsule.
// The shading lives in phong_shdrML.frag (desktop and Quest shared shader) and QuestShaderSources.h.
#pragma once

#include <glm/glm.hpp>
#include <string_view>
#include <vector>

#include "src/scene/SceneLoader.h"

namespace rendering::localfill
{
	inline constexpr std::string_view kSpecimenId = "obj_capsula_especimen";
	inline constexpr std::string_view kMazeWallPrefix = "laberinto_sala3_pared";
	// Floor plan of the maze in game metres (xMin, yMin, xMax, yMax): north of the lab wall, west of the corridor.
	inline constexpr float kMazeRect[4] = {-12.0f, 7.1f, 7.66f, 21.05f};
	inline constexpr float kMazeStrength = 0.40f;

	struct State
	{
		float maze = 0.0f;
		glm::vec4 specimen{0.0f};   // capsule base in game space; w = strength, 0 = no capsule
	};

	// Read from the loaded scene every frame: the glow follows the capsule if it is moved in the editor.
	inline State FromScene(const std::vector<SceneObject>& objects)
	{
		State state;
		for (const SceneObject& object : objects) {
			if (object.id == kSpecimenId) state.specimen = glm::vec4(object.position, 1.0f);
			else if (state.maze == 0.0f && std::string_view(object.id).substr(0, kMazeWallPrefix.size()) == kMazeWallPrefix)
				state.maze = kMazeStrength;
		}
		return state;
	}
}
