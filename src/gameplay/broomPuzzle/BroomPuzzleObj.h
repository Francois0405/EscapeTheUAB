#pragma once

// Puzzle 3: coger la escoba (E) y pasarla sobre la mancha de sangre: mientras las cerdas la tocan, la
// mancha se vuelve transparente poco a poco y deja ver el codigo que hay debajo (obj_puzzle3_codigo).
// Si la escena tiene una llave (obj_llave_puzle3) aparece al terminar; ahora mismo la escena no la incluye.
// El estado vive en src/app; aqui solo se prestan la escena y la fisica.

#include "src/gameplay/broomPuzzle/CodeLock.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/scene/SceneLoader.h"

#include <glm/glm.hpp>
#include <vector>

class BroomPuzzleObj {
public:
    struct State {
        float progress = 0.0f;
        bool broomTaken = false, solved = false, keyAvailable = false, keyCollected = false;
        bool waterStored = false;   // V7.5: el vaso de agua esta guardado como objeto de mision
        int failures = 0;
    };
    static constexpr float kCleanSeconds = 7.0f;   // segundos con las cerdas sobre la mancha para limpiarla del todo
    static constexpr float kBristleHeight = 0.45f; // m: altura maxima de las cerdas sobre la mancha para barrerla

    BroomPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica);

    // Devuelve false (y no hay puzzle) si la escena no tiene escoba y mancha. Llave y codigo son opcionales.
    bool iniciar();
    State estado() const;
    bool aplicarEstado(const State& state);

    bool esEscoba(int indiceObjeto) const { return m_broomIndex >= 0 && indiceObjeto == m_broomIndex; }
    bool escobaSujeta() const;
    void marcarEscobaCogida() { m_broomTaken = true; }
    bool aplicarEstadoReplicado(float progress, bool broomTaken, bool solved, int failures,
        bool keyAvailable, bool keyCollected, bool waterStored = false);
    // La escoba esta en la mano y sus cerdas estan sobre la mancha (que aun no esta limpia del todo).
    bool escobaSobreMancha(bool heldByAuthoritativeOwner = false) const;
    // Mismo calculo con los datos que lo justifican (diagnostico Quest y tests).
    struct Contact
    {
        bool touching = false;
        const char* reason = "";
        glm::vec3 broomCenter{0.0f}, tip{0.0f}, local{0.0f};
        float verticalDistance = 0.0f;
    };
    Contact evaluarContacto(bool heldByAuthoritativeOwner = false) const;

    // Avanza la limpieza `delta` segundos. Devuelve true si la mancha acaba de quedar limpia.
    bool limpiar(float delta);
    // Un fotograma de juego: si la escoba pasa sobre la mancha, limpia. Devuelve true si acaba de quedar limpia.
    bool barrer(float delta, bool heldByAuthoritativeOwner = false);
    float progresoLimpieza() const { return m_progress; }
    bool manchaLimpia() const { return m_progress >= 1.0f; }

    bool esLlave(int indiceObjeto) const { return m_keyIndex >= 0 && indiceObjeto == m_keyIndex; }
    bool llaveDisponible() const { return m_keyAvailable; }
    bool llaveRecogida() const { return m_keyCollected; }
    // El vaso de agua ya esta guardado como objeto de mision (V7.5): el laberinto solo senala la salida.
    bool vasoGuardado() const { return m_waterStored; }
    bool hayVaso() const { return m_waterIndex >= 0; }
    int waterObjectIndex() const { return m_waterIndex; }
    // El vaso esta en la caja fuerte abierta, listo para cogerse (nunca antes del codigo ni despues de guardarlo).
    bool vasoDisponible() const { return m_waterIndex >= 0 && m_safeOpened && !m_waterStored; }
    // Guarda el vaso como objeto de mision: oculta el cuerpo y lo marca. Solo con la caja abierta. Idempotente.
    bool guardarVaso();
    bool recogerLlave(int indiceObjeto);
    int keyObjectIndex() const { return m_keyIndex; }
    int broomObjectIndex() const { return m_broomIndex; }
    int stainObjectIndex() const { return m_stainIndex; }
    int codeObjectIndex() const { return m_codeIndex; }

    // Caja fuerte del laboratorio, disponible cuando la mancha esta limpia.
    bool hayCajaFuerte() const { return m_safeIndex >= 0; }
    bool esCajaFuerte(int indiceObjeto) const { return m_safeIndex >= 0 && indiceObjeto == m_safeIndex; }
    int safeObjectIndex() const { return m_safeIndex; }
    bool posicionCajaFuerte(glm::vec3& out) const;
    bool cajaFuerteAbierta() const { return hayCajaFuerte() && manchaLimpia() && !m_lock.Solved(); }
    bool actualizarCajaFuerte();
    bool codigoResuelto() const { return m_lock.Solved(); }
    bool escobaCogida() const { return m_broomTaken; }
    // Llamar cada fotograma de juego: recuerda que la escoba ya se cogio alguna vez.
    void observarEscoba();
    game::puzzle3::CodeLock& cerradura() { return m_lock; }
    const game::puzzle3::CodeLock& cerradura() const { return m_lock; }

    // Opacidad de la mancha para un progreso 0..1 (1 = sangre intacta, 0 = limpia).
    static float opacidadMancha(float progreso);

private:
    std::vector<SceneObject>& m_objetosEscena;
    physics::PhysicsScene& m_escenaFisica;
    int m_broomIndex = -1;
    int m_stainIndex = -1;
    int m_codeIndex = -1;   // opcional: el codigo bajo la mancha
    int m_safeIndex = -1;
    int m_openSafeIndex = -1;
    int m_waterIndex = -1;
    game::puzzle3::CodeLock m_lock;
    bool m_broomTaken = false;
    bool m_safeOpened = false;
    float m_broomCenterHeight = 0.0f;
    int m_keyIndex = -1;
    float m_progress = 0.0f;
    bool m_keyAvailable = false;
    bool m_keyCollected = false;
    bool m_waterStored = false;

    void aplicarOpacidad();
    void revelarLlave();
    bool aplicarEstadoCajaFuerte(bool solved);
};
