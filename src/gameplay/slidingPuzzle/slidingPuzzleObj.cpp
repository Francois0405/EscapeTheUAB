#include "src/gameplay/slidingPuzzle/slidingPuzzleObj.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <glm/gtc/matrix_transform.hpp>

#include <iostream>
#include <algorithm>
#include <cmath>


SlidingPuzzleObj::SlidingPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica)
    : m_objetosEscena(objetosEscena), m_escenaFisica(escenaFisica) {
    for (int i = 0; i < 16; i++) {
        m_indicesObjetos[i] = -1;
    }
}


// ------------------------------------------------------------
// INICIAR
// ------------------------------------------------------------

bool SlidingPuzzleObj::iniciar(std::string* error) {
    vaciar();
    m_puzzle.iniciar();
    if (!localizarTablero()) {
        if (error) *error = "missing board object 'obj_tauler'";
        std::cerr << "Sliding puzzle init: missing board object 'obj_tauler' (scene objects=" << m_objetosEscena.size() << ")\n";
        return false;
    }

    if (!localizarPiezas()) {
        if (error && error->empty()) {
            for (int piece = 1; piece <= 15; ++piece) {
                const std::string expected = "obj_pieza" + std::to_string(piece);
                if (std::none_of(m_objetosEscena.begin(), m_objetosEscena.end(), [&](const SceneObject& object) {
                    return object.id == expected;
                })) {
                    *error = "missing scene object '" + expected + "'";
                    break;
                }
            }
            if (error->empty()) *error = "one or more puzzle pieces are missing";
        }
        return false;
    }

    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        if (game::puzzle::IsKey(m_objetosEscena[i].id)) {
            m_keyIndex = i;
            break;
        }
    }
	return aplicarEstado(estado(), error);
}

SlidingPuzzleObj::State SlidingPuzzleObj::estado() const
{
	State state;
	state.tiles = m_puzzle.estado();
	state.flags = (m_keyAvailable ? 0x01u : 0u) | (m_keyCollected ? 0x02u : 0u);
	return state;
}

bool SlidingPuzzleObj::aplicarEstado(const State& state, std::string* error)
{
	auto fail = [&](const std::string& reason) {
		if (error) *error = reason;
		std::cerr << "Sliding puzzle state rejected: " << reason << '\n';
		return false;
	};
	if ((state.flags & 0xFCu) != 0 || (state.flags & 0x03u) == 0x03u)
		return fail("invalid reward flags");
	std::array<bool, 16> seen{};
	for (uint8_t tile : state.tiles) {
		if (tile > 15 || seen[tile]) return fail("board is not a unique permutation of pieces 0..15");
		seen[tile] = true;
	}
	const bool solved = state.tiles == std::array<uint8_t, 16>{ 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0 };
	if ((state.flags & 0x03u) != 0 && !solved) return fail("reward state requires a solved board");
	if ((state.flags & 0x01u) != 0 && m_keyIndex < 0) return fail("key marked available but no puzzle key object exists");
	if (!m_puzzle.aplicarEstado(state.tiles)) return fail("logical puzzle rejected board snapshot");
	m_keyAvailable = (state.flags & 0x01u) != 0;
	m_keyCollected = (state.flags & 0x02u) != 0;
	for (int index = 0; index < 16; ++index) {
		const int piece = m_puzzle.getPieza(index / 4, index % 4);
		if (piece == 0) continue;
		const int objectIndex = m_indicesObjetos[piece];
		const SceneObject* object = objetoDePieza(piece);
		if (!object || !object->fisica.presente || !physics::IsDynamicBody(object->fisica.tipo) ||
			!m_escenaFisica.HasDynamicObject(objectIndex)) {
			return fail("piece 'obj_pieza" + std::to_string(piece) + "' lacks a registered dynamic/kinematic physics body (index=" +
				std::to_string(objectIndex) + ", bodies=" + std::to_string(m_escenaFisica.BodyCount()) +
				", dynamicEntries=" + std::to_string(m_escenaFisica.DynamicCount()) + ")");
		}
		const glm::vec3 center = centroFisicoDePieza(*object, posicionCasilla(index / 4, index % 4));
		if (!m_escenaFisica.SetDynamicObjectPose(objectIndex, center))
			return fail("could not place '" + object->id + "' on board; authority replica pose update failed (index=" +
				std::to_string(objectIndex) + ", kinematic client bodies are supported)");
		if (!m_escenaFisica.SetDynamicObjectEnabled(objectIndex, !solved))
			return fail("could not set collider enabled for '" + object->id + "' (index=" + std::to_string(objectIndex) + ")");
	}
	if (m_keyIndex >= 0) {
		if (!m_escenaFisica.SetRewardPose(m_keyIndex, centroFisicoDePieza(m_objetosEscena[m_keyIndex], m_keyPosition)))
			return fail("could not set puzzle key pose '" + m_objetosEscena[m_keyIndex].id + "' (index=" + std::to_string(m_keyIndex) + ")");
		if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, m_keyAvailable))
			return fail("could not set puzzle key visibility '" + m_objetosEscena[m_keyIndex].id + "' (index=" + std::to_string(m_keyIndex) + ")");
	}
	if (error) error->clear();
	return true;
}


