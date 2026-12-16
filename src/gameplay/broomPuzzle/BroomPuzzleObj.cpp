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
constexpr const char* kSafeId = "lab_safe";
constexpr const char* kOpenSafeId = "lab_safe_open";
constexpr const char* kWaterId = "obj_water";
}

BroomPuzzleObj::BroomPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica)
    : m_objetosEscena(objetosEscena), m_escenaFisica(escenaFisica) {}

bool BroomPuzzleObj::iniciar()
{
    m_broomIndex = m_stainIndex = m_keyIndex = m_codeIndex = -1;
    m_safeIndex = m_openSafeIndex = m_waterIndex = -1;
    m_lock.Reset();
    m_broomTaken = false;
    m_safeOpened = false;
    m_progress = 0.0f;
    m_keyAvailable = m_keyCollected = false;
    m_waterStored = false;
    m_escenaFisica.ConfigureUprightGrab(-1, 0.0f);

    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        const std::string& id = m_objetosEscena[static_cast<std::size_t>(i)].id;
        if (id == kBroomId) m_broomIndex = i;
        else if (id == kStainId) m_stainIndex = i;
        else if (id == kCodeId) m_codeIndex = i;
        else if (id == kSafeId) m_safeIndex = i;
        else if (id == kOpenSafeId) m_openSafeIndex = i;
        else if (id == kWaterId) m_waterIndex = i;
        else if (game::puzzle::IsBroomKey(id)) m_keyIndex = i;
    }
    // La llave es opcional (de momento la escena solo revela el codigo bajo la mancha).
    if (m_broomIndex < 0 || m_stainIndex < 0) return false;
    if (m_safeIndex >= 0) {
        if (!m_objetosEscena[static_cast<std::size_t>(m_safeIndex)].fisica.presente ||
            m_objetosEscena[static_cast<std::size_t>(m_safeIndex)].fisica.tipo != physics::BodyType::Static ||
            (m_openSafeIndex >= 0 && (!m_objetosEscena[static_cast<std::size_t>(m_openSafeIndex)].fisica.presente ||
                m_objetosEscena[static_cast<std::size_t>(m_openSafeIndex)].fisica.tipo != physics::BodyType::Static))) {
            std::cerr << "La caja fuerte necesita colision estatica en sus variantes disponibles\n";
            return false;
        }
        if (!m_escenaFisica.SetObjectEnabled(m_safeIndex, true) ||
            (m_openSafeIndex >= 0 && !m_escenaFisica.SetObjectEnabled(m_openSafeIndex, false))) return false;
        m_objetosEscena[static_cast<std::size_t>(m_safeIndex)].visible = true;
        if (m_openSafeIndex >= 0) m_objetosEscena[static_cast<std::size_t>(m_openSafeIndex)].visible = false;
    }
    if (m_waterIndex >= 0 && !m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, false)) {
        std::cerr << "obj_water debe tener fisicas dinamicas para ocultarse como recompensa\n";
        return false;
    }

    const SceneObject& broom = m_objetosEscena[static_cast<std::size_t>(m_broomIndex)];
    if (!broom.fisica.presente) {
        std::cerr << "La escoba necesita physics para poder cogerse\n";
        return false;
    }
    // El centro fisico ya esta desplazado por `fisica.desplazamiento`. Una vez vertical,
    // la punta de las cerdas queda a un semialto del collider por debajo de ese centro.
    const float centerHeight = std::abs(broom.escala.y) * broom.fisica.halfExtents.y;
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
    return { m_progress, m_broomTaken, m_lock.Solved(), m_keyAvailable, m_keyCollected, m_waterStored, m_lock.Failures() };
}

bool BroomPuzzleObj::aplicarEstado(const State& state)
{
    return aplicarEstadoReplicado(state.progress, state.broomTaken, state.solved, state.failures,
        state.keyAvailable, state.keyCollected, state.waterStored);
}

bool BroomPuzzleObj::posicionCajaFuerte(glm::vec3& out) const
{
    if (m_safeIndex < 0) return false;
    const SceneObject& safe = m_objetosEscena[static_cast<std::size_t>(m_safeIndex)];
    out = safe.position + glm::vec3(0.0f, 0.0f, std::abs(safe.escala.z) * safe.fisica.halfExtents.z);
    return true;
}

