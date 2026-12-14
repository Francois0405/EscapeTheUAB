#pragma once
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace rendering::night {
inline constexpr int kScaryFace = 4;
inline constexpr float kStageAt = 0.75f;
inline float Ease(float a, float b, float t) {
    const float v = std::clamp((t-a)/(b-a), 0.0f, 1.0f);
    return v*v*(3.0f-2.0f*v);
}
// Black fade shared by the desktop overlay and the headset: blink into the apparition, cut to FIN.
inline float DefeatFade(float t) {
    return t < 0.75f ? Ease(0.0f, 0.70f, t) : t < 1.35f ? 1.0f - Ease(0.75f, 1.35f, t) : Ease(4.95f, 5.75f, t);
}
// Model local +Y faces forward, +Z is up. Set it in camera space, facing the viewer.
// Normalize using its actual bounds; different OBJ units do not change the shot.
// «No mires detrás de ti»: lunges out of the dark in the first quarter of a second, then twitches. Camera space.
inline glm::mat4 ScareMatrix(const glm::mat4& view, const glm::vec3& lo, const glm::vec3& hi, float time,
        float closest = 0.9f) {
    const float lunge = Ease(0.0f, 0.24f, time);
    const float height = std::max({hi.x-lo.x, hi.y-lo.y, hi.z-lo.z, 1e-4f});
    const float twitch = time < 0.24f ? 0.0f : std::sin(time*47.0f)*std::sin(time*11.0f);
    const glm::mat4 rotateToViewer = glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0,1,0))
        * glm::rotate(glm::mat4(1.0f), -1.57079633f, glm::vec3(1,0,0));
    const glm::mat4 pose = glm::translate(glm::mat4(1.0f), glm::vec3(0.025f*twitch, -0.07f, -(closest + 1.18f*(1.0f - lunge))))
        * glm::rotate(glm::mat4(1.0f), 0.14f*twitch, glm::vec3(0,0,1))
        * rotateToViewer * glm::scale(glm::mat4(1.0f), glm::vec3(0.86f/height))
        * glm::translate(glm::mat4(1.0f), -(lo+hi)*0.5f);
    return glm::inverse(view)*pose;
}

inline glm::mat4 ApparitionMatrix(const glm::mat4& view, const glm::vec3& lo,
    const glm::vec3& hi, float time) {
    const float focus = Ease(kStageAt, 1.4f, time);
    const float approach = Ease(1.05f, 4.85f, time);
    const float height = std::max({hi.x-lo.x, hi.y-lo.y, hi.z-lo.z, 1e-4f});
    const float distance = 2.85f - 1.80f*approach;
    const float lateral = 0.60f*(1.0f-focus);
    const float vertical = 0.06f*std::sin((time-kStageAt)*2.1f) - 0.10f*(1.0f-focus);
    // Focus/reframe the shot, then let the face turn directly to the eye.
    const glm::mat4 rotateToViewer = glm::rotate(glm::mat4(1.0f), 3.14159265f, glm::vec3(0,1,0))
        * glm::rotate(glm::mat4(1.0f), -1.57079633f, glm::vec3(1,0,0));
    const glm::mat4 pose = glm::translate(glm::mat4(1.0f), glm::vec3(lateral,vertical,-distance))
        * glm::rotate(glm::mat4(1.0f), 0.22f*(1.0f-focus), glm::vec3(0,1,0))
        * rotateToViewer * glm::scale(glm::mat4(1.0f), glm::vec3(0.92f/height))
        * glm::translate(glm::mat4(1.0f), -(lo+hi)*0.5f);
    return glm::inverse(view)*pose;
}
}
