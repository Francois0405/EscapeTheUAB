#pragma once

// V7.5: sobrecarga electrica VERDE de Hirity en la secuencia final. Solo color: no toca su modelo, su cara ni sus
// animaciones, no anade luces dinamicas ni efectos de pantalla. La paleta del encargo es #34CE68 (principal) y
// #9BFFB0 (nucleo de los arcos). Logica pura compartida por escritorio (GL) y Quest (GLES).
//
// El color base de Hirity (Hiriti.mtl, Kd 0.44/0.62/0.80) y su tinte de corrupcion verde->lila no se modifican: la
// sobrecarga es un multiplicador temporal por encima de ellos (runtimeTint), que vuelve a 1 al terminar.
#include "src/rendering/InfectionTimeline.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rendering::hirity_overload {
inline constexpr float kMainSrgb[3] = { 0x34 / 255.0f, 0xCE / 255.0f, 0x68 / 255.0f };   // #34CE68
inline constexpr float kCoreSrgb[3] = { 0x9B / 255.0f, 0xFF / 255.0f, 0xB0 / 255.0f };   // #9BFFB0

// Nivel publicado una vez por fotograma por la aplicacion (hilo de render). 0 = apagado.
inline float& Level() { static float v = 0.0f; return v; }
inline void SetLevel(float v) { Level() = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }

// Destellos discretos (chispas): pasos de 1/14 s con un hash, nunca un estroboscopio (maximo +22 % de brillo).
inline float Spark(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0) return 0.0f;
    std::uint32_t h = static_cast<std::uint32_t>(std::floor(seconds * 14.0)) * 2654435761u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return (h & 7u) == 0u ? 1.0f : 0.0f;
}

// Multiplicador del tinte de Hirity. Con nivel 0 es exactamente (1,1,1).
inline glm::vec3 Tint(float level, double seconds) {
    level = std::clamp(level, 0.0f, 1.0f);
    if (level <= 0.0f) return glm::vec3(1.0f);
    // Intensidad suave y variable (dos senos lentos) mas la chispa discreta.
    const float slow = 0.90f + 0.10f * static_cast<float>(std::sin(seconds * 5.3) * std::sin(seconds * 1.9));
    const float k = std::clamp(level * slow * (1.0f + 0.22f * Spark(seconds)), 0.0f, 1.0f);
    const auto main = infection::ToLinear(kMainSrgb), core = infection::ToLinear(kCoreSrgb);
    // Objetivo aproximado: verde #34CE68 sobre el Kd azulado, con el nucleo #9BFFB0 en las crestas de la chispa.
    const glm::vec3 target = glm::vec3(main[0] * 5.0f, main[1] * 3.4f, main[2] * 4.0f) +
        Spark(seconds) * glm::vec3(core[0], core[1], core[2]) * 0.6f;
    return glm::mix(glm::vec3(1.0f), target, k);
}
}
