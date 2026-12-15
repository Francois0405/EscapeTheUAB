#pragma once

// V7.6: efectos visuales de la victoria (salpicadura, chispas del cortocircuito, arcos verdes de Hirity, reaccion
// corporal y colapso). Logica PURA: sin OpenGL, sin reloj propio ni estado de victoria. Todo sale de
// rendering::final_sequence::Current() (contrato: docs/integration/VICTORY_FX_CONTRACT.md) y es una funcion
// determinista de (sequenceId, elapsed): los dos ojos de Quest y todos los peers generan lo mismo.
//
// Salida: una lista de triangulos aditivos en ESPACIO DE JUEGO (Z arriba, metros). Cada vertice lleva un uv en
// [-1,1]; el fragment shader (VictoryFxGpu.h) usa 1-|uv| al cuadrado como caida suave, de modo que un quad sirve
// para particulas (radial) y para cintas de arco/chispa (a lo ancho). Un solo lote, un solo draw call.
//
// Presupuesto: <= kMaxVertices (3072 = 512 quads), sin luces dinamicas, sin sombras, sin efectos de pantalla.
// Sin destellos intensos: alfa maximo 0.9 en nucleos de ~3 mm, 0.3 en el resplandor de la salpicadura, y los arcos se
// reconfiguran a 12 Hz (nunca por fotograma). La camara no se toca.
#include "src/rendering/FinalSequenceVisuals.h"
#include "src/rendering/HirityOverload.h"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rendering::victory_fx {

struct Vertex { float pos[3]; float color[4]; float uv[2]; };
inline constexpr std::size_t kMaxVertices = 3072;

// Ejes de camara en espacio de juego (para orientar quads y cintas). Se obtiene de la matriz de vista de CADA ojo.
struct Camera {
    glm::vec3 eye{0.0f}, right{1.0f, 0.0f, 0.0f}, up{0.0f, 0.0f, 1.0f};
};
inline Camera CameraFromView(const glm::mat4& view) {
    const glm::mat4 inv = glm::inverse(view);
    Camera c;
    c.eye = glm::vec3(inv[3]);
    const glm::vec3 r(inv[0]), u(inv[1]);
    if (glm::length(r) > 1e-6f) c.right = glm::normalize(r);
    if (glm::length(u) > 1e-6f) c.up = glm::normalize(u);
    return c;
}

// ---- Constantes de diseno ------------------------------------------------------------------------------------
// Paleta del encargo (sRGB). Nucleo blanco-verdoso para las cintas finas.
inline const glm::vec3 kMain{hirity_overload::kMainSrgb[0], hirity_overload::kMainSrgb[1], hirity_overload::kMainSrgb[2]};
inline const glm::vec3 kBright{hirity_overload::kCoreSrgb[0], hirity_overload::kCoreSrgb[1], hirity_overload::kCoreSrgb[2]};
inline const glm::vec3 kHot{0.86f, 1.0f, 0.90f};
inline const glm::vec3 kWater{0.76f, 0.92f, 1.0f};

// Geometria aproximada del rack (rack.obj, escala 1.25; ver collider en la escena): el origen del objeto esta en el
// SUELO, ancho en X, fondo en Y y unos 2 m de alto. `impactPosition` es ese origen. Es una aproximacion visual: si el
// modelo del rack cambia, ajustar solo estas tres constantes.
inline constexpr float kRackHalfWidth = 0.28f;
inline constexpr float kRackHalfDepth = 0.55f;
inline constexpr float kRackHitHeight = 1.30f;   // altura del impacto del agua sobre el suelo
inline constexpr float kRackTop = 1.75f;

// Cronologia (s desde la validacion). Solo se LEE la de FinalSequence.h; estas son fases propias dentro de ella.
inline constexpr float kSplashAt = 0.05f;        // = game::run::kFinalSplashAt
inline constexpr float kSparkFrom = 0.30f;       // = kFinalShortCircuitAt
inline constexpr float kCollapseFrom = 3.50f;
inline constexpr float kCollapseTo = 4.60f;      // = kFinalSequenceSeconds
inline constexpr float kSparkRate = 14.0f;       // rafagas de chispas por segundo (discretas, no estroboscopicas)
inline constexpr float kArcRate = 12.0f;         // reconfiguraciones de arcos por segundo

