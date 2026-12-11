#include "src/gameplay/navigation/NavMap.h"
#include "src/physics/PhysicsScene.h"

#include <algorithm>
#include <cmath>

namespace game::nav {

bool SegmentHitsRect(const Rect& r, const glm::vec2& a, const glm::vec2& b, float grow)
{
	// Metodo de las franjas en el sistema local de la caja.
	const glm::vec2 la = RectLocal(r, a), lb = RectLocal(r, b), d = lb - la;
	const glm::vec2 h = r.half + glm::vec2(grow);
	float t0 = 0.0f, t1 = 1.0f;
	for (int axis = 0; axis < 2; ++axis) {
		if (std::abs(d[axis]) < 1.0e-8f) {
			if (std::abs(la[axis]) > h[axis]) return false;
			continue;
		}
		float u0 = (-h[axis] - la[axis]) / d[axis], u1 = (h[axis] - la[axis]) / d[axis];
		if (u0 > u1) std::swap(u0, u1);
		t0 = std::max(t0, u0);
		t1 = std::min(t1, u1);
		if (t0 > t1) return false;
	}
	return true;
}

namespace {

void AddRect(NavMap& map, const std::string& id, const glm::vec3& center, const glm::mat3& rot, const glm::vec3& half)
{
	Rect r;
	r.id = id;
	r.center = glm::vec2(center.x, center.y);
	glm::vec2 axis(rot[0].x, rot[0].y);
	// Si el eje local X apunta casi en vertical, la planta queda cubierta por otro eje: busca el eje horizontal mayor.
	if (glm::length(axis) < 0.5f) {
		axis = glm::vec2(rot[1].x, rot[1].y);
	}
	if (glm::length(axis) < 1.0e-4f) return;
	r.axis = glm::normalize(axis);
	// Medias extensiones en planta proyectando las tres aristas sobre los ejes horizontales del rectangulo.
	const glm::vec2 perp(-r.axis.y, r.axis.x);
	glm::vec2 h(0.0f);
	for (int i = 0; i < 3; ++i) {
		const glm::vec2 e(rot[i].x, rot[i].y);
		h.x += std::abs(glm::dot(e, r.axis)) * half[i];
		h.y += std::abs(glm::dot(e, perp)) * half[i];
	}
	r.half = h;
	r.zMin = center.z - std::abs(rot[0].z) * half.x - std::abs(rot[1].z) * half.y - std::abs(rot[2].z) * half.z;
	r.zMax = center.z + std::abs(rot[0].z) * half.x + std::abs(rot[1].z) * half.y + std::abs(rot[2].z) * half.z;
	r.wallLike = (r.zMax - r.zMin) >= 2.0f && std::min(r.half.x, r.half.y) <= 0.4f;
	map.rects.push_back(r);
}

} // namespace

NavMap BuildNavMap(const SceneData& scene, float floorZ)
{
	return BuildNavMap(scene.objetos, scene.animados, floorZ);
}

NavMap BuildNavMap(const std::vector<SceneObject>& objects, const std::vector<SceneAnimatedObject>& doors, float floorZ)
{
	NavMap map;
	map.floorZ = floorZ;
	const float bandLow = floorZ + 0.25f, bandHigh = floorZ + 1.6f;
	for (const SceneObject& o : objects) {
		if (o.id.rfind("obj_windowCreepy", 0) == 0) map.avoid.push_back({ glm::vec2(o.position.x, o.position.y), 1.4f });
		if (!o.fisica.presente || o.fisica.tipo != physics::BodyType::Static) continue;
		const glm::mat4 m = physics::ObjectMatrix(o);
		glm::mat3 rot(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])));
		const glm::vec3 scale = glm::abs(o.escala);
		const size_t before = map.rects.size();
		if (o.pared.presente && !o.pared.aperturas.empty()) {
			std::vector<SceneWallSection> sections;
			std::string error;
			if (!GenerateWallSections(scale * o.fisica.halfExtents, o.pared.aperturas, sections, error)) continue;
			for (const auto& s : sections)
				AddRect(map, o.id, o.position + rot * s.centroLocal, rot, s.mitad);
		} else {
			AddRect(map, o.id, o.position + rot * (o.escala * o.fisica.desplazamiento), rot, scale * o.fisica.halfExtents);
		}
		// Descarta lo que no esta en la banda del jugador (suelo, techo, lamparas) o que no ocupa planta.
		for (size_t i = map.rects.size(); i-- > before;) {
			const Rect& r = map.rects[i];
			if (r.zMax < bandLow || r.zMin > bandHigh || r.half.x < 0.02f || r.half.y < 0.02f)
				map.rects.erase(map.rects.begin() + static_cast<std::ptrdiff_t>(i));
		}
	}
	for (const SceneAnimatedObject& d : doors) map.doors.push_back({ d.id, glm::vec2(d.position.x, d.position.y) });
	return map;
}

} // namespace game::nav
