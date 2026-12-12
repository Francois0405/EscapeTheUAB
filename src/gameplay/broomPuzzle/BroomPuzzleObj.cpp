#include "src/gameplay/broomPuzzle/BroomPuzzleObj.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
constexpr const char* kBroomId = "obj_escoba";
constexpr const char* kStainId = "obj_mancha_sangre";
constexpr const char* kCodeId = "obj_puzzle3_codigo";
constexpr const char* kDeviceId = "obj_puzzle3_microondas";
}

BroomPuzzleObj::BroomPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica)
    : m_objetosEscena(objetosEscena), m_escenaFisica(escenaFisica) {}

bool BroomPuzzleObj::iniciar()
{
    m_broomIndex = m_stainIndex = m_keyIndex = m_codeIndex = m_deviceIndex = -1;
    m_lock.Reset();
    m_broomTaken = false;
    m_progress = 0.0f;
    m_keyAvailable = m_keyCollected = false;
    m_escenaFisica.ConfigureUprightGrab(-1, 0.0f);

    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        const std::string& id = m_objetosEscena[static_cast<std::size_t>(i)].id;
        if (id == kBroomId) m_broomIndex = i;
        else if (id == kStainId) m_stainIndex = i;
        else if (id == kCodeId) m_codeIndex = i;
        else if (id == kDeviceId) m_deviceIndex = i;
        else if (game::puzzle::IsBroomKey(id)) m_keyIndex = i;
    }
    // La llave es opcional (de momento la escena solo revela el codigo bajo la mancha).
    if (m_broomIndex < 0 || m_stainIndex < 0) return false;

    const SceneObject& broom = m_objetosEscena[static_cast<std::size_t>(m_broomIndex)];
    if (!broom.fisica.presente) {
        std::cerr << "La escoba necesita physics para poder cogerse\n";
        return false;
    }
    // Agarrada en vertical, el eje Y del modelo es el vertical del mundo: el centro del collider queda a
    // (mitad en Y + desplazamiento en Y) por encima de la punta de las cerdas (el punto mas bajo).
    const float centerHeight = std::abs(broom.escala.y) *
        (broom.fisica.halfExtents.y + broom.fisica.desplazamiento.y);
    m_broomCenterHeight = centerHeight;
    m_escenaFisica.ConfigureUprightGrab(m_broomIndex, centerHeight);

    // La llave nace oculta (cuerpo y malla) en el lugar donde esta colocada en la escena.
    if (m_keyIndex >= 0) {
        const SceneObject& key = m_objetosEscena[static_cast<std::size_t>(m_keyIndex)];
        if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, false)) return false;
        if (!m_escenaFisica.SetRewardPose(m_keyIndex, key.position)) return false;
    }

    aplicarOpacidad();
    return true;
}

BroomPuzzleObj::State BroomPuzzleObj::estado() const
{
    return { m_progress, m_broomTaken, m_lock.Solved(), m_keyAvailable, m_keyCollected, m_lock.Failures() };
}

bool BroomPuzzleObj::aplicarEstado(const State& state)
{
    return aplicarEstadoReplicado(state.progress, state.broomTaken, state.solved, state.failures,
        state.keyAvailable, state.keyCollected);
}

bool BroomPuzzleObj::posicionDispositivo(glm::vec3& out) const
{
    if (m_deviceIndex < 0) return false;
    const SceneObject& device = m_objetosEscena[static_cast<std::size_t>(m_deviceIndex)];
    // El origen del modelo esta en la base: el marcador apunta al centro aproximado del cuerpo.
    out = device.position + glm::vec3(0.0f, 0.0f, std::abs(device.escala.z) * device.fisica.halfExtents.z);
    return true;
}

void BroomPuzzleObj::observarEscoba()
{
    if (!m_broomTaken && escobaSujeta()) m_broomTaken = true;
}

bool BroomPuzzleObj::escobaSujeta() const
{
    return m_broomIndex >= 0 && m_escenaFisica.HasGrab() && m_escenaFisica.GrabbedObject() == m_broomIndex;
}

