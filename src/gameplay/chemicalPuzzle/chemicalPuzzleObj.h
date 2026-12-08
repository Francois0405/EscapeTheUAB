#pragma once

#include "src/gameplay/chemicalPuzzle/chemicalPuzzle.h"
#include "src/physics/PhysicsScene.h"
#include "src/scene/SceneLoader.h"

#include <string>
#include <vector>

class ChemicalPuzzleObj {
public:
    static constexpr int NUM_FRASCOS = ChemicalPuzzle::NUM_QUIMICOS;
    enum class ResultadoValidacion { Ninguno, Correcto, Incorrecto };

    ChemicalPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica);

    bool iniciar();
    void vaciar();

    // Vacía el contenido del vaso sin perder los ids/índices localizados en escena.
    void vaciarVaso();

    // Añade una dosis usando el índice del frasco en m_objetosEscena.
    bool verterDesdeFrascoObjeto(int indiceFrascoEscena, int dosis = 1);

    // Añade una dosis usando el índice lógico del químico (0..3).
    bool verterQuimico(int indiceQuimico, int dosis = 1);
    bool validarMezcla();

    int indiceQuimicoDeObjeto(int indiceObjetoEscena) const;
    bool esVasoPrincipal(int indiceObjetoEscena) const;
    bool estaResuelto() const;
    bool mezclaPasada() const;
    ResultadoValidacion resultadoValidacion() const { return m_resultadoValidacion; }

    SceneObject* objetoVaso();
    SceneObject* objetoFrasco(int indiceQuimico);
    const ChemicalPuzzle& puzzle() const { return m_puzzle; }

private:
    ChemicalPuzzle m_puzzle;
    std::vector<SceneObject>& m_objetosEscena;
    physics::PhysicsScene& m_escenaFisica;

    int m_indiceVaso = -1;
    int m_indicesFrascos[NUM_FRASCOS];
    ResultadoValidacion m_resultadoValidacion = ResultadoValidacion::Ninguno;

    std::string m_idVaso = "obj_Glassware";
    std::string m_idsFrascos[NUM_FRASCOS] = {
        "obj_bot2.1",
        "obj_bot2.2",
        "obj_bot2.3",
        "obj_bot2.4",
        "obj_bot2.5",
        "obj_bot2.6"
    };

    bool localizarObjetos();
    void actualizarColorVaso();
};