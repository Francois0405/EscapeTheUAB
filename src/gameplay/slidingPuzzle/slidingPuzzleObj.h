#pragma once

#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
#include "src/scene/SceneLoader.h"
#include "src/physics/PhysicsScene.h"

#include <glm/glm.hpp>
#include <vector>
#include <string>
 // LOS OBJETOS PUZZLE ESTAN ESCONDIDOS. LOS QUE SON REALES QUE SON SU CONTRAPARTE DEBERAN VERSE CON TRANSPARENCIA
 // LOS OBJETOS ESCONDIDOS TRANSPARENTES NO DEBERAN SER INTERACTUABLES, O QUE EL PUZZLE EN GENERAL ES UNINTERACTUABLE
 // CUANDO CONSIGUES UNA PIEZA SE VUELVE NORMAL SIN TRANSPARENCIA
class SlidingPuzzleObj {
public:

    SlidingPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& EscenaFisica);
    bool iniciar();
    bool intentarMover(int fila, int columna, bool rewardAllowed = true);
    bool intentarMoverObjeto(int indiceObjeto, bool rewardAllowed = true);
    bool puedeMoverObjeto(int indiceObjeto) const;
    bool llaveDisponible() const { return m_keyAvailable; }
    bool llaveRecogida() const { return m_keyCollected; }
    bool recogerLlave(int indiceObjeto);
    int keyObjectIndex() const { return m_keyIndex; }
    bool estaResuelto() const;
    bool resolverDeveloper();
    SceneObject* objetoDePieza(int numero);
    glm::vec3 posicionCasilla(int fila, int columna) const;
    void vaciar();

    bool recogerPiezaEscondida(int indiceObjeto);
    bool todasLasPiezasEncontradas() const;
    void actualizar(float delta);
private:
    SlidingPuzzle m_puzzle;
    std::vector<SceneObject>& m_objetosEscena;
    physics::PhysicsScene& m_escenaFisica;
    int m_indicesObjetos[16];
    int m_keyIndex = -1;
    bool m_keyAvailable = false;
    bool m_keyCollected = false;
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
    
    static constexpr int PIEZAS_NECESARIAS = 2;
    int m_indicesCopias[PIEZAS_NECESARIAS] = {-1, -1};
    bool m_copiasRecogidas[PIEZAS_NECESARIAS] = {false, false};
    bool m_puzzleDesbloqueado = false;
    bool localizarEscondidas();

    glm::vec3 m_escalaOriginal[PIEZAS_NECESARIAS];
    float m_tiempoAnimacion[PIEZAS_NECESARIAS] = {0.0f, 0.0f};
    float m_duracion = 0.4f;
    bool m_animando[PIEZAS_NECESARIAS] = {false, false};
};