namespace detail {
inline std::uint32_t Hash(std::uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
inline float Rand(std::uint32_t seed, std::uint32_t k) {   // [0,1)
    return static_cast<float>(Hash(seed * 0x9E3779B1u + k * 0x85EBCA6Bu + 0x68E31DA4u) >> 8) * (1.0f / 16777216.0f);
}
inline float Smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

inline void Push(std::vector<Vertex>& out, const glm::vec3& p, const glm::vec4& c, float u, float v) {
    if (out.size() >= kMaxVertices) return;
    out.push_back({{p.x, p.y, p.z}, {c.r, c.g, c.b, c.a}, {u, v}});
}
// Quad orientado a camara, `size` = semilado en metros.
inline void Billboard(std::vector<Vertex>& out, const Camera& cam, const glm::vec3& centre, float size, const glm::vec4& c) {
    if (c.a <= 0.002f || size <= 0.0f || out.size() + 6 > kMaxVertices) return;
    const glm::vec3 r = cam.right * size, u = cam.up * size;
    const glm::vec3 p0 = centre - r - u, p1 = centre + r - u, p2 = centre + r + u, p3 = centre - r + u;
    Push(out, p0, c, -1, -1); Push(out, p1, c, 1, -1); Push(out, p2, c, 1, 1);
    Push(out, p0, c, -1, -1); Push(out, p2, c, 1, 1); Push(out, p3, c, -1, 1);
}
// Cinta de `a` a `b` orientada a camara. wa/wb = semiancho en cada extremo (metros). uv.y recorre el ancho.
inline void Ribbon(std::vector<Vertex>& out, const Camera& cam, const glm::vec3& a, const glm::vec3& b,
                   float wa, float wb, const glm::vec4& c) {
    if (c.a <= 0.002f || out.size() + 6 > kMaxVertices) return;
    const glm::vec3 d = b - a;
    if (glm::dot(d, d) < 1e-10f) return;
    glm::vec3 side = glm::cross(d, (a + b) * 0.5f - cam.eye);
    const float sl = glm::length(side);
    if (sl < 1e-8f) return;
    side /= sl;
    const glm::vec3 p0 = a - side * wa, p1 = a + side * wa, p2 = b + side * wb, p3 = b - side * wb;
    Push(out, p0, c, 0, -1); Push(out, p1, c, 0, 1); Push(out, p2, c, 0, 1);
    Push(out, p0, c, 0, -1); Push(out, p2, c, 0, 1); Push(out, p3, c, 0, -1);
}
// Arco electrico: polilinea irregular de 7 tramos con resplandor verde ancho y nucleo blanco-verdoso fino.
// `alpha` es la intensidad del nucleo (<= 0.9); el resplandor lleva 0.35 de ella.
inline void Arc(std::vector<Vertex>& out, const Camera& cam, const glm::vec3& a, const glm::vec3& b,
                std::uint32_t seed, float jag, float glowWidth, float coreWidth, float alpha) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f || alpha <= 0.002f) return;
    const glm::vec3 dir = d / len;
    const glm::vec3 helper = std::fabs(dir.z) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    const glm::vec3 s1 = glm::normalize(glm::cross(dir, helper)), s2 = glm::cross(dir, s1);
    constexpr int N = 7;
    glm::vec3 pts[N + 1];
    for (int i = 0; i <= N; ++i) {
        const float u = static_cast<float>(i) / N, bell = std::sin(glm::pi<float>() * u);
        const glm::vec3 off = (s1 * (Rand(seed, static_cast<std::uint32_t>(i) * 2) - 0.5f) +
                               s2 * (Rand(seed, static_cast<std::uint32_t>(i) * 2 + 1) - 0.5f)) * (2.0f * jag * bell);
        pts[i] = a + d * u + off;
    }
    for (int i = 0; i < N; ++i) {
        const float ua = static_cast<float>(i) / N, ub = static_cast<float>(i + 1) / N;
        const float ta = 0.35f + 0.65f * std::sin(glm::pi<float>() * ua), tb = 0.35f + 0.65f * std::sin(glm::pi<float>() * ub);
        Ribbon(out, cam, pts[i], pts[i + 1], glowWidth * ta, glowWidth * tb, glm::vec4(kMain, alpha * 0.35f));
        Ribbon(out, cam, pts[i], pts[i + 1], coreWidth * ta, coreWidth * tb, glm::vec4(kHot, alpha));
    }
}
// Punto sobre una carcasa cubica de semilado 1.10 alrededor del modelo de Hirity (su OBJ ocupa [-1,1]^3).
inline glm::vec3 ShellPoint(std::uint32_t seed, std::uint32_t k) {
    const int axis = std::min(2, static_cast<int>(Rand(seed, k) * 3.0f));
    const float sign = Rand(seed, k + 1) < 0.5f ? -1.0f : 1.0f;
    glm::vec3 p(Rand(seed, k + 2) * 2.0f - 1.0f, Rand(seed, k + 3) * 2.0f - 1.0f, Rand(seed, k + 4) * 2.0f - 1.0f);
    p[axis] = sign;
    return p * 1.10f;
}
}   // namespace detail

