#pragma once

// V7.5: aplica a los estados globales de render (LEDs de los racks, sobrecarga verde de Hirity y retroceso de la
// corrupcion) lo que dice la secuencia final. Solo color/emision local: ni camara, ni luces dinamicas, ni post-proceso.
#include "src/gameplay/run/FinalSequence.h"
#include "src/rendering/HirityOverload.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/rendering/ServerActivity.h"

namespace rendering::final_sequence {
// `sequenceTime`: Clock::FinalSequenceTime() (<0 = no hay secuencia). `escaped`: la partida acabo en victoria.
// `runElapsed`: Clock::Elapsed() (parado desde la validacion).
inline void Apply(double sequenceTime, bool escaped, double runElapsed) {
    static bool corruptionOwned = false;
    if (sequenceTime >= 0.0) {
        const auto f = game::run::EvaluateFinalSequence(sequenceTime);
        server_activity::SetShutdown(f.rackLevel);
        hirity_overload::SetLevel(f.overload);
        infection::PreviewOverride() = runElapsed * (1.0 - f.corruptionRetreat);
        corruptionOwned = true;
        return;
    }
    hirity_overload::SetLevel(0.0f);
    if (escaped) {   // tras la secuencia el servidor queda apagado y sin corrupcion
        std::array<float, server_activity::RackCount> off{};
        server_activity::SetShutdown(off);
        infection::PreviewOverride() = 0.0;
        corruptionOwned = true;
        return;
    }
    std::array<float, server_activity::RackCount> on{};
    on.fill(1.0f);
    server_activity::SetShutdown(on);
    if (corruptionOwned) { infection::PreviewOverride() = -1.0; corruptionOwned = false; }
}
}
