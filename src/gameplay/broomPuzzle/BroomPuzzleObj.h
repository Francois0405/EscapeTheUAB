#pragma once

// Puzzle 3: coger la escoba (E), llevarla a la mancha de sangre y mantener E para limpiarla.
// Al terminar aparece la llave (obj_llave_puzle3), igual que la del sliding puzzle.
// El estado vive en src/app; aqui solo se prestan la escena y la fisica.

#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>
#include <vector>

class BroomPuzzleObj {
public:
    static constexpr float kCleanSeconds = 7.0f;   // segundos con E pulsada para limpiar del todo
    static constexpr float kReach = 3.0f;          // m: distancia maxima a la mancha

    BroomPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica);

    // Devuelve false (y no hay puzzle) si la escena no tiene escoba, mancha y llave.
    bool iniciar();

    bool esEscoba(int indiceObjeto) const { return m_broomIndex >= 0 && indiceObjeto == m_broomIndex; }
    bool escobaSujeta() const;
    // La mancha sigue sin limpiar del todo y el rayo de mirada la toca.
    bool apuntaMancha(const glm::vec3& origen, const glm::vec3& direccion, const physics::PhysicsWorld& mundo) const;

    // Avanza la limpieza `delta` segundos. Devuelve true si la mancha acaba de quedar limpia.
    bool limpiar(float delta);
    float progresoLimpieza() const { return m_progress; }
    bool manchaLimpia() const { return m_progress >= 1.0f; }

    bool esLlave(int indiceObjeto) const { return m_keyIndex >= 0 && indiceObjeto == m_keyIndex; }
    bool llaveDisponible() const { return m_keyAvailable; }
    bool llaveRecogida() const { return m_keyCollected; }
    bool recogerLlave(int indiceObjeto);
    int keyObjectIndex() const { return m_keyIndex; }
    int broomObjectIndex() const { return m_broomIndex; }
    int stainObjectIndex() const { return m_stainIndex; }

    // Opacidad de la mancha para un progreso 0..1 (1 = sangre intacta, 0 = limpia).
    static float opacidadMancha(float progreso);

private:
    std::vector<SceneObject>& m_objetosEscena;
    physics::PhysicsScene& m_escenaFisica;
    int m_broomIndex = -1;
    int m_stainIndex = -1;
    int m_keyIndex = -1;
    float m_progress = 0.0f;
    bool m_keyAvailable = false;
    bool m_keyCollected = false;

    void aplicarOpacidad();
    void revelarLlave();
};