// ---- Hirity: reaccion corporal y colapso ----------------------------------------------------------------------
// 0 = en pie, 1 = colapsado. Durante la secuencia sigue el reloj de la secuencia (3.5..4.6 s). Al terminar, mientras
// la partida siga en victoria, Apply() publica shutdownPhase = corruptionRetreat = 1 y Hirity se QUEDA colapsado durante
// el amanecer (sin saltar de vuelta a su pose); al reiniciar la partida vuelve a 0 solo.
inline float CollapseAmount(const final_sequence::Presentation& p) {
    if (p.active) return detail::Smooth((static_cast<float>(p.elapsed) - kCollapseFrom) / (kCollapseTo - kCollapseFrom));
    return (p.shutdownPhase >= 0.999f && p.corruptionRetreat >= 0.999f) ? 1.0f : 0.0f;
}

// Transformacion LOCAL de Hirity (post-multiplicar: modelo * pose). Unidades locales: su OBJ mide ~2 de lado y la
// escena lo escala 0.2, de modo que 1.0 local = 0.2 m. Sin cambiar el modelo, la cara ni sus animaciones:
//  - sacudida por sobrecarga (<= ~2.6 grados y ~0.7 cm, proporcional a `overload`);
//  - respingo de susto en 0.9..1.5 s (inclinacion hacia atras y +6 % de volumen);
//  - colapso 3.5..4.6 s: se hunde 0.4 m, se inclina y gira, acelerando (c^2) como una caida.
inline glm::mat4 HirityPose(const final_sequence::Presentation& p) {
    float yaw = 0.0f, tx = 0.0f, ty = 0.0f, tilt = 0.0f, scale = 1.0f;
    if (p.active) {
        const float t = static_cast<float>(p.elapsed), ov = p.overload;
        yaw = 0.045f * ov * std::sin(t * 21.0f) * std::sin(t * 6.3f + 0.9f);
        tx = 0.035f * ov * std::sin(t * 17.0f + 1.3f) * std::sin(t * 4.1f);
        ty = 0.035f * ov * std::sin(t * 19.5f) * std::sin(t * 5.2f + 2.0f);
        const float u = std::clamp((t - 0.9f) / 0.6f, 0.0f, 1.0f), flinch = std::pow(std::sin(glm::pi<float>() * u), 2.0f);
        tilt = -0.14f * flinch;
        scale = 1.0f + 0.06f * flinch;
    }
    const float c = CollapseAmount(p), fall = c * c;
    const float sink = 2.0f * fall;
    tilt += 0.28f * fall;
    yaw += 0.10f * c;
    if (std::fabs(yaw) < 1e-5f && std::fabs(tx) < 1e-5f && std::fabs(ty) < 1e-5f && std::fabs(tilt) < 1e-5f &&
        sink < 1e-5f && std::fabs(scale - 1.0f) < 1e-5f) return glm::mat4(1.0f);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(tx, ty, -sink));
    m = glm::rotate(m, yaw, glm::vec3(0, 0, 1));
    m = glm::rotate(m, tilt, glm::vec3(1, 0, 0));
    return glm::scale(m, glm::vec3(scale));
}

// Multiplicador de color de Hirity por perdida de energia: hasta -50 % de brillo cuando esta colapsado (conserva su
// aspecto original). Se combina con hirity_overload::Tint (que vuelve a 1 al terminar la sobrecarga).
inline glm::vec3 HirityEnergyTint(const final_sequence::Presentation& p) {
    return glm::vec3(1.0f - 0.5f * CollapseAmount(p));
}

