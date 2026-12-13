#pragma once

#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
#include "src/scene/SceneLoader.h"
#include "src/physics/PhysicsScene.h"

#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <vector>
#include <string>

class SlidingPuzzleObj {
public:
	struct State { std::array<uint8_t, 16> tiles{}; uint8_t flags = 0; };

    SlidingPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& EscenaFisica);
    bool iniciar(std::string* error = nullptr);
	bool aplicarEstado(const State& state, std::string* error = nullptr, bool conservarHistorial = false);
    State estado() const;
    bool intentarMover(int fila, int columna, bool rewardAllowed = true);
    bool intentarMoverObjeto(int indiceObjeto, bool rewardAllowed = true);
    bool puedeMoverObjeto(int indiceObjeto) const;
    bool llaveDisponible() const { return m_keyAvailable; }
    bool llaveRecogida() const { return m_keyCollected; }
    // La puerta del laboratorio se desbloquea una sola vez y gasta la llave; el estado viaja con el puzle.
    bool puertaDesbloqueada() const { return m_doorUnlocked; }
    bool desbloquearPuerta() { if (!m_keyCollected || m_doorUnlocked) return false; m_doorUnlocked = true; return true; }
    bool recogerLlave(int indiceObjeto);
    int keyObjectIndex() const { return m_keyIndex; }
    bool estaResuelto() const;
    bool resolverDeveloper();
    SceneObject* objetoDePieza(int numero);
    glm::vec3 posicionCasilla(int fila, int columna) const;
    void vaciar();

private:
    SlidingPuzzle m_puzzle;
    std::vector<SceneObject>& m_objetosEscena;
    physics::PhysicsScene& m_escenaFisica;
    int m_indicesObjetos[16];
    int m_keyIndex = -1;
    bool m_keyAvailable = false;
    bool m_keyCollected = false;
    bool m_doorUnlocked = false;
    glm::vec3 m_keyPosition{0.0f};
    void revelarLlave();
    // Transformación del tablero.
    glm::vec3 m_origen{0.0f};
    glm::vec3 m_ejeColumnas{1.0f, 0.0f, 0.0f};
    glm::vec3 m_ejeFilas{0.0f, 1.0f, 0.0f};
    float m_separacion = 0.26f;
    bool localizarPiezas();
    bool localizarTablero();
    glm::vec3 centroFisicoDePieza(const SceneObject& objeto, const glm::vec3& posicionModelo) const;
};
