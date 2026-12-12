#include "src/gameplay/chemicalPuzzle/chemicalPuzzleObj.h"

#include <array>
#include <iostream>

namespace
{
	const std::array<glm::vec3, ChemicalPuzzleObj::NUM_FRASCOS> kColoresQuimicos = {
		glm::vec3(146.0f, 55.0f, 48.0f) / 255.0f,
		glm::vec3(87.0f, 143.0f, 65.0f) / 255.0f,
		glm::vec3(79.0f, 90.0f, 140.0f) / 255.0f,
		glm::vec3(147.0f, 138.0f, 47.0f) / 255.0f,
		glm::vec3(231.0f, 231.0f, 231.0f) / 255.0f,
		glm::vec3(121.0f, 28.0f, 141.0f) / 255.0f
	};
}

ChemicalPuzzleObj::ChemicalPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica)
    : m_objetosEscena(objetosEscena), m_escenaFisica(escenaFisica) {
    vaciar();
}

bool ChemicalPuzzleObj::iniciar() {
    vaciar();
    m_puzzle.iniciar();
    m_resultadoValidacion = ResultadoValidacion::Ninguno;

    if (!localizarObjetos()) {
        return false;
    }

    actualizarColorVaso();
    return true;
}

ChemicalPuzzleObj::State ChemicalPuzzleObj::estado() const {
    return { m_puzzle.getActuales(), m_resultadoValidacion, m_tarjetaVerdeDisponible, m_tarjetaVerdeRecogida };
}

bool ChemicalPuzzleObj::aplicarEstado(const State& state) {
    if (state.tarjetaDisponible && state.tarjetaRecogida) return false;
    if ((state.tarjetaDisponible || state.tarjetaRecogida) && !m_flujoRecompensaTelevision) return false;
    if (state.resultado != ResultadoValidacion::Ninguno &&
        state.resultado != ResultadoValidacion::Correcto && state.resultado != ResultadoValidacion::Incorrecto) return false;
    bool mezclaCorrecta = true;
    bool mezclaVacia = true;
    const auto& objetivo = m_puzzle.getObjetivo();
    for (std::size_t i = 0; i < state.actuales.size(); ++i) {
        const int cantidad = state.actuales[i];
        if (cantidad < 0 || cantidad > 1000) return false;
        mezclaVacia = mezclaVacia && cantidad == 0;
        mezclaCorrecta = mezclaCorrecta && cantidad == objetivo[i];
    }
    if ((state.resultado == ResultadoValidacion::Correcto && !mezclaCorrecta) ||
        (state.resultado == ResultadoValidacion::Incorrecto && !mezclaVacia) ||
        ((state.tarjetaDisponible || state.tarjetaRecogida) && state.resultado != ResultadoValidacion::Correcto)) return false;
    if (!m_puzzle.aplicarActuales(state.actuales)) return false;
    if (m_indiceTarjetaVerde >= 0 && m_flujoRecompensaTelevision) {
        if (state.tarjetaDisponible) {
            const SceneObject& key = m_objetosEscena[static_cast<std::size_t>(m_indiceTarjetaVerde)];
            if (!m_escenaFisica.SetRewardPose(m_indiceTarjetaVerde, key.position)) return false;
        }
        if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceTarjetaVerde, state.tarjetaDisponible)) return false;
        if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceVaso,
            state.resultado != ResultadoValidacion::Correcto)) return false;
    }
    m_resultadoValidacion = state.resultado;
    m_tarjetaVerdeDisponible = state.tarjetaDisponible;
    m_tarjetaVerdeRecogida = state.tarjetaRecogida;
    actualizarColorVaso();
    return true;
}

void ChemicalPuzzleObj::vaciar() {
    m_indiceVaso = -1;
    m_indiceTelevision = -1;
    m_indiceTarjetaVerde = -1;
    m_flujoRecompensaTelevision = false;
    m_tarjetaVerdeDisponible = false;
    m_tarjetaVerdeRecogida = false;
    for (int i = 0; i < NUM_FRASCOS; ++i) {
        m_indicesFrascos[i] = -1;
    }
}

void ChemicalPuzzleObj::vaciarVaso() {
    m_puzzle.vaciarVaso();
    m_resultadoValidacion = ResultadoValidacion::Ninguno;
    actualizarColorVaso();
}

bool ChemicalPuzzleObj::localizarObjetos() {
    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        if (m_objetosEscena[i].id == m_idVaso &&
            m_objetosEscena[i].puzzle.tipo == physics::PuzzleType::chem) {
            m_indiceVaso = i;
            break;
        }
    }

    if (m_indiceVaso < 0) {
        std::cerr << "No se ha encontrado " << m_idVaso << '\n';
        return false;
    }

    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        if (m_objetosEscena[i].id == m_idTelevision) m_indiceTelevision = i;
        if (m_objetosEscena[i].id == m_idTarjetaVerde) m_indiceTarjetaVerde = i;
    }

    for (int q = 0; q < NUM_FRASCOS; ++q) {
        m_indicesFrascos[q] = -1;
        for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
            if (m_objetosEscena[i].id == m_idsFrascos[q] &&
                m_objetosEscena[i].puzzle.tipo == physics::PuzzleType::chem) {
                m_indicesFrascos[q] = i;
                break;
            }
        }

        if (m_indicesFrascos[q] < 0) {
            std::cerr << "No se ha encontrado " << m_idsFrascos[q] << '\n';
            return false;
        }
    }

    const bool vasoTransportable = m_objetosEscena[m_indiceVaso].fisica.presente &&
        m_objetosEscena[m_indiceVaso].fisica.tipo == physics::BodyType::Dynamic;
    const bool tarjetaTransportable = m_indiceTarjetaVerde >= 0 &&
        m_objetosEscena[m_indiceTarjetaVerde].fisica.presente &&
        m_objetosEscena[m_indiceTarjetaVerde].fisica.tipo == physics::BodyType::Dynamic;
    if (m_indiceTelevision >= 0 && vasoTransportable && tarjetaTransportable) {
        if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceTarjetaVerde, false)) {
            std::cerr << "No se ha podido ocultar la green keycard\n";
            return false;
        }
        m_flujoRecompensaTelevision = true;
    }

    return true;
}