// ------------------------------------------------------------
// LOCALIZAR TABLERO
// ------------------------------------------------------------

bool SlidingPuzzleObj::localizarTablero() {
    for (const SceneObject& objeto : m_objetosEscena) {
        if (objeto.id == "obj_tauler") {
            m_origen = objeto.position;
            // Top of the board is 0.20 model units above its origin; 3 cm clearance for the key.
            m_keyPosition = m_origen + glm::vec3(0.0f, 0.0f, 0.20f * std::abs(objeto.escala.y) + 0.03f);

            glm::mat4 giro(1.0f);

            giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.z), glm::vec3(0, 0, 1));
            giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.y), glm::vec3(0, 1, 0) );
            giro = glm::rotate(giro, glm::radians(objeto.eulerRotation.x), glm::vec3(1, 0, 0));

            // Los ejes locales del tablero transformados
            // a coordenadas del mundo.
            m_ejeColumnas = glm::normalize(glm::vec3(giro * glm::vec4(-1, 0, 0, 0)));
            m_ejeFilas = glm::normalize(glm::vec3(giro * glm::vec4(0, 0, -1, 0)));

            return true;
        }
    }

    return false;
}


// ------------------------------------------------------------
// LOCALIZAR PIEZAS
// ------------------------------------------------------------

bool SlidingPuzzleObj::localizarPiezas() {
    for (int pieza = 1; pieza <= 15; pieza++) {
        std::string id = "obj_pieza" + std::to_string(pieza);
        m_indicesObjetos[pieza] = -1;
        for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); i++) {
            if (m_objetosEscena[i].id == id) {
                m_indicesObjetos[pieza] = i;
                break;
            }
        }

        if (m_indicesObjetos[pieza] == -1) {
            // Return enough context to identify scene data regressions in Quest logs.
            // The object list is intentionally not dumped because authored scenes can be large.
            // iniciar() adds the missing piece number to the public diagnostic.
            std::cerr << "No se ha encontrado " << id << '\n';
            return false;
        }
    }

    return true;
}


// ------------------------------------------------------------
// POSICIÓN DE UNA CASILLA
// ------------------------------------------------------------

glm::vec3 SlidingPuzzleObj::posicionCasilla(int fila, int columna) const {
    // Distribuir las cuatro casillas alrededor del centro.
    float desplazamientoColumnas = (columna - 1.5f) * m_separacion;

    float desplazamientoFilas = (fila - 1.5f) * m_separacion;

    return m_origen + (m_ejeColumnas * desplazamientoColumnas) + (m_ejeFilas * desplazamientoFilas);
}


// ------------------------------------------------------------
// CENTRO DEL COLLIDER
// ------------------------------------------------------------

glm::vec3 SlidingPuzzleObj::centroFisicoDePieza(const SceneObject& objeto, const glm::vec3& posicionModelo) const {
    glm::mat4 giro(1.0f);
    giro = glm::rotate( giro, glm::radians(objeto.eulerRotation.z), glm::vec3(0, 0, 1) );
    giro = glm::rotate( giro, glm::radians(objeto.eulerRotation.y), glm::vec3(0, 1, 0) );
    giro = glm::rotate( giro, glm::radians(objeto.eulerRotation.x), glm::vec3(1, 0, 0) );

    glm::vec3 desplazamiento = objeto.escala * objeto.fisica.desplazamiento;

    return posicionModelo + glm::vec3(giro * glm::vec4(desplazamiento, 0.0f));
}


// ------------------------------------------------------------
// INTENTAR MOVER UNA PIEZA
// ------------------------------------------------------------