// ---- Construccion del lote --------------------------------------------------------------------------------------
inline void BuildRackEffects(const final_sequence::Presentation& p, const Camera& cam, std::vector<Vertex>& out) {
    using namespace detail;
    if (p.impactRack < 0) return;   // la escena no tiene racks
    const float t = static_cast<float>(p.elapsed);
    const glm::vec3 base = p.impactPosition;                         // origen del rack, en el suelo
    const float sy = cam.eye.y >= base.y ? 1.0f : -1.0f;            // cara que mira al jugador
    const glm::vec3 n(0.0f, sy, 0.0f);
    const glm::vec3 hit(base.x, base.y + sy * kRackHalfDepth, base.z + kRackHitHeight);
    const std::uint32_t seed = p.sequenceId * 7919u + 17u;

    // 1) Salpicadura (0.05 s): destello humedo breve, gotas balisticas y regueros que resbalan por el frontal.
    const float tau = t - kSplashAt;
    if (tau >= 0.0f && tau < 1.6f) {
        if (tau < 0.30f) {
            const float k = 1.0f - tau / 0.30f;
            Billboard(out, cam, hit + n * 0.03f, 0.10f + 0.28f * Smooth(tau / 0.30f), glm::vec4(kWater, 0.30f * k * k));
        }
        for (std::uint32_t i = 0; i < 28; ++i) {
            const float life = 0.50f + 0.35f * Rand(seed, i * 8 + 0);
            const float tt = tau - 0.04f * Rand(seed, i * 8 + 1);
            if (tt <= 0.0f || tt >= life) continue;
            const glm::vec3 v = n * (0.7f + 1.7f * Rand(seed, i * 8 + 2)) +
                glm::vec3(1, 0, 0) * ((Rand(seed, i * 8 + 3) - 0.5f) * 2.6f) +
                glm::vec3(0, 0, 1) * ((Rand(seed, i * 8 + 4) - 0.3f) * 2.0f);
            glm::vec3 pos = hit + v * tt + glm::vec3(0, 0, -4.9f * tt * tt);
            pos.z = std::max(pos.z, base.z + 0.01f);
            Billboard(out, cam, pos, 0.010f + 0.014f * Rand(seed, i * 8 + 5),
                      glm::vec4(kWater, 0.85f * std::sqrt(1.0f - tt / life)));
        }
        for (std::uint32_t i = 0; i < 6; ++i) {   // regueros: gotas lentas que bajan por la cara del rack
            const float life = 1.0f + 0.5f * Rand(seed, 300 + i * 4);
            const float tt = tau - 0.08f - 0.10f * Rand(seed, 301 + i * 4);
            if (tt <= 0.0f || tt >= life) continue;
            const float x = base.x + (Rand(seed, 302 + i * 4) - 0.5f) * 2.0f * kRackHalfWidth * 0.8f;
            const float z = std::max(hit.z + 0.10f - (0.25f + 0.35f * Rand(seed, 303 + i * 4)) * tt - 0.4f * tt * tt, base.z + 0.05f);
            Billboard(out, cam, glm::vec3(x, hit.y + sy * 0.012f, z), 0.011f, glm::vec4(kWater, 0.45f * (1.0f - tt / life)));
        }
    }

    // 2) Cortocircuito localizado: rafagas discretas de chispas balisticas desde el frontal del rack impactado, mas un
    //    arco corto sobre el panel. Activo desde 0.30 s hasta que ese rack se apaga (1.30 + 0.32*i + 0.5 s) y se disipa.
    const float offEnd = kSparkFrom + 1.0f + 0.32f * static_cast<float>(p.impactRack) + 0.5f;
    const auto envelope = [&](float s) { return Smooth((s - kSparkFrom) / 0.15f) * (1.0f - Smooth((s - offEnd) / 0.9f)); };
    if (envelope(t) > 0.01f) {
        const int kNow = static_cast<int>(std::floor(t * kSparkRate));
        const int kFirst = std::max(static_cast<int>(std::ceil(kSparkFrom * kSparkRate)), static_cast<int>(std::floor((t - 0.5f) * kSparkRate)));
        for (int k = kFirst; k <= kNow; ++k) {
            const float birth = static_cast<float>(k) / kSparkRate, age = t - birth;
            const std::uint32_t s = seed * 131u + static_cast<std::uint32_t>(k) * 977u;
            if (Rand(s, 0) > 0.15f + 0.80f * envelope(birth)) continue;
            const glm::vec3 origin(base.x + (Rand(s, 1) - 0.5f) * 2.0f * kRackHalfWidth * 0.9f,
                                   base.y + sy * (kRackHalfDepth + 0.01f),
                                   base.z + 0.35f + (kRackTop - 0.35f) * Rand(s, 2));
            if (age < 0.09f) Billboard(out, cam, origin, 0.06f, glm::vec4(kBright, 0.5f * (1.0f - age / 0.09f)));
            for (std::uint32_t j = 0; j < 5; ++j) {
                const float life = 0.28f + 0.22f * Rand(s, 10 + j * 5);
                if (age >= life) continue;
                const glm::vec3 dir = glm::normalize(n * (0.6f + 0.8f * Rand(s, 11 + j * 5)) +
                    glm::vec3(1, 0, 0) * ((Rand(s, 12 + j * 5) - 0.5f) * 1.6f) +
                    glm::vec3(0, 0, 1) * ((Rand(s, 13 + j * 5) - 0.3f) * 1.6f));
                const float speed = 1.4f + 2.4f * Rand(s, 14 + j * 5);
                const glm::vec3 v = dir * speed;
                glm::vec3 pos = origin + v * age + glm::vec3(0, 0, -4.9f * age * age);
                pos.z = std::max(pos.z, base.z + 0.01f);
                const glm::vec3 now = v + glm::vec3(0, 0, -9.8f * age);
                const float nl = glm::length(now);
                if (nl < 1e-4f) continue;
                const glm::vec3 tail = pos - now / nl * (0.025f * speed);
                Ribbon(out, cam, tail, pos, 0.0015f, 0.004f, glm::vec4(kBright, 0.9f * (1.0f - age / life)));
            }
        }
        // Arco corto sobre el panel (se reconfigura a kArcRate).
        const int step = static_cast<int>(std::floor(t * kArcRate));
        const std::uint32_t s = seed * 53u + static_cast<std::uint32_t>(step) * 7919u;
        if (Rand(s, 0) < 0.35f + 0.5f * envelope(t)) {
            const float z0 = base.z + 0.4f + 1.1f * Rand(s, 1);
            const glm::vec3 a(base.x - kRackHalfWidth * 0.8f, base.y + sy * (kRackHalfDepth + 0.015f), z0);
            const glm::vec3 b(base.x + kRackHalfWidth * 0.8f, base.y + sy * (kRackHalfDepth + 0.015f), z0 + (Rand(s, 2) - 0.5f) * 0.5f);
            Arc(out, cam, a, b, s, 0.05f, 0.012f, 0.0035f, 0.85f * envelope(t));
        }
    }
}