bool ChemicalPuzzleObj::verterDesdeFrascoObjeto(int indiceFrascoEscena, int dosis) {
    const int indiceQuimico = indiceQuimicoDeObjeto(indiceFrascoEscena);
    if (indiceQuimico < 0) {
        return false;
    }
    return verterQuimico(indiceQuimico, dosis);
}

bool ChemicalPuzzleObj::verterQuimico(int indiceQuimico, int dosis) {
    if (m_indiceVaso < 0 || !m_puzzle.anadirQuimico(indiceQuimico, dosis)) {
        return false;
    }
    m_resultadoValidacion = ResultadoValidacion::Ninguno;
    actualizarColorVaso();
    return true;
}

bool ChemicalPuzzleObj::validarMezcla() {
    if (m_indiceVaso < 0) {
        return false;
    }

    if (m_puzzle.estaResuelto()) {
        m_resultadoValidacion = ResultadoValidacion::Correcto;
        if (m_flujoRecompensaTelevision && !m_tarjetaVerdeDisponible && !m_tarjetaVerdeRecogida) {
            if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceVaso, false)) {
                std::cerr << "No se ha podido ocultar el frasco mezclado\n";
                return false;
            }
            if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceTarjetaVerde, true)) {
                if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceVaso, true))
                    std::cerr << "No se ha podido restaurar el frasco mezclado\n";
                std::cerr << "No se ha podido mostrar la green keycard\n";
                return false;
            }
            m_tarjetaVerdeDisponible = true;
        }
        return true;
    }

    m_puzzle.vaciarVaso();
    actualizarColorVaso();
    m_resultadoValidacion = ResultadoValidacion::Incorrecto;
    return false;
}

int ChemicalPuzzleObj::indiceQuimicoDeObjeto(int indiceObjetoEscena) const {
    for (int q = 0; q < NUM_FRASCOS; ++q) {
        if (m_indicesFrascos[q] == indiceObjetoEscena) {
            return q;
        }
    }
    return -1;
}

bool ChemicalPuzzleObj::esVasoPrincipal(int indiceObjetoEscena) const {
    return m_indiceVaso >= 0 && m_indiceVaso == indiceObjetoEscena;
}

bool ChemicalPuzzleObj::esTelevision(int indiceObjetoEscena) const {
    return m_indiceTelevision >= 0 && m_indiceTelevision == indiceObjetoEscena;
}

bool ChemicalPuzzleObj::esTarjetaVerde(int indiceObjetoEscena) const {
    return m_indiceTarjetaVerde >= 0 && m_indiceTarjetaVerde == indiceObjetoEscena;
}

bool ChemicalPuzzleObj::recogerTarjetaVerde(int indiceObjetoEscena) {
    if (!m_flujoRecompensaTelevision || !m_tarjetaVerdeDisponible ||
        m_tarjetaVerdeRecogida || !esTarjetaVerde(indiceObjetoEscena)) return false;
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_indiceTarjetaVerde, false)) return false;
    m_tarjetaVerdeDisponible = false;
    m_tarjetaVerdeRecogida = true;
    return true;
}

bool ChemicalPuzzleObj::estaResuelto() const {
    return m_puzzle.estaResuelto();
}

bool ChemicalPuzzleObj::mezclaPasada() const {
    return m_puzzle.mezclaPasada();
}

void ChemicalPuzzleObj::actualizarColorVaso() {
    SceneObject* vaso = objetoVaso();
    if (!vaso) {
        return;
    }

    const auto& cantidades = m_puzzle.getActuales();
    int totalDosis = 0;
    glm::vec3 colorMezcla(0.0f);
    for (int i = 0; i < NUM_FRASCOS; ++i) {
        const int cantidad = cantidades[static_cast<std::size_t>(i)];
        totalDosis += cantidad;
        colorMezcla += kColoresQuimicos[static_cast<std::size_t>(i)] * static_cast<float>(cantidad);
    }

    vaso->material.runtimeTintEnabled = totalDosis > 0;
    vaso->material.runtimeTint = totalDosis > 0 ? colorMezcla / static_cast<float>(totalDosis) : glm::vec3(1.0f);
}

SceneObject* ChemicalPuzzleObj::objetoVaso() {
    if (m_indiceVaso < 0 || m_indiceVaso >= static_cast<int>(m_objetosEscena.size())) {
        return nullptr;
    }
    return &m_objetosEscena[m_indiceVaso];
}

SceneObject* ChemicalPuzzleObj::objetoFrasco(int indiceQuimico) {
    if (indiceQuimico < 0 || indiceQuimico >= NUM_FRASCOS) {
        return nullptr;
    }
    const int indice = m_indicesFrascos[indiceQuimico];
    if (indice < 0 || indice >= static_cast<int>(m_objetosEscena.size())) {
        return nullptr;
    }
    return &m_objetosEscena[indice];
}
