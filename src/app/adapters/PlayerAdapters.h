#pragma once

#include "src/app/AppIncludes.h"

gameplay::player::PlayerContext& playerBindings();
void placeCameraAtSpawn(const SceneSpawn& spawn);
void applyStartupPreset();
void pitchFpsPlayer(double deltaY);
void turnFpsPlayer(double radians);
// Solo pruebas con script: coloca al jugador y su mirada (direccion horizontal + inclinacion en grados).
// Solo pruebas con script: salta la animacion y recoge el movil para tener control del jugador.
void debugFinishIntro();
void debugPlacePlayer(const glm::vec3& feet, float yawDegrees, float pitchDegrees);
bool movementKeyPressed(GLFWwindow* window);
glm::vec3 feetPositionFromCamera();
void gazeOriginAndDirection(glm::vec3& origen, glm::vec3& direccion);
bool spawnPhysicsPlayer();
void moveFirstPersonPlayer(GLFWwindow* window, double velocidadJugador, double stickX, double stickY,
	const glm::vec2* stickForward = nullptr);
void syncPlayerWithCamera();
void updatePhoneMotion(GLFWwindow* window, float deltaTime);
void updateCameraBobbing(float delta);
glm::dvec3 cameraVisualOffset();
glm::dvec3 cameraSanityLookOffset();

// Classroom opening: local desktop prototype, isolated from network/OpenXR.
void beginDesktopIntro(bool allowSessionIntro = true);
void resetDesktopIntro();
void updateDesktopIntro(float delta, bool running);
bool desktopIntroActive();
bool desktopIntroCameraControlled();
bool desktopIntroPhoneOnDesk();
glm::mat4 desktopIntroPhoneWorldMatrix();
void skipDesktopIntroCinematic();
void interactDesktopIntro();
const char* desktopIntroPrompt();
// Phone-collected notice (device-specific flashlight key); null once its few seconds are over.
const char* desktopIntroNotice();
bool desktopFlashlightNoticePending();   // flashlight notification waiting for the player to act
float desktopFlashlightNoticeAlpha();    // 0 = the phone's usual screen
float desktopFlashlightNoticeLift();     // 0..1, how far the phone is raised to be read
void setDesktopPhoneScreenTexture(unsigned int texture);
unsigned int desktopPhoneScreenTexture();
bool desktopIntroPhoneCollected();
