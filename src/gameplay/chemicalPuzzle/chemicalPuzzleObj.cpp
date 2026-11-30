#include "src/gameplay/chemicalPuzzle/ChemicalPuzzleObj.h"

#include <iostream>

ChemicalPuzzleObj::ChemicalPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica)
    : m_objetosEscena(objetosEscena), m_escenaFisica(escenaFisica) {
    vaciar();
}

bool ChemicalPuzzleObj::iniciar() {
    vaciar();
    m_puzzle.iniciar();

    if (!localizarObjetos()) {
        return false;
    }

    return true;
}

void ChemicalPuzzleObj::vaciar() {
    m_indiceVaso = -1;
    for (int i = 0; i < NUM_FRASCOS; ++i) {
        m_indicesFrascos[i] = -1;
    }
}

void ChemicalPuzzleObj::vaciarVaso() {
    m_puzzle.vaciarVaso();
}

bool ChemicalPuzzleObj::localizarObjetos() {
    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        if (m_objetosEscena[i].id == m_idVaso) {
            m_indiceVaso = i;
            break;
        }
    }

    if (m_indiceVaso < 0) {
        std::cerr << "No se ha encontrado " << m_idVaso << '\n';
        return false;
    }

    for (int q = 0; q < NUM_FRASCOS; ++q) {
        m_indicesFrascos[q] = -1;
        for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
            if (m_objetosEscena[i].id == m_idsFrascos[q]) {
                m_indicesFrascos[q] = i;
                break;
            }
        }

        if (m_indicesFrascos[q] < 0) {
            std::cerr << "No se ha encontrado " << m_idsFrascos[q] << '\n';
            return false;
        }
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
    if (m_indiceVaso < 0) {
        return false;
    }
    return m_puzzle.anadirQuimico(indiceQuimico, dosis);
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

bool ChemicalPuzzleObj::estaResuelto() const {
    return m_puzzle.estaResuelto();
}

bool ChemicalPuzzleObj::mezclaPasada() const {
    return m_puzzle.mezclaPasada();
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