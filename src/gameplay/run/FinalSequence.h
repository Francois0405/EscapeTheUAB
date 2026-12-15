#pragma once

// V7.5: secuencia breve entre la validacion de la victoria y el final de amanecer existente. Es una funcion pura del
// tiempo transcurrido desde la validacion (run::Clock::EndingTime), asi que no tiene estado propio: se ejecuta una vez,
// se reinicia con la partida, y un cliente que se une tarde (EndingTime ya completo) no la repite.
// El reloj de la partida ya esta parado en la validacion; nada de esto lo mueve.
#include <algorithm>
#include <array>
#include <cmath>

namespace game::run {
inline constexpr double kFinalSequenceSeconds = 4.6;
inline constexpr int kFinalRackCount = 8;

struct FinalFrame {
    bool active = false;
    float overload = 0.0f;            // 0..1 sobrecarga electrica verde de Hirity y los servidores
    float corruptionRetreat = 0.0f;   // 0..1 cuanto retrocede la corrupcion permanente (solo visual)
    std::array<float, kFinalRackCount> rackLevel{};   // 1 = encendido, 0 = apagado; se apagan de uno en uno
};

// Momentos (segundos desde la validacion) para disparar una sola vez los avisos puntuales.
inline constexpr double kFinalSplashAt = 0.05;
inline constexpr double kFinalShortCircuitAt = 0.30;
inline constexpr double kFinalHirityReactAt = 0.90;

inline float FinalSmooth(double a, double b, double x) {
    const float k = static_cast<float>(std::clamp((x - a) / (b - a), 0.0, 1.0));
    return k * k * (3.0f - 2.0f * k);
}

inline FinalFrame EvaluateFinalSequence(double t) {
    FinalFrame f;
    f.rackLevel.fill(1.0f);
    if (!std::isfinite(t) || t < 0.0 || t >= kFinalSequenceSeconds) return f;
    f.active = true;
    // Sube rapido, vibra suavemente (nunca un estroboscopio) y baja al final.
    const float rise = FinalSmooth(0.30, 1.10, t), fall = 1.0f - FinalSmooth(3.50, 4.50, t);
    const float wobble = 0.86f + 0.14f * static_cast<float>(std::sin(t * 9.0) * std::sin(t * 3.1 + 0.7));
    f.overload = std::clamp(rise * fall * wobble, 0.0f, 1.0f);
    f.corruptionRetreat = FinalSmooth(1.4, 4.2, t);
    for (int i = 0; i < kFinalRackCount; ++i) f.rackLevel[static_cast<std::size_t>(i)] =
        1.0f - FinalSmooth(1.3 + 0.32 * i, 1.8 + 0.32 * i, t);
    return f;
}

// Cada aviso puntual se dispara exactamente una vez al cruzar su instante.
inline bool CrossedFinalCue(double before, double now, double at) { return before < at && now >= at; }

struct FinalCues { bool splash = false, shortCircuit = false, hirityReact = false; };

// Convierte el tiempo de la secuencia (Clock::FinalSequenceTime, negativo = no activa) en avisos de un solo disparo.
class FinalCueTracker {
public:
    FinalCues Advance(double sequenceTime) {
        FinalCues cues;
        if (!(sequenceTime >= 0.0)) { last_ = -1.0; return cues; }   // sin secuencia: listo para la proxima partida
        cues.splash = CrossedFinalCue(last_, sequenceTime, kFinalSplashAt);
        cues.shortCircuit = CrossedFinalCue(last_, sequenceTime, kFinalShortCircuitAt);
        cues.hirityReact = CrossedFinalCue(last_, sequenceTime, kFinalHirityReactAt);
        last_ = sequenceTime;
        return cues;
    }
private:
    double last_ = -1.0;
};
}
