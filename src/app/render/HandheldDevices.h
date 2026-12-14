#pragma once

#include "src/app/AppIncludes.h"

glm::mat4 currentPhoneLocalMatrix();
// Where the phone is drawn while it is raised to read a notification. The flashlight keeps the matrix above.
glm::mat4 raisedPhoneLocalMatrix(float lift);
void updatePhoneFlashlight(const glm::mat4& matrizMovilMundo);
void uploadPhoneFlashlight();
bool leftControllerWorldMatrix(glm::mat4& matrizMundo);
void drawVrControllerRay();
