#pragma once

// Deterministic world-space dust. No simulation state, allocations or GPU dependency.
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace rendering
{
    constexpr int kMaxDustParticles = 256;
    struct DustEmitter {
        glm::vec3 position, direction, tint;
        glm::vec3 axisU, axisV;
        glm::vec2 halfSize;
        int id;
    };
    struct DustParticle { float v[8]; };
    struct DustBatch {
        std::array<DustParticle, kMaxDustParticles> particles{};
        int count = 0;
    };
    inline float DustFraction(float f) { return f - std::floor(f); }
    inline float DustSmooth(float f) {
        f = std::clamp(f, 0.0f, 1.0f);
        return f*f*(3.0f-2.0f*f);
    }

    template<std::size_t N>
    DustBatch BuildAmbientDust(const std::array<DustEmitter, N>& lights, std::size_t count,
        const glm::vec3& eye, int budget, float seconds)
    {
        DustBatch batch;
        if (!std::isfinite(seconds)) return batch;
        budget = std::clamp(budget, 0, kMaxDustParticles);
        count = std::min(N, count);
        std::array<std::size_t, N> order{};
        for (std::size_t i = 0; i < count; ++i) order[i] = i;
        std::sort(order.begin(), order.begin() + count, [&](std::size_t a, std::size_t b) {
            return glm::length(lights[a].position-eye) < glm::length(lights[b].position-eye);
        });
        // Round-robin across nearby lights so the first lamp cannot consume the budget.
        for (int i = 0; i < 20 && batch.count < budget; ++i)
            for (std::size_t j = 0; j < count && batch.count < budget; ++j) {
                const auto& l = lights[order[j]];
                const float distance = glm::length(l.position-eye);
                if (distance > 10.0f || glm::length(l.direction) < 0.01f) continue;
                const float fade = 1.0f - DustSmooth((distance-6.0f)/4.0f);
                const float seed = static_cast<float>(l.id * 23 + i * 19);
                const float phase = DustFraction(seed * 0.61803399f + seconds*(0.050f+0.006f*(i%5)));
                const float life = DustSmooth(phase*7.0f) * DustSmooth((1.0f-phase)*7.0f);
                const float fall = 0.16f + phase * 1.65f;
                const float theta = seed*2.399963f + seconds*0.22f;
                const float spread = 0.12f + fall*0.16f;
                const glm::vec3 centre = l.position + glm::normalize(l.direction)*fall;
                const glm::vec3 pos = centre +
                    l.axisU*(std::cos(theta)*spread + (DustFraction(seed*.137f)*2-1)*std::min(l.halfSize.x,0.65f)) +
                    l.axisV*(std::sin(theta)*spread + (DustFraction(seed*.173f)*2-1)*std::min(l.halfSize.y,0.40f));
                const glm::vec3 color = glm::mix(glm::vec3(0.86f,0.84f,0.77f), glm::clamp(l.tint,0.0f,1.0f), 0.35f);
                auto& p = batch.particles[static_cast<std::size_t>(batch.count++)].v;
                p[0]=pos.x; p[1]=pos.y; p[2]=pos.z;
                p[3]=color.r; p[4]=color.g; p[5]=color.b;
                p[6]=(0.25f+0.16f*DustFraction(seed*.17f))*life*fade;
                p[7]=1.7f+1.15f*DustFraction(seed*.31f);
            }
        return batch;
    }
}
