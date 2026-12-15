#pragma once

// V7.5: aplica a los estados globales de render (LEDs de los racks, sobrecarga verde de Hirity y retroceso de la
// corrupcion) lo que dice la secuencia final. Solo color/emision local: ni camara, ni luces dinamicas, ni post-proceso.
#include "src/gameplay/run/FinalSequence.h"
#include "src/rendering/HirityOverload.h"
#include "src/rendering/InfectionTimeline.h"
#include "src/rendering/ServerActivity.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>

#include <string_view>
#include <vector>

namespace rendering::final_sequence {
// ---- Interfaz de presentacion (V7.5, solo lectura para efectos visuales) -------------------------------------------
// Instantanea por fotograma de la secuencia final autoritativa. No tiene reloj ni estado de victoria propios: todo sale de
// game::run::Clock (FinalSequenceTime/FinalSequenceSerial) y de EvaluateFinalSequence. Hilo de render, mismo para GL y GLES.
// Coordenadas: espacio de juego (Z arriba, metros), el mismo de SceneObject.position y de las matrices de objeto.
struct Presentation {
    bool active = false;
    unsigned sequenceId = 0;          // identidad de la ejecucion (Clock::FinalSequenceSerial); 0 = nunca hubo victoria
    double elapsed = 0.0;             // s desde la validacion (0..duration) mientras active
    double duration = game::run::kFinalSequenceSeconds;
    float overload = 0.0f;            // 0..1 intensidad de sobrecarga
    float shutdownPhase = 0.0f;       // 0..1 fraccion de racks ya apagados (media de 1 - rackLevel)
    float corruptionRetreat = 0.0f;   // 0..1
    std::array<float, game::run::kFinalRackCount> rackLevel{};   // 1 = encendido, 0 = apagado (orden de RackIds)
    // Servidor afectado. NO es autoritativo: la validacion no replica que rack se apunto; se usa el primero de RackIds
    // como destino determinista y simetrico entre peers hasta que se decida replicar el impacto (ver el contrato).
    int impactRack = -1;              // indice en server_activity::RackIds, -1 si la escena no tiene racks
    glm::vec3 impactPosition{0.0f};   // posicion del objeto rack (centro), espacio de juego
    bool impactAuthoritative = false;
    // Hirity: matriz de objeto en espacio de juego del ultimo fotograma dibujado (valida si hirityWorldValid).
    glm::mat4 hirityWorld{1.0f};
    bool hirityWorldValid = false;
};
inline Presentation& MutablePresentation() { static Presentation p; return p; }
inline const Presentation& Current() { return MutablePresentation(); }
inline void SetHirityWorld(const glm::mat4& m) { Presentation& p = MutablePresentation(); p.hirityWorld = m; p.hirityWorldValid = true; }
// Localiza el rack de destino en la escena (primero de RackIds presente). Llamar tras cargar/reiniciar la escena.
inline void SetImpactFromScene(const std::vector<SceneObject>& objects) {
    Presentation& p = MutablePresentation();
    p.impactRack = -1; p.impactPosition = glm::vec3(0.0f);
    for (int i = 0; i < server_activity::RackCount && p.impactRack < 0; ++i)
        for (const SceneObject& o : objects)
            if (o.id == server_activity::RackIds[static_cast<std::size_t>(i)]) { p.impactRack = i; p.impactPosition = o.position; break; }
}

// `sequenceTime`: Clock::FinalSequenceTime() (<0 = no hay secuencia). `escaped`: la partida acabo en victoria.
// `runElapsed`: Clock::Elapsed() (parado desde la validacion).
inline void Apply(double sequenceTime, bool escaped, double runElapsed, unsigned sequenceSerial = 0) {
    static bool corruptionOwned = false;
    Presentation& pres = MutablePresentation();
    pres.sequenceId = sequenceSerial;
    pres.active = sequenceTime >= 0.0;
    pres.elapsed = pres.active ? sequenceTime : 0.0;
    pres.duration = game::run::kFinalSequenceSeconds;
    if (sequenceTime >= 0.0) {
        const auto f = game::run::EvaluateFinalSequence(sequenceTime);
        server_activity::SetShutdown(f.rackLevel);
        hirity_overload::SetLevel(f.overload);
        infection::PreviewOverride() = runElapsed * (1.0 - f.corruptionRetreat);
        corruptionOwned = true;
        pres.overload = f.overload; pres.corruptionRetreat = f.corruptionRetreat; pres.rackLevel = f.rackLevel;
        float off = 0.0f; for (float l : f.rackLevel) off += 1.0f - l;
        pres.shutdownPhase = off / static_cast<float>(game::run::kFinalRackCount);
        return;
    }
    pres.overload = 0.0f; pres.corruptionRetreat = escaped ? 1.0f : 0.0f; pres.shutdownPhase = escaped ? 1.0f : 0.0f;
    pres.rackLevel.fill(escaped ? 0.0f : 1.0f);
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
