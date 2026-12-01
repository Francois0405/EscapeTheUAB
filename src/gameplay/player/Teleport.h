#pragma once

// Optional teleport locomotion (VR comfort alternative). Pure logic: the physics queries are injected so the
// same code runs against the real Bullet world in the tests and in the Quest client, and so teleporting can
// never bypass collisions: the destination must be a valid player spawn (floor + free capsule) and the
// straight path from the current position must be unobstructed (walls, closed doors, furniture).

#include <glm/glm.hpp>

#include <cmath>
#include <functional>
#include <vector>

namespace gameplay::player
{
	struct TeleportConfig
	{
		float launchSpeed = 6.5f;     // m/s along the aim direction
		float gravity = 9.8f;         // m/s^2 (game space is Z up)
		float step = 0.04f;           // seconds between arc samples
		float maxTime = 1.6f;
		float maxRange = 6.0f;        // horizontal metres from the current feet position
		float chestHeight = 1.0f;     // height of the path-clearance ray
		float maxStep = 0.6f;         // maximum floor height difference
	};

	struct TeleportQueries
	{
		// Nearest solid hit along the segment a->b (walls, doors, floors, furniture; not the player).
		std::function<bool(const glm::vec3& a, const glm::vec3& b, glm::vec3& hit)> segmentHit;
		// Floor + free capsule check at a candidate feet position; returns the adjusted feet position.
		std::function<bool(const glm::vec3& candidateFeet, glm::vec3& adjustedFeet)> validateFeet;
	};

	struct TeleportResult
	{
		bool hasHit = false;   // the arc touched something
		bool valid = false;    // destination accepted
		glm::vec3 feet{0.0f};  // adjusted feet position when valid
		glm::vec3 hitPoint{0.0f};
		std::vector<glm::vec3> arc;  // sampled arc, truncated at the hit
	};

	inline std::vector<glm::vec3> BuildTeleportArc(const glm::vec3& origin, const glm::vec3& direction, const TeleportConfig& config)
	{
		std::vector<glm::vec3> points;
		const float length = glm::length(direction);
		if (!(length > 1.0e-5f) || !std::isfinite(length)) return points;
		const glm::vec3 velocity = direction / length * config.launchSpeed;
		for (float t = 0.0f; t <= config.maxTime + 1.0e-4f; t += config.step)
			points.push_back(origin + velocity * t + glm::vec3(0.0f, 0.0f, -0.5f * config.gravity * t * t));
		return points;
	}

	// Validates a landing point found by the arc (or chosen directly): range, floor, capsule, step height and
	// a clear straight path at chest height from the current position.
	inline bool ValidateTeleportTarget(const TeleportQueries& queries, const TeleportConfig& config,
		const glm::vec3& playerFeet, const glm::vec3& landing, glm::vec3& adjustedFeet)
	{
		if (!queries.validateFeet || !queries.segmentHit) return false;
		const glm::vec2 horizontal(landing.x - playerFeet.x, landing.y - playerFeet.y);
		if (glm::length(horizontal) > config.maxRange) return false;
		if (!queries.validateFeet(landing, adjustedFeet)) return false;
		if (std::abs(adjustedFeet.z - playerFeet.z) > config.maxStep) return false;
		// Three clearance rays (knee, chest, head) so low barriers and overhead obstructions block the jump too.
		for (const float height : {0.3f, config.chestHeight, 1.6f}) {
			const glm::vec3 from = playerFeet + glm::vec3(0.0f, 0.0f, height);
			const glm::vec3 to = adjustedFeet + glm::vec3(0.0f, 0.0f, height);
			glm::vec3 blocker;
			if (queries.segmentHit(from, to, blocker)) return false;   // wall, closed door or obstacle in the way
		}
		return true;
	}

	inline TeleportResult EvaluateTeleport(const TeleportQueries& queries, const TeleportConfig& config,
		const glm::vec3& playerFeet, const glm::vec3& origin, const glm::vec3& direction)
	{
		TeleportResult result;
		if (!queries.segmentHit) return result;
		const std::vector<glm::vec3> points = BuildTeleportArc(origin, direction, config);
		if (points.size() < 2) return result;
		result.arc.push_back(points.front());
		for (std::size_t i = 1; i < points.size(); ++i) {
			glm::vec3 hit;
			if (queries.segmentHit(points[i - 1], points[i], hit)) {
				result.arc.push_back(hit);
				result.hitPoint = hit;
				result.hasHit = true;
				break;
			}
			result.arc.push_back(points[i]);
		}
		if (!result.hasHit) return result;
		result.valid = ValidateTeleportTarget(queries, config, playerFeet, result.hitPoint, result.feet);
		return result;
	}
}