bool BroomPuzzleObj::aplicarEstadoCajaFuerte(bool solved)
{
    if (m_safeIndex < 0) return true;
    const bool waterOut = solved && !m_waterStored;   // guardado en el inventario de mision: nunca reaparece en la caja
    if (m_openSafeIndex < 0) {
        if (m_waterIndex >= 0 && m_safeOpened != solved &&
            !m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, waterOut)) return false;
        m_safeOpened = solved;
        return true;
    }
    if (m_waterIndex >= 0 && m_safeOpened != solved &&
        !m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, waterOut)) return false;
    if (m_safeOpened != solved && !m_escenaFisica.SetObjectEnabled(m_safeIndex, !solved)) {
        if (m_waterIndex >= 0) m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, m_safeOpened && !m_waterStored);
        return false;
    }
    if (m_safeOpened != solved && !m_escenaFisica.SetObjectEnabled(m_openSafeIndex, solved)) {
        m_escenaFisica.SetObjectEnabled(m_safeIndex, m_safeOpened);
        if (m_waterIndex >= 0) m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, m_safeOpened && !m_waterStored);
        return false;
    }
    m_objetosEscena[static_cast<std::size_t>(m_safeIndex)].visible = !solved;
    m_objetosEscena[static_cast<std::size_t>(m_openSafeIndex)].visible = solved;
    m_safeOpened = solved;
    return true;
}

bool BroomPuzzleObj::actualizarCajaFuerte()
{
    return aplicarEstadoCajaFuerte(m_lock.Solved());
}

void BroomPuzzleObj::observarEscoba()
{
    if (!m_broomTaken && escobaSujeta()) m_broomTaken = true;
}

bool BroomPuzzleObj::escobaSujeta() const
{
    return m_broomIndex >= 0 && m_escenaFisica.HasGrab() && m_escenaFisica.GrabbedObject() == m_broomIndex;
}

bool BroomPuzzleObj::guardarVaso()
{
    if (m_waterStored) return true;
    if (!vasoDisponible()) return false;
    if (m_escenaFisica.HasGrab() && m_escenaFisica.GrabbedObject() == m_waterIndex) m_escenaFisica.ReleaseGrab();
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, false)) return false;
    m_waterStored = true;
    return true;
}

bool BroomPuzzleObj::aplicarEstadoReplicado(float progress, bool broomTaken, bool solved, int failures,
    bool keyAvailable, bool keyCollected, bool waterStored)
{
    if (!std::isfinite(progress) || progress < 0.0f || progress > 1.0f || failures < 0 ||
        (solved && progress < 1.0f) || (keyCollected && keyAvailable) || ((keyAvailable || keyCollected) && progress < 1.0f) ||
        (waterStored && !solved))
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
    const bool storedBefore = m_waterStored;
    m_waterStored = waterStored;
    if (!aplicarEstadoCajaFuerte(solved)) { m_waterStored = storedBefore; return false; }
    // La caja ya estaba abierta y cambia solo el estado del vaso: el cuerpo sigue al estado replicado.
    if (m_waterIndex >= 0 && m_safeOpened && storedBefore != waterStored &&
        !m_escenaFisica.SetDynamicObjectEnabled(m_waterIndex, !waterStored)) { m_waterStored = storedBefore; return false; }
    if (waterStored && m_escenaFisica.HasGrab() && m_escenaFisica.GrabbedObject() == m_waterIndex) m_escenaFisica.ReleaseGrab();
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
    return evaluarContacto(heldByAuthoritativeOwner).touching;
}

BroomPuzzleObj::Contact BroomPuzzleObj::evaluarContacto(bool heldByAuthoritativeOwner) const
{
    Contact c;
    if (m_stainIndex < 0) { c.reason = "no-stain"; return c; }
    if (manchaLimpia()) { c.reason = "already-clean"; return c; }
    if (!heldByAuthoritativeOwner && !escobaSujeta()) { c.reason = "not-held"; return c; }
    if (!m_escenaFisica.DynamicObjectPosition(m_broomIndex, c.broomCenter)) { c.reason = "no-broom-body"; return c; }
    // Sujeta, la escoba esta vertical: las cerdas (punto mas bajo) quedan centerHeight por debajo del centro.
    c.tip = c.broomCenter - glm::vec3(0.0f, 0.0f, m_broomCenterHeight);

    const SceneObject& stain = m_objetosEscena[static_cast<std::size_t>(m_stainIndex)];
    c.verticalDistance = c.tip.z - stain.position.z;
    if (std::abs(c.verticalDistance) > kBristleHeight) { c.reason = "bristles-out-of-height"; return c; }
    c.local = glm::vec3(glm::inverse(physics::ObjectMatrix(stain)) * glm::vec4(c.tip, 1.0f));
    // El quad mide +-1; las salpicaduras utiles ocupan la zona central.
    if (!(std::abs(c.local.x) <= 0.9f && std::abs(c.local.y) <= 0.9f)) { c.reason = "bristles-outside-stain"; return c; }
    c.touching = true;
    c.reason = "contact";
    return c;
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
