#pragma once
// Desktop drawing of the Quest door/board luminaires (see AccentSurfaces.h).
#include "src/rendering/AccentSurfaces.h"
#include <string>
#include <unordered_map>

struct SceneObject;

namespace rendering::accent
{
	class DesktopFixtures
	{
	public:
		// Rebuilds the geometry only when a door or the board moved (scene load, editor).
		// `board` may be null; boardLo/boardHi are its model-space bounds.
		void Update(const glb::AnimatedScene& doors, const glm::mat4* board, const glm::vec3& boardLo,
			const glm::vec3& boardHi, double seconds);
		// Local exit hint: extra intensity (0..1) for one door.
		void SetHighlight(const std::string& doorId, float boost) { highlightId_ = doorId; highlight_ = boost; }
		// Local wash on the frame/board about to be drawn with the scene shader. Always pair with Unbind.
		void BindDoor(unsigned int program, const std::string& doorId) const;
		void BindBoard(unsigned int program) const;
		static void Unbind(unsigned int program);
		void Draw(const glm::mat4& viewProjection, const glm::vec3& eye, float fogDensity) const;
		// Additive halo behind the UAB sign; `model` is the sign's object matrix, `level` its flicker.
		void DrawSignGlow(const glm::mat4& viewProjection, const glm::mat4& model, const glm::vec3& eye,
			float fogDensity, float level);
		// Additive broken glass of the specimen capsule; `model` is the capsule's object matrix.
		void DrawSpecimenGlass(const glm::mat4& viewProjection, const glm::mat4& model, const glm::vec3& eye,
			float fogDensity);
		void Release();

	private:
		struct Range { int first{}, count{}; vr::accent::Surface surface{}; };
		void Bind(unsigned int program, const vr::accent::Surface& surface, float strength) const;
		std::unordered_map<std::string, Range> doors_;
		Range board_{};
		std::string highlightId_;
		float highlight_{}, boardIntensity_{1.0f};
		std::size_t signature_{};
		unsigned int program_{}, vao_{}, vbo_{}, glowProgram_{}, glowVao_{}, glassProgram_{}, glassVao_{};
	};
}
