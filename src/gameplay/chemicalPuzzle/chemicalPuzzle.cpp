#include "src/gameplay/chemicalPuzzle/chemicalPuzzle.h"

ChemicalPuzzle::ChemicalPuzzle() {
    iniciar();
}

void ChemicalPuzzle::iniciar() {
    m_objetivo = { 2, 3, 1, 4, 2, 4 };;
    vaciarVaso();
}

void ChemicalPuzzle::vaciarVaso() {
    m_actuales = { 0, 0, 0, 0, 0, 0 };
}

void ChemicalPuzzle::setObjetivo(const Dosis& objetivo) {
    m_objetivo = objetivo;
}

const ChemicalPuzzle::Dosis& ChemicalPuzzle::getObjetivo() const {
    return m_objetivo;
}

const ChemicalPuzzle::Dosis& ChemicalPuzzle::getActuales() const {
    return m_actuales;
}

bool ChemicalPuzzle::puedeAnadir(int indiceQuimico) const {
    return indiceQuimico >= 0 && indiceQuimico < NUM_QUIMICOS;
}

bool ChemicalPuzzle::anadirQuimico(int indiceQuimico, int cantidad) {
    if (!puedeAnadir(indiceQuimico) || cantidad <= 0 || cantidad > 1000 - m_actuales[indiceQuimico]) {
        return false;
    }
    m_actuales[indiceQuimico] += cantidad;
    return true;
}

int ChemicalPuzzle::getCantidad(int indiceQuimico) const {
    if (!puedeAnadir(indiceQuimico)) {
        return -1;
    }
    return m_actuales[indiceQuimico];
}

bool ChemicalPuzzle::estaResuelto() const {
    for (int i = 0; i < NUM_QUIMICOS; ++i) {
        if (m_actuales[i] != m_objetivo[i]) {
            return false;
        }
    }
    return true;
}

bool ChemicalPuzzle::mezclaPasada() const {
    for (int i = 0; i < NUM_QUIMICOS; ++i) {
        if (m_actuales[i] > m_objetivo[i]) {
            return true;
        }
    }
    return false;
}

bool ChemicalPuzzle::aplicarActuales(const Dosis& actuales) {
    for (int cantidad : actuales) {
        if (cantidad < 0 || cantidad > 1000) return false;
    }
    m_actuales = actuales;
    return true;
}