bool SlidingPuzzleObj::intentarMover(int fila, int columna, bool rewardAllowed)
{
    // Comprobar si la pieza seleccionada puede moverse.
    if (m_puzzle.estaResuelto() || !m_puzzle.puedeMover(fila, columna)) {
        return false;
    }
    int pieza = m_puzzle.getPieza(fila, columna);

    if (pieza <= 0 || pieza > 15)
        return false;

    SceneObject* objeto = objetoDePieza(pieza);

    if (!objeto) {
        return false;
    }
    int indiceObjeto = m_indicesObjetos[pieza];

    // Calcular la posición de destino: la casilla vacía.
    int indiceHueco = m_puzzle.m_indiceHueco;

    int filaDestino = indiceHueco / 4;
    int columnaDestino = indiceHueco % 4;

    glm::vec3 posicionModelo = posicionCasilla(filaDestino, columnaDestino);

    // Convertir la posición del modelo al centro del collider.
    glm::vec3 nuevoCentro = centroFisicoDePieza(*objeto, posicionModelo);

    // Mover el cuerpo Bullet que ya existe.
    if (!m_escenaFisica.SetDynamicObjectPose(indiceObjeto, nuevoCentro)) {
        std::cerr << "No se ha podido mover la pieza " << pieza << '\n';
        return false;
    }

    // Actualizar el tablero lógico.
    if (!m_puzzle.mover(fila, columna)) return false;
    if (rewardAllowed && m_puzzle.estaResuelto()) revelarLlave();
    return true;
}

bool SlidingPuzzleObj::resolverDeveloper() {
    if (m_keyIndex < 0) return false;
    // Reverse the actual legal slides (including the original shuffle).
    while (!m_puzzle.estaResuelto()) {
        if (m_puzzle.historial().empty()) return false;
        const int index = m_puzzle.historial().back();
        if (!intentarMover(index / 4, index % 4)) return false;
    }
    revelarLlave();
    return m_keyAvailable || m_keyCollected;
}

bool SlidingPuzzleObj::intentarMoverObjeto(int indiceObjeto, bool rewardAllowed) {
    // Buscar qué pieza corresponde al objeto seleccionado.
    for (int pieza = 1; pieza <= 15; pieza++) {
        if (m_indicesObjetos[pieza] != indiceObjeto)
            continue;

        // Buscar la posición actual de esa pieza en el tablero.
        for (int fila = 0; fila < 4; fila++) {
            for (int columna = 0; columna < 4; columna++) {
                if (m_puzzle.getPieza(fila, columna) == pieza) {
                    return intentarMover(fila, columna, rewardAllowed);
                }
            }
        }

        return false;
    }

    return false;
}

// ------------------------------------------------------------
// REWARD: only the confirmed solved state can reveal the key, once.
// ------------------------------------------------------------
void SlidingPuzzleObj::revelarLlave()
{
    if (m_keyIndex < 0 || m_keyAvailable || m_keyCollected) return;
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, true)) return;
    for (int piece = 1; piece <= 15; ++piece)
        m_escenaFisica.SetDynamicObjectEnabled(m_indicesObjetos[piece], false);
    m_keyAvailable = true;
}

bool SlidingPuzzleObj::recogerLlave(int indiceObjeto)
{
    if (!m_keyAvailable || m_keyCollected || indiceObjeto != m_keyIndex) return false;
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, false)) return false;
    m_keyAvailable = false;
    m_keyCollected = true;
    return true;
}

bool SlidingPuzzleObj::puedeMoverObjeto(int indiceObjeto) const
{
    if (m_puzzle.estaResuelto()) return false;
    for (int fila = 0; fila < 4; ++fila)
        for (int columna = 0; columna < 4; ++columna) {
            const int pieza = m_puzzle.getPieza(fila, columna);
            if (pieza > 0 && m_indicesObjetos[pieza] == indiceObjeto)
                return m_puzzle.puedeMover(fila, columna);
        }
    return false;
}

// ------------------------------------------------------------
// OBTENER OBJETO DE UNA PIEZA
// ------------------------------------------------------------

SceneObject* SlidingPuzzleObj::objetoDePieza(int numero) {
    if (numero < 1 || numero > 15) {
        return nullptr;
    }
    int indice = m_indicesObjetos[numero];

    if (indice < 0 || indice >= static_cast<int>(m_objetosEscena.size())) {
        return nullptr;
    }

    return &m_objetosEscena[indice];
}


// ------------------------------------------------------------
// COMPROBAR SI ESTÁ RESUELTO
// ------------------------------------------------------------

bool SlidingPuzzleObj::estaResuelto() const {
    return m_puzzle.estaResuelto();
}


// ------------------------------------------------------------
// LIMPIAR
// ------------------------------------------------------------

void SlidingPuzzleObj::vaciar() {
    m_keyIndex = -1;
    m_keyAvailable = false;
    m_keyCollected = false;
    for (int i = 0; i < 16; i++)
        m_indicesObjetos[i] = -1;
}
