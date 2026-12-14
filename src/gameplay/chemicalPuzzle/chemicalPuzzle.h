#pragma once

#include <array>

class ChemicalPuzzle {
public:
    static constexpr int NUM_QUIMICOS = 6;
    // Flask colour names, in the order of the flasks (obj_bot2.1 ... obj_bot2.6).
    static constexpr const char* kNombres[NUM_QUIMICOS] = { "rojo", "verde", "azul", "amarillo", "blanco", "morado" };

    using Dosis = std::array<int, NUM_QUIMICOS>;

    ChemicalPuzzle();

    void iniciar();
    void vaciarVaso();

    void setObjetivo(const Dosis& objetivo);
    const Dosis& getObjetivo() const;
    const Dosis& getActuales() const;

    bool puedeAnadir(int indiceQuimico) const;
    bool anadirQuimico(int indiceQuimico, int cantidad = 1);
    int getCantidad(int indiceQuimico) const;

    // Verdadero si cada químico tiene exactamente la cantidad objetivo
    // (el orden en que se hayan echado no importa).
    bool estaResuelto() const;

    // Verdadero si algún químico supera su cantidad objetivo o no forma parte de la mezcla.
    bool mezclaPasada() const;

    // Restore the authored, local runtime mixture after a physics-scene rebuild.
    // Values are bounded to prevent corrupt state from overflowing dose arithmetic.
    bool aplicarActuales(const Dosis& actuales);

private:
    Dosis m_objetivo{ 2, 3, 1, 4, 2, 4 };
    Dosis m_actuales{ 0, 0, 0, 0, 0, 0 };
};