bool BroomPuzzleObj::aplicarEstadoReplicado(float progress, bool broomTaken, bool solved, int failures,
    bool keyAvailable, bool keyCollected)
{
    if (!std::isfinite(progress) || progress < 0.0f || progress > 1.0f || failures < 0 ||
        (solved && progress < 1.0f) || (keyCollected && keyAvailable) || ((keyAvailable || keyCollected) && progress < 1.0f))
        return false;
    if (m_keyIndex >= 0 && m_keyAvailable != keyAvailable) {
        if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, keyAvailable)) return false;
        if (keyAvailable) {
            const SceneObject& key = m_objetosEscena[static_cast<std::size_t>(m_keyIndex)];
            if (!m_escenaFisica.SetRewardPose(m_keyIndex, key.position)) return false;
        }
    }
    m_progress = progress;
    m_broomTaken = broomTaken;
    m_keyAvailable = keyAvailable;
    m_keyCollected = keyCollected;
    m_lock.ApplyAuthoritativeResult(solved, failures);
    aplicarOpacidad();
    return true;
}

float BroomPuzzleObj::opacidadMancha(float progreso)
{
    const float t = std::clamp(progreso, 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);   // suavizado: se aclara poco a poco
}

void BroomPuzzleObj::aplicarOpacidad()
{
    if (m_stainIndex < 0) return;
    SceneObject& stain = m_objetosEscena[static_cast<std::size_t>(m_stainIndex)];
    // El pase de decals lee la opacidad de runtimeTint.x.
    stain.material.runtimeTintEnabled = true;
    const float opacity = opacidadMancha(m_progress);
    stain.material.runtimeTint = glm::vec3(opacity);
    // El codigo de debajo se revela justo al reves: invisible con la mancha entera, nitido sin ella.
    if (m_codeIndex >= 0) {
        SceneObject& code = m_objetosEscena[static_cast<std::size_t>(m_codeIndex)];
        code.material.runtimeTintEnabled = true;
        code.material.runtimeTint = glm::vec3(1.0f - opacity);
    }
}

bool BroomPuzzleObj::escobaSobreMancha(bool heldByAuthoritativeOwner) const
{
    if (m_stainIndex < 0 || manchaLimpia() || (!heldByAuthoritativeOwner && !escobaSujeta())) return false;
    glm::vec3 center(0.0f);
    if (!m_escenaFisica.DynamicObjectPosition(m_broomIndex, center)) return false;
    // Sujeta, la escoba esta vertical: las cerdas (punto mas bajo) quedan centerHeight por debajo del centro.
    const glm::vec3 tip = center - glm::vec3(0.0f, 0.0f, m_broomCenterHeight);

    const SceneObject& stain = m_objetosEscena[static_cast<std::size_t>(m_stainIndex)];
    if (std::abs(tip.z - stain.position.z) > kBristleHeight) return false;
    const glm::vec3 local = glm::vec3(glm::inverse(physics::ObjectMatrix(stain)) * glm::vec4(tip, 1.0f));
    // El quad mide +-1; las salpicaduras utiles ocupan la zona central.
    return std::abs(local.x) <= 0.9f && std::abs(local.y) <= 0.9f;
}

bool BroomPuzzleObj::barrer(float delta, bool heldByAuthoritativeOwner)
{
    return escobaSobreMancha(heldByAuthoritativeOwner) && limpiar(delta);
}

bool BroomPuzzleObj::limpiar(float delta)
{
    if (manchaLimpia() || !(delta > 0.0f) || !std::isfinite(delta)) return false;
    m_progress = std::min(1.0f, m_progress + delta / kCleanSeconds);
    aplicarOpacidad();
    if (m_progress < 1.0f) return false;
    revelarLlave();
    return true;
}

void BroomPuzzleObj::revelarLlave()
{
    if (m_keyIndex < 0 || m_keyAvailable || m_keyCollected) return;
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, true)) return;
    m_keyAvailable = true;
}

bool BroomPuzzleObj::recogerLlave(int indiceObjeto)
{
    if (!m_keyAvailable || m_keyCollected || indiceObjeto != m_keyIndex) return false;
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, false)) return false;
    m_keyAvailable = false;
    m_keyCollected = true;
    return true;
}
