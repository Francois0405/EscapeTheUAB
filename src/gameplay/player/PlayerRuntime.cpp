#include "src/gameplay/player/PlayerRuntime.h"
#include "src/gameplay/player/VrMovement.h"

#include "src/legacy_vgi/framework.h"
#include "src/legacy_vgi/constants.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace gameplay::player
{
	bool isFpsMode(const PlayerContext& context)
	{
		return context.cameraMode == context.fpsCameraMode && context.projectionMode == context.perspectiveProjectionMode;
	}

	void applyGamePreset(PlayerContext& context)
	{
		context.showApplicationWindow = true;
		context.projectionMenu = 3;
		context.cameraMenu = 1;
		context.objectMenu = 1;
		context.lightingMenu = 3;

		context.setPerspective();
		context.setNavigationCamera();
		context.setCubeObject();
		context.setPhongShader();
		context.shaderMenu = 2;
		context.lightingMenu = 3;
		context.worldSpaceLighting = true;
		context.skyboxEnabled = true;
		context.setSkybox();
		context.setPresetLight();
	}

	void look(PlayerContext& context, double deltaY)
	{
		const double dx = context.lookAt[0] - context.cameraOrigin.x;
		const double dy = context.lookAt[1] - context.cameraOrigin.y;
		const double horizontal = sqrt(dx * dx + dy * dy);
		if (horizontal == 0.0) return;

		double inclination = atan2(context.lookAt[2] - context.cameraOrigin.z, horizontal) - deltaY * 0.12 * PI / 180.0;
		const double limit = 85.0 * PI / 180.0;
		inclination = std::clamp(inclination, -limit, limit);
		const double length = sqrt(dx * dx + dy * dy + (context.lookAt[2] - context.cameraOrigin.z) * (context.lookAt[2] - context.cameraOrigin.z));
		const double factor = length * cos(inclination) / horizontal;
		context.lookAt[0] = context.cameraOrigin.x + dx * factor;
		context.lookAt[1] = context.cameraOrigin.y + dy * factor;
		context.lookAt[2] = context.cameraOrigin.z + length * sin(inclination);
	}

	void rotateYaw(PlayerContext& context, double radians)
	{
		if (!std::isfinite(radians)) return;
		const double dx = context.lookAt[0] - context.cameraOrigin.x;
		const double dy = context.lookAt[1] - context.cameraOrigin.y;
		const double c = std::cos(radians), s = std::sin(radians);
		context.lookAt[0] = context.cameraOrigin.x + dx * c - dy * s;
		context.lookAt[1] = context.cameraOrigin.y + dx * s + dy * c;
	}

	void fixCameraAtSpawn(PlayerContext& context, const SceneSpawn& spawn)
	{
		const float eyeHeight = context.physics.HasPlayerBody() ? context.physics.PlayerEyeHeight() : physics::PlayerDimensions::AlturaOjos;
		const glm::vec3 eyes = spawn.pies + glm::vec3(0.0f, 0.0f, eyeHeight);
		const glm::vec3 direction = glm::normalize(spawn.direccion);
		context.cameraOrigin.x = eyes.x; context.cameraOrigin.y = eyes.y; context.cameraOrigin.z = eyes.z;
		context.lookAt[0] = eyes.x + direction.x;
		context.lookAt[1] = eyes.y + direction.y;
		context.lookAt[2] = eyes.z + direction.z;
		context.cameraAngleZ = 0.0;
	}

	bool createPhysicsPlayer(PlayerContext& context)
	{
		if (!context.sceneHasValidGeometry || !context.scenePhysics || context.scenePhysics->BodyCount() == 0)
		{
			std::cerr << "No se puede iniciar: la escena no tiene geometria fisica valida." << std::endl;
			return false;
		}
		glm::vec3 feet, groundNormal;
		std::string error;
		if (!context.physics.ValidatePlayerSpawn(context.activeSpawn.pies, feet, groundNormal, error))
		{
			std::cerr << "Spawn invalido para la escena '" << context.activeSceneName << "': " << error << std::endl;
			return false;
		}
		context.activeSpawn.pies = feet;
		if (context.physics.HasPlayerBody())
		{
			if (!context.physics.UpdatePlayerCrouch(false, 1.0f))
			{
				std::cerr << "No se puede reiniciar el spawn: hay un obstaculo sobre la capsula." << std::endl;
				return false;
			}
			context.physics.TeleportPlayer(feet);
		}
		else if (!context.physics.CreatePlayerBody(feet))
		{
			std::cerr << "No se pudo crear la capsula Bullet del jugador." << std::endl;
			return false;
		}
		if (!context.physics.UpdatePlayerCrouch(true, 1.0f))
		{
			std::cerr << "No se pudo iniciar al jugador agachado." << std::endl;
			return false;
		}
		fixCameraAtSpawn(context, context.activeSpawn);
		std::cout << "Spawn validado: pies (" << feet.x << ", " << feet.y << ", " << feet.z
			<< "), ojos Z=" << feet.z + context.physics.PlayerEyeHeight() << ", normal suelo ("
			<< groundNormal.x << ", " << groundNormal.y << ", " << groundNormal.z << ")." << std::endl;
		return true;
	}

	void moveFpsPlayer(PlayerContext& context, GLFWwindow* window, double speed, double stickX, double stickY,
		const glm::vec2* stickForwardOverride)
	{
		const double dx = context.lookAt[0] - context.cameraOrigin.x;
		const double dy = context.lookAt[1] - context.cameraOrigin.y;
		const double length = sqrt(dx * dx + dy * dy);
		const double forwardX = length > 0.0 ? dx / length : 0.0;
		const double forwardY = length > 0.0 ? dy / length : 1.0;
		// Vector derecha en el plano XY coherente con W/S/A/D de tu función
		const double rightX = forwardY;
		const double rightY = -forwardX;

		double inputForward = 0.0;
		double inputRight = 0.0;

		if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) inputForward += 1.0;
		if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) inputForward -= 1.0;
		if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) inputRight += 1.0;
		if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) inputRight -= 1.0;

		const glm::vec2 stickForward = stickForwardOverride
			? *stickForwardOverride
			: glm::vec2(static_cast<float>(forwardX), static_cast<float>(forwardY));
		const glm::vec2 stickMovement = VrMovementVector(glm::vec2(static_cast<float>(stickX), static_cast<float>(stickY)), stickForward);
		const double moveX = forwardX * inputForward + rightX * inputRight + stickMovement.x;
		const double moveY = forwardY * inputForward + rightY * inputRight + stickMovement.y;

		const double distance = sqrt(moveX * moveX + moveY * moveY);
		if (distance == 0.0) return;

		// Normaliza solo si supera magnitud 1.0 para permitir caminar suave a medio stick
		const double scale = (distance > 1.0) ? (speed / distance) : speed;
		context.physics.SetPlayerVelocity(glm::vec3(moveX * scale, moveY * scale, 0.0));
	}

	void synchronizePlayerAndCamera(PlayerContext& context)
	{
		if (!context.physics.HasPlayerBody()) return;
		if (!isFpsMode(context))
		{
			context.physics.SetPlayerVelocity(glm::vec3(0.0f));
			return;
		}
		const glm::vec3 feet = context.physics.PlayerFeetPosition();
		const double eyeX = feet.x, eyeY = feet.y, eyeZ = feet.z + context.physics.PlayerEyeHeight();
		const double moveX = eyeX - context.cameraOrigin.x, moveY = eyeY - context.cameraOrigin.y, moveZ = eyeZ - context.cameraOrigin.z;
		context.cameraOrigin.x += moveX; context.cameraOrigin.y += moveY; context.cameraOrigin.z += moveZ;
		context.lookAt[0] += moveX; context.lookAt[1] += moveY; context.lookAt[2] += moveZ;
	}

	void updateMobile(PlayerContext& context, float deltaTime)
	{
		deltaTime = std::clamp(deltaTime, 0.0f, 0.05f);
		context.fpsElapsed += deltaTime;
		context.fpsDelta = deltaTime;

		const float mouseLimit = 0.12f;
		context.mouseSwayX = std::clamp(context.mouseSwayX + static_cast<float>(context.mouseDeltaX) * context.mouseSwayIntensity,
			-mouseLimit, mouseLimit);
		context.mouseSwayY = std::clamp(context.mouseSwayY + static_cast<float>(context.mouseDeltaY) * context.mouseSwayIntensity,
			-mouseLimit, mouseLimit);
		context.mouseDeltaX = context.mouseDeltaY = 0.0;
		const float mouseReturn = 1.0f - std::exp(-5.0f * deltaTime);
		context.mouseSwayX += (0.0f - context.mouseSwayX) * mouseReturn;
		context.mouseSwayY += (0.0f - context.mouseSwayY) * mouseReturn;
	}

	void updateVisualBob(PlayerContext& context, float deltaTime)
	{
		const glm::vec3 feet = context.physics.HasPlayerBody() ? context.physics.PlayerFeetPosition() : glm::vec3(0.0f);
		float distance = 0.0f;
		if (context.hasPreviousFeet)
			distance = glm::length(glm::vec2(feet.x - context.previousFeet.x, feet.y - context.previousFeet.y));
		context.previousFeet = feet;
		context.hasPreviousFeet = context.physics.HasPlayerBody();
		if (distance > 1.0f) distance = 0.0f;

		const float crouchFraction = context.physics.CrouchFraction();
		context.cameraBob.Update(deltaTime, distance, context.physics.IsPlayerGrounded(), context.fpsInputActive() && context.physics.HasPlayerBody(),
			context.movement.VelocityValue(), context.movement.parametros, crouchFraction);
		context.walkWeight = context.cameraBob.WeightValue() * context.cameraBob.AmplitudeFactor();
		context.walkPhase = context.cameraBob.CurrentPhase();
	}

	glm::dvec3 visualCameraDisplacement(const PlayerContext& context)
	{
		if (!isFpsMode(context) || !context.physics.HasPlayerBody()) return glm::dvec3(0.0);
		const fps::VisualOffset displacement = context.cameraBob.Offset();
		const double dx = context.lookAt[0] - context.cameraOrigin.x, dy = context.lookAt[1] - context.cameraOrigin.y;
		const double length = std::sqrt(dx * dx + dy * dy);
		glm::dvec3 result(0.0, 0.0, displacement.vertical);
		if (length > 1e-6) result += glm::dvec3(dy / length, -dx / length, 0.0) * static_cast<double>(displacement.lateral);
		return result;
	}
}
