#include "src/gameplay/slidingPuzzle/slidingPuzzleObj.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <glm/gtc/matrix_transform.hpp>

#include <iostream>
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

bool SlidingPuzzleObj::iniciar() {
    vaciar();
    m_puzzle.iniciar();
    if (!localizarTablero()) {
        std::cerr << "No se ha encontrado obj_tauler\n";
        return false;
    }

    if (!localizarPiezas()) {
        std::cerr << "No se han encontrado todas las piezas\n";
        return false;
    }

    if (!localizarEscondidas()) {
        std::cerr << "No se han encontrado todas las escondidas\n";
        return false;
    }

    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        if (game::puzzle::IsKey(m_objetosEscena[i].id)) {
            m_keyIndex = i;
            // Hide both collider and mesh. Restore at the current board centre.
            if (!m_escenaFisica.SetDynamicObjectEnabled(i, false)) return false;
            if (!m_escenaFisica.SetRewardPose(i, centroFisicoDePieza(m_objetosEscena[i], m_keyPosition))) return false;
            break;
        }
    }

    // Colocar inicialmente las piezas según el estado lógico
    // del puzzle.
    for (int fila = 0; fila < 4; fila++) {
        for (int columna = 0; columna < 4; columna++) {
            int pieza = m_puzzle.getPieza(fila, columna);

            if (pieza == 0 || pieza == 6 || pieza == 14) {
                continue;
            }
            SceneObject* objeto = objetoDePieza(pieza);

            if (!objeto) {
                return false;
            }
            glm::vec3 posicionModelo = posicionCasilla(fila, columna);
            glm::vec3 centro = centroFisicoDePieza(*objeto, posicionModelo);
            int indiceObjeto = m_indicesObjetos[pieza];

            if (!m_escenaFisica.SetDynamicObjectEnabled(indiceObjeto, true) ||
                !m_escenaFisica.TeleportDynamicObject(indiceObjeto, centro)) {
                std::cerr << "No se ha podido colocar la pieza " << pieza << '\n';
                return false;
            }
        }
    }

    return true;
}

bool SlidingPuzzleObj::recogerPiezaEscondida(int indiceObjeto) {
    int pieza[2] = {6, 14};
    for (int i = 0; i < PIEZAS_NECESARIAS; i++) {
        if (m_indicesCopias[i] != indiceObjeto) continue;
        if (m_copiasRecogidas[i]) return false;

        int indicePieza = m_indicesObjetos[pieza[i]];
        int filaPieza = -1;
        int columnaPieza = -1;

        for (int fila = 0; fila < 4; fila++) {
            for (int columna = 0; columna < 4; columna++) {
                if (m_puzzle.getPieza(fila, columna) == pieza[i]) {
                    filaPieza = fila;
                    columnaPieza = columna;
                    break;
                }
            }
            if (filaPieza != -1) break;
        }
        if (filaPieza == -1) return false;
        SceneObject* objeto = objetoDePieza(pieza[i]);
        if (!objeto) return false;
        glm::vec3 posicion = posicionCasilla(filaPieza, columnaPieza);
        glm::vec3 centro = centroFisicoDePieza(*objeto, posicion);

        if (!m_escenaFisica.SetDynamicObjectEnabled(indicePieza, true)) return false; // muestra real
        if (!m_escenaFisica.TeleportDynamicObject(indicePieza, centro)) {
            m_escenaFisica.SetDynamicObjectEnabled(indicePieza, false);
            return false;
        }
        m_escalaOriginal[i] = m_objetosEscena[indiceObjeto].escala;
        m_tiempoAnimacion[i] = 0.0f;
        m_animando[i] = true;
        // if (!m_escenaFisica.SetDynamicObjectEnabled(indiceObjeto, false)) return false;
        m_copiasRecogidas[i] = true;

        if (todasLasPiezasEncontradas()) m_puzzleDesbloqueado = true;
        return true;
    }

    return false;
}

void SlidingPuzzleObj::actualizar(float delta) {
    for (int i = 0; i < PIEZAS_NECESARIAS; ++i) {
        if (!m_animando[i]) continue;

        m_tiempoAnimacion[i] += delta;

        float progreso = std::min(m_tiempoAnimacion[i] / m_duracion, 1.0f);

        m_objetosEscena[m_indicesCopias[i]].escala =
            m_escalaOriginal[i] * (1.0f - progreso * 0.9f);

        std::cout << "Animacion " << i
                  << " tiempo: " << m_tiempoAnimacion[i]
                  << " progreso: " << progreso
                  << " escala: " << m_objetosEscena[m_indicesCopias[i]].escala.x
                  << '\n';

        if (progreso >= 1.0f) {
            m_objetosEscena[m_indicesCopias[i]].escala = m_escalaOriginal[i] * 0.1f;
            m_escenaFisica.SetDynamicObjectEnabled(m_indicesCopias[i], false);
            m_animando[i] = false;
        }
    }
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
            std::cerr << "No se ha encontrado " << id << '\n';
            return false;
        }
    }

    return true;
}

// lo mismo de arriba
bool SlidingPuzzleObj::localizarEscondidas() {
    const std::string ids[PIEZAS_NECESARIAS] = {"obj_pieza6_copy", "obj_pieza14_copy"};

    for (int pieza = 0; pieza < PIEZAS_NECESARIAS; ++pieza) {
        m_indicesCopias[pieza] = -1;
        for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
            if (m_objetosEscena[i].id == ids[pieza]) {
                m_indicesCopias[pieza] = i;
                break;
            }
        }
        if (m_indicesCopias[pieza] == -1) {
            std::cerr << "No se ha encontrado " << ids[pieza] << '\n';
            return false;
        }
    }
    for (int pieza : {6, 14}) { 
        int indice = m_indicesObjetos[pieza];
        if (!m_escenaFisica.SetDynamicObjectEnabled(indice, false)) {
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
    if (!m_puzzleDesbloqueado || m_puzzle.estaResuelto() || !m_puzzle.puedeMover(fila, columna)) {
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
    if (!m_escenaFisica.TeleportDynamicObject(indiceObjeto, nuevoCentro)) {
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
    if (!m_puzzleDesbloqueado || m_puzzle.estaResuelto()) return false;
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


bool SlidingPuzzleObj::todasLasPiezasEncontradas() const
{
    for (int i = 0; i < PIEZAS_NECESARIAS; ++i) {
        if (!m_copiasRecogidas[i])
            return false;
    }
    return true;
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
    m_puzzleDesbloqueado = false;
    for (int i = 0; i < 16; i++)
        m_indicesObjetos[i] = -1;
    for (int i = 0; i < PIEZAS_NECESARIAS; ++i) {
        m_indicesCopias[i] = -1;
        m_copiasRecogidas[i] = false;
    }
}