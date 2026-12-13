#include "src/gameplay/slidingPuzzle/SlidingPuzzle.h"
#include <array>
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
    m_indiceHueco = m_size - 1;
    for (int i = 0; i < m_size; ++i) m_tablero[i] = i == m_indiceHueco ? 0 : i + 1;
    // Six distinct legal slides from the solved state. The reverse sequence
    // solves the demo in six moves; all other tiles start in their correct cell.
    constexpr int shuffle[] = {14, 10, 11, 7, 6, 5};
    for (int index : shuffle) mover(index / m_columnas, index % m_columnas);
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

std::array<uint8_t, 16> SlidingPuzzle::estado() const {
    std::array<uint8_t, 16> state{};
    for (int i = 0; i < 16; ++i) state[static_cast<std::size_t>(i)] = static_cast<uint8_t>(m_tablero[i]);
    return state;
}

bool SlidingPuzzle::aplicarEstado(const std::array<uint8_t, 16>& tiles, bool conservarHistorial) {
    std::array<bool, 16> seen{};
    int empty = -1;
    for (int i = 0; i < 16; ++i) {
        const uint8_t tile = tiles[static_cast<std::size_t>(i)];
        if (tile > 15 || seen[tile]) return false;
        seen[tile] = true;
        if (tile == 0) empty = i;
    }
    if (empty < 0) return false;
    // El historial sigue siendo valido si el tablero no cambia (p. ej. al restaurarlo tras reconstruir la fisica).
    bool changed = false;
    for (int i = 0; i < 16; ++i) changed = changed || m_tablero[i] != tiles[static_cast<std::size_t>(i)];
    for (int i = 0; i < 16; ++i) m_tablero[i] = tiles[static_cast<std::size_t>(i)];
    m_filas = m_columnas = 4;
    m_size = 16;
    m_indiceHueco = empty;
	if (!conservarHistorial && changed) m_history.clear();
    return true;
}
