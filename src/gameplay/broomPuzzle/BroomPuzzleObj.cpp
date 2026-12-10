#include "src/gameplay/broomPuzzle/BroomPuzzleObj.h"
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace {
constexpr const char* kBroomId = "obj_escoba";
constexpr const char* kStainId = "obj_mancha_sangre";
}

BroomPuzzleObj::BroomPuzzleObj(std::vector<SceneObject>& objetosEscena, physics::PhysicsScene& escenaFisica)
    : m_objetosEscena(objetosEscena), m_escenaFisica(escenaFisica) {}

bool BroomPuzzleObj::iniciar()
{
    m_broomIndex = m_stainIndex = m_keyIndex = -1;
    m_progress = 0.0f;
    m_keyAvailable = m_keyCollected = false;
    m_escenaFisica.ConfigureUprightGrab(-1, 0.0f);

    for (int i = 0; i < static_cast<int>(m_objetosEscena.size()); ++i) {
        const std::string& id = m_objetosEscena[static_cast<std::size_t>(i)].id;
        if (id == kBroomId) m_broomIndex = i;
        else if (id == kStainId) m_stainIndex = i;
        else if (game::puzzle::IsBroomKey(id)) m_keyIndex = i;
    }
    if (m_broomIndex < 0 || m_stainIndex < 0 || m_keyIndex < 0) return false;

    const SceneObject& broom = m_objetosEscena[static_cast<std::size_t>(m_broomIndex)];
    if (!broom.fisica.presente) {
        std::cerr << "La escoba necesita physics para poder cogerse\n";
        return false;
    }
    // Agarrada en vertical, el eje Y del modelo es el vertical del mundo: el centro del collider queda a
    // (mitad en Y + desplazamiento en Y) por encima de la punta de las cerdas (el punto mas bajo).
    const float centerHeight = std::abs(broom.escala.y) *
        (broom.fisica.halfExtents.y + broom.fisica.desplazamiento.y);
    m_escenaFisica.ConfigureUprightGrab(m_broomIndex, centerHeight);

    // La llave nace oculta (cuerpo y malla) en el lugar donde esta colocada en la escena.
    const SceneObject& key = m_objetosEscena[static_cast<std::size_t>(m_keyIndex)];
    if (!m_escenaFisica.SetDynamicObjectEnabled(m_keyIndex, false)) return false;
    if (!m_escenaFisica.SetRewardPose(m_keyIndex, key.position)) return false;

    aplicarOpacidad();
    return true;
}

bool BroomPuzzleObj::escobaSujeta() const
{
    return m_broomIndex >= 0 && m_escenaFisica.HasGrab() && m_escenaFisica.GrabbedObject() == m_broomIndex;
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
    stain.material.runtimeTint = glm::vec3(opacidadMancha(m_progress));
}

bool BroomPuzzleObj::apuntaMancha(const glm::vec3& origen, const glm::vec3& direccion,
    const physics::PhysicsWorld& mundo) const
{
    if (m_stainIndex < 0 || manchaLimpia()) return false;
    const float length = glm::length(direccion);
    if (!(length > 1.0e-5f) || !std::isfinite(length)) return false;
    const glm::vec3 dir = direccion / length;

    const SceneObject& stain = m_objetosEscena[static_cast<std::size_t>(m_stainIndex)];
    const glm::mat4 model = physics::ObjectMatrix(stain);
    const glm::mat4 inverse = glm::inverse(model);
    const glm::vec3 localOrigin = glm::vec3(inverse * glm::vec4(origen, 1.0f));
    const glm::vec3 localDir = glm::vec3(inverse * glm::vec4(dir, 0.0f));
    if (std::abs(localDir.z) < 1.0e-5f) return false;
    const float tLocal = -localOrigin.z / localDir.z;   // el plano del quad es z = 0 en el modelo
    if (tLocal <= 0.0f) return false;
    const glm::vec3 hit = localOrigin + localDir * tLocal;
    // El quad mide +-1; las salpicaduras utiles ocupan la zona central.
    if (std::abs(hit.x) > 0.85f || std::abs(hit.y) > 0.85f) return false;

    const glm::vec3 worldHit = glm::vec3(model * glm::vec4(hit, 1.0f));
    const float distance = glm::length(worldHit - origen);
    if (distance > kReach) return false;
    // Nada solido por delante (una pared o una caja entre el jugador y la mancha).
    const float obstacle = mundo.ObstacleDistanceOnRay(origen, dir, kReach, mundo.HeldBody());
    return obstacle >= distance - 0.06f;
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