inline void BuildHirityArcs(const final_sequence::Presentation& p, const Camera& cam, std::vector<Vertex>& out) {
    using namespace detail;
    if (!p.hirityWorldValid || p.overload < 0.02f) return;
    const float t = static_cast<float>(p.elapsed), ov = std::clamp(p.overload, 0.0f, 1.0f);
    // hirityWorld ya es la matriz con la que se ha dibujado (incluida la pose): los arcos siguen su cuerpo.
    const glm::mat4& M = p.hirityWorld;
    const auto world = [&](const glm::vec3& local) { return glm::vec3(M * glm::vec4(local, 1.0f)); };
    const int step = static_cast<int>(std::floor(t * kArcRate));
    const int arcs = 1 + static_cast<int>(std::floor(ov * 5.0f));   // 1..6 segun la sobrecarga
    for (int a = 0; a < arcs; ++a) {
        const std::uint32_t s = Hash(p.sequenceId * 31u + static_cast<std::uint32_t>(step) * 7919u + static_cast<std::uint32_t>(a) * 104729u);
        if (Rand(s, 0) > 0.30f + 0.65f * ov) continue;
        const glm::vec3 p0 = ShellPoint(s, 1);
        glm::vec3 p1 = ShellPoint(s, 8);
        if (Rand(s, 20) > 0.6f || glm::length(p1 - p0) > 2.6f) p1 = p0 * (1.5f + 0.8f * Rand(s, 21));   // salta al aire
        const glm::vec3 wa = world(p0), wb = world(p1);
        Arc(out, cam, wa, wb, s, 0.03f, 0.010f, 0.0030f, 0.9f * ov);
        Billboard(out, cam, wa, 0.025f, glm::vec4(kMain, 0.5f * ov));
    }
}

// Reconstruye el lote del fotograma. Vacio si no hay secuencia en curso. `out` conserva su capacidad entre llamadas.
inline void Build(const final_sequence::Presentation& p, const Camera& cam, std::vector<Vertex>& out) {
    out.clear();
    if (!p.active || !std::isfinite(p.elapsed)) return;
    out.reserve(kMaxVertices);
    BuildRackEffects(p, cam, out);
    BuildHirityArcs(p, cam, out);
}

}   // namespace rendering::victory_fx
