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
	static constexpr int kHiddenPieces = 2;
	static constexpr std::array<int, kHiddenPieces> kHiddenPieceNumbers{ 6, 14 };
	static constexpr std::array<uint8_t, kHiddenPieces> kFoundFlags{ 0x08u, 0x10u };

    SlidingPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& EscenaFisica);
    bool iniciar(std::string* error = nullptr);
	// animar: la pieza recien encontrada encoge antes de desaparecer (no en restauraciones ni al unirse tarde).
	bool aplicarEstado(const State& state, std::string* error = nullptr, bool conservarHistorial = false, bool animar = false);
    State estado() const;
	// Ya se aplico un snapshot del host: a partir de ahi los cambios son noticias y se animan.
	bool replicaSincronizada = false;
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

	// Piezas escondidas. Una escena sin las copias las da por encontradas.
	bool recogerPiezaEscondida(int indiceObjeto, bool animar = true);
	bool piezaEscondidaPendiente(int indiceObjeto) const;
	int indiceCopia(int numeroPieza) const;
	int piezasEscondidas() const;
	int piezasEncontradas() const;
	bool todasLasPiezasEncontradas() const { return m_found[0] && m_found[1]; }
	void actualizar(float delta);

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
    std::array<int, kHiddenPieces> m_copyIndex{ -1, -1 };
    std::array<bool, kHiddenPieces> m_found{ false, false };
    std::array<float, kHiddenPieces> m_animation{ -1.0f, -1.0f };   // segundos; negativo = sin animar
    static constexpr float kAnimationSeconds = 0.4f;
    bool localizarPiezas();
    bool localizarTablero();
    glm::vec3 centroFisicoDePieza(const SceneObject& objeto, const glm::vec3& posicionModelo) const;
};
