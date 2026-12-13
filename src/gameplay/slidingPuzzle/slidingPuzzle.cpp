#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
#include <cstdlib>

bool SlidingPuzzle::puedeMover(int fila, int columna) const {
    if (fila < 0 || fila >= m_filas || columna < 0 || columna >= m_columnas)
        return false;

    int filaHueco = m_indiceHueco / m_columnas;
    int columnaHueco = m_indiceHueco % m_columnas;

    if ((fila == filaHueco && std::abs(columna - columnaHueco) == 1) ||
        (columna == columnaHueco && std::abs(fila - filaHueco) == 1)) {
        return true;
    }
    return false;
}

void SlidingPuzzle::iniciar() {
    m_history.clear();
    m_filas = 4;
    m_columnas = 4;
    m_size = 16;
    m_indiceHueco = 5;
    int tablero[16] = {1, 2, 3, 4,
                        5, 0, 6, 7, 
                        9, 10, 12, 8,
                        13, 14, 11, 15};
    for (int i = 0; i < m_size; i++) {
        m_tablero[i] = tablero[i];
    }
    // m_indiceHueco = m_size - 1;
    // for (int i = 0; i < m_size; ++i) m_tablero[i] = i == m_indiceHueco ? 0 : i + 1;
    // // Six distinct legal slides from the solved state. The reverse sequence
    // // solves the demo in six moves; all other tiles start in their correct cell.
    // constexpr int shuffle[] = {14, 10, 11, 7, 6, 5};
    // for (int index : shuffle) mover(index / m_columnas, index % m_columnas);
}

bool SlidingPuzzle::mover(int fila, int columna) {
    if (!puedeMover(fila, columna))
        return false;
    int indice = fila * m_columnas + columna;
    if (!m_history.empty() && m_history.back() == indice) m_history.pop_back();
    else m_history.push_back(m_indiceHueco);
    m_tablero[m_indiceHueco] = m_tablero[indice];
    m_tablero[indice] = 0;
    m_indiceHueco = indice;
    return true;
}

bool SlidingPuzzle::estaResuelto() const {
    for (int i = 0; i < m_size - 1; i++) {
        if (m_tablero[i] != i + 1)
            return false;
    }
    if (m_tablero[15] != 0) {
        return false;
    }
    return true;
}

int SlidingPuzzle::getPieza(int fila, int columna) const {
    if (fila < 0 || fila >= m_filas || columna < 0 || columna >= m_columnas)
        return -1;
    return m_tablero[fila * m_columnas + columna];
}
