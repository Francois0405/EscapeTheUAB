#include "src/gameplay/navigation/SignPlanner.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace game::nav {

namespace {

constexpr float kPi = 3.14159265358979f;

glm::vec2 Perp(const glm::vec2& v) { return { -v.y, v.x }; }

struct Face { int rect; glm::vec2 a, b, normal; };

// Las dos caras largas de una caja fina (o las cuatro si es ancha, p. ej. una columna o un armario alto).
void FacesOf(const Rect& r, int index, std::vector<Face>& out)
{
	const glm::vec2 ax = r.axis, ay = Perp(r.axis);
	const auto push = [&](const glm::vec2& n, const glm::vec2& along, float halfAlong, float halfNormal) {
		const glm::vec2 mid = r.center + n * halfNormal;
		out.push_back({ index, mid - along * halfAlong, mid + along * halfAlong, n });
	};
	push(ay, ax, r.half.x, r.half.y);
	push(-ay, ax, r.half.x, r.half.y);
	push(ax, ay, r.half.y, r.half.x);
	push(-ax, ay, r.half.y, r.half.x);
}

bool PointInsideAny(const NavMap& map, const glm::vec2& p, float minTop, int ignore, float grow)
{
	for (size_t i = 0; i < map.rects.size(); ++i) {
		if (static_cast<int>(i) == ignore) continue;
		const Rect& r = map.rects[i];
		if (r.zMax < map.floorZ + minTop) continue;
		if (RectDistance(r, p, grow) <= 0.0f) return true;
	}
	return false;
}

// Linea de vision a la altura de los ojos: solo la bloquean obstaculos altos.
bool Visible(const NavMap& map, const glm::vec2& from, const glm::vec2& to, int hostRect)
{
	for (size_t i = 0; i < map.rects.size(); ++i) {
		if (static_cast<int>(i) == hostRect) continue;
		const Rect& r = map.rects[i];
		if (r.zMax < map.floorZ + 1.75f) continue;
		if (SegmentHitsRect(r, from, to, 0.0f)) return false;
	}
	return true;
}

float Heading(const glm::vec2& v) { return std::atan2(v.y, v.x); }

// Distancia a lo largo del recorrido del punto mas cercano a `p`.
float RouteDistanceOf(const std::vector<glm::vec2>& route, const glm::vec2& p)
{
	float best = 1.0e9f, bestS = 0.0f, walked = 0.0f;
	for (size_t i = 1; i < route.size(); ++i) {
		const glm::vec2 ab = route[i] - route[i - 1];
		const float len = glm::length(ab);
		const float t = len > 1.0e-6f ? std::clamp(glm::dot(p - route[i - 1], ab) / (len * len), 0.0f, 1.0f) : 0.0f;
		const float d = glm::length(route[i - 1] + ab * t - p);
		if (d < best) { best = d; bestS = walked + t * len; }
		walked += len;
	}
	return bestS;
}

} // namespace

glm::vec2 PointAlong(const std::vector<glm::vec2>& route, float distance)
{
	if (route.empty()) return glm::vec2(0.0f);
	float left = std::max(0.0f, distance);
	for (size_t i = 1; i < route.size(); ++i) {
		const float len = glm::length(route[i] - route[i - 1]);
		if (left <= len) return len > 1.0e-6f ? route[i - 1] + (route[i] - route[i - 1]) * (left / len) : route[i];
		left -= len;
	}
	return route.back();
}

float ArrowAngleFor(const glm::vec2& dir, const glm::vec2& normal, const glm::vec2& right)
{
	// En el plano de la senal (visto de frente): derecha = `right`, arriba = hacia el interior de la pared
	// (-normal), de modo que "recto hacia la pared" se dibuja como flecha hacia arriba.
	const float x = glm::dot(dir, right), y = glm::dot(dir, -normal);
	return std::atan2(y, x);
}

PlanResult PlanSigns(const NavMap& map, const std::vector<glm::vec2>& route, const SignOptions& opt)
{
	PlanResult result;
	if (route.size() < 2) return result;

	// Distancia acumulada de cada vertice y puntos de decision.
	std::vector<float> along(route.size(), 0.0f);
	for (size_t i = 1; i < route.size(); ++i) along[i] = along[i - 1] + glm::length(route[i] - route[i - 1]);
	struct Node { glm::vec2 point; glm::vec2 outDir; float s; bool destination; glm::vec2 lookAt; };
	std::vector<Node> nodes;
	const float cosTurn = std::cos(opt.minTurnDegrees * kPi / 180.0f);
	for (size_t i = 1; i + 1 < route.size(); ++i) {
		const glm::vec2 din = glm::normalize(route[i] - route[i - 1]), dout = glm::normalize(route[i + 1] - route[i]);
		glm::vec2 shown = dout;
		if (opt.alongRouteOnly) {
			// Senaletica de laberinto ortogonal: la flecha se lee sobre el eje del pasillo, no en diagonal.
			const glm::vec2 axis = std::abs(dout.x) >= std::abs(dout.y) ? glm::vec2(dout.x < 0 ? -1.0f : 1.0f, 0.0f)
			                                                           : glm::vec2(0.0f, dout.y < 0 ? -1.0f : 1.0f);
			if (glm::dot(axis, dout) > 0.80f) shown = axis;
		}
		if (glm::dot(din, dout) < cosTurn) nodes.push_back({ route[i], shown, along[i], false, route[i] + shown * 1.5f });
	}
	// Puertas que atraviesa el recorrido: la senal queda junto a ella, apuntando al hueco.
	for (const DoorPoint& door : map.doors) {
		float best = 1.0e9f, bestS = 0.0f;
		for (size_t i = 1; i < route.size(); ++i) {
			const glm::vec2 ab = route[i] - route[i - 1];
			const float t = std::clamp(glm::dot(door.position - route[i - 1], ab) / std::max(1.0e-6f, glm::dot(ab, ab)), 0.0f, 1.0f);
			const float d = glm::length(route[i - 1] + ab * t - door.position);
			if (d < best) { best = d; bestS = along[i - 1] + t * glm::length(ab); }
		}
		if (best < 0.7f) {
			glm::vec2 dir = glm::normalize(PointAlong(route, bestS + 0.5f) - PointAlong(route, std::max(0.0f, bestS - 0.5f)));
			if (opt.alongRouteOnly) {
				const glm::vec2 axis = std::abs(dir.x) >= std::abs(dir.y) ? glm::vec2(dir.x < 0 ? -1.0f : 1.0f, 0.0f)
				                                                         : glm::vec2(0.0f, dir.y < 0 ? -1.0f : 1.0f);
				if (glm::dot(axis, dir) > 0.80f) dir = axis;
			}
			nodes.push_back({ door.position, dir, bestS, false, door.position });
		}
	}
	for (const float s : opt.extraNodes) {
		if (s <= 0.5f || s >= along.back() - 0.5f) continue;
		const glm::vec2 p = PointAlong(route, s);
		glm::vec2 dir = glm::normalize(PointAlong(route, s + 0.5f) - PointAlong(route, std::max(0.0f, s - 0.5f)));
		if (opt.alongRouteOnly) {
			const glm::vec2 axis = std::abs(dir.x) >= std::abs(dir.y) ? glm::vec2(dir.x < 0 ? -1.0f : 1.0f, 0.0f)
			                                                         : glm::vec2(0.0f, dir.y < 0 ? -1.0f : 1.0f);
			if (glm::dot(axis, dir) > 0.80f) dir = axis;
		}
		nodes.push_back({ p, dir, s, false, p + dir * 1.5f });
	}
	{
		const glm::vec2 dir = glm::normalize(route.back() - PointAlong(route, std::max(0.0f, along.back() - 1.0f)));
		nodes.push_back({ route.back(), dir, along.back(), true, route.back() });
	}
	std::sort(nodes.begin(), nodes.end(), [](const Node& a, const Node& b) { return a.s < b.s; });

	std::vector<Face> faces;
	for (size_t i = 0; i < map.rects.size(); ++i)
		if (map.rects[i].wallLike && std::string_view(map.rects[i].id).find("laberinto") != std::string_view::npos)
			FacesOf(map.rects[i], static_cast<int>(i), faces);

	const float eye = map.floorZ + opt.height;
	for (size_t ni = 0; ni < nodes.size(); ++ni) {
		const Node& node = nodes[ni];
		const glm::vec2 approach = PointAlong(route, std::max(0.0f, node.s - opt.approachDistance));
		glm::vec2 din = node.point - approach;
		din = glm::length(din) > 1.0e-3f ? glm::normalize(din) : node.outDir;
		bool placed = false;
		float bestScore = -1.0e9f;
		SignPlacement best;
		for (const Face& f : faces) {
			const glm::vec2 ab = f.b - f.a;
			const float len = glm::length(ab);
			if (len < 1.2f) continue;
			const glm::vec2 t = ab / len;
			for (float u = 0.6f; u <= len - 0.6f + 1.0e-4f; u += 0.4f) {
				const glm::vec2 c = f.a + t * u;
				const glm::vec2 toNode = node.point - c;
				const float dNode = glm::length(toNode);
				if (dNode > opt.maxCandidateDistance) continue;
				if (opt.maxNodeDistance > 0.0f && dNode > opt.maxNodeDistance) continue;
				if (glm::dot(f.normal, node.point - c) < 0.3f) continue;       // la pared debe dar al lado del recorrido
				const glm::vec2 front = c + f.normal * 0.7f;
				if (PointInsideAny(map, front, 1.2f, f.rect, 0.0f)) continue;   // mobiliario alto delante
				bool blocked = false;
				for (const DoorPoint& d : map.doors) blocked = blocked || glm::length(d.position - c) < 0.75f;
				for (const AvoidPoint& a : map.avoid) blocked = blocked || glm::length(a.position - c) < a.radius;
				if (blocked) continue;
				// Otra caja de pared (p. ej. la pared vecina de un hueco) no debe solapar el cuadro.
				if (PointInsideAny(map, c + f.normal * (opt.standoff + 0.01f), 0.0f, f.rect, opt.size * 0.6f)) continue;
				const glm::vec2 view = approach - c;
				const float dView = glm::length(view);
				if (dView < 1.2f || dView > 11.0f) continue;
				const float cosView = glm::dot(glm::normalize(view), f.normal);
				if (cosView < opt.minViewCos) continue;                           // se ve demasiado de canto
				if (!Visible(map, approach, c + f.normal * 0.05f, f.rect)) continue;
				const float facing = std::max(0.0f, glm::dot(f.normal, -din));
				// Direccion que enseñaria la flecha desde este punto; una flecha que apunta hacia fuera de la pared
				// (hacia el lector) no se puede dibujar sobre ella y se penaliza.
				const glm::vec2 toLook = node.lookAt - c;
				const glm::vec2 wanted = !opt.alongRouteOnly && (node.destination || glm::length(toLook) < 3.0f) && glm::length(toLook) > 0.2f
					? glm::normalize(toLook) : node.outDir;
				float readerBias = 0.0f;
				if (opt.alongRouteOnly && !node.destination) {
					// El lector esta delante de la senal: debe encontrarla antes (o justo en) el punto de decision.
					const glm::vec2 readerAt = c + f.normal * 0.8f;
					const float sReader = RouteDistanceOf(route, readerAt);
					if (glm::length(PointAlong(route, sReader) - readerAt) > 0.9f) continue;   // fuera del recorrido (callejon)
					if (sReader > node.s + 0.8f || sReader < node.s - 2.6f) continue;
					// Nada solido a 0,9 m por delante de donde se detiene el lector en la direccion que indica la flecha.
					const glm::vec2 stand = c + f.normal * 0.8f;
					bool blocked = false;
					for (const Rect& w : map.rects)
						if (w.wallLike && SegmentHitsRect(w, stand, stand + node.outDir * 0.9f, 0.0f)) { blocked = true; break; }
					if (blocked) continue;
					readerBias = -0.15f * std::abs(node.s - sReader - 2.0f);
				}
				const float outOfWall = std::max(0.0f, glm::dot(wanted, f.normal));
				// Una flecha hacia arriba significa "recto, hacia la pared": solo vale como llegada, no como indicacion de paso.
				if (!node.destination && glm::dot(wanted, -f.normal) > opt.maxIntoWall) continue;
				const float score = 2.2f * facing + 1.0f * cosView - 0.30f * dNode - 0.08f * dView - 3.0f * outOfWall + readerBias;
				if (score > bestScore) {
					bestScore = score;
					best = {};
					best.position = glm::vec3(c + f.normal * opt.standoff, eye);
					best.normal = glm::vec3(f.normal, 0.0f);
					best.right = glm::vec3(Perp(f.normal), 0.0f);   // derecha del observador que mira la pared
					best.destination = node.destination;
					best.variant = static_cast<uint8_t>((static_cast<unsigned>(ni) + static_cast<unsigned>(f.rect)) % 4u);
					best.node = static_cast<int>(ni);
					best.hostRect = f.rect;
					best.distanceToNode = dNode;
					best.routeS = node.s;
					const glm::vec2 right2 = glm::vec2(best.right.x, best.right.y);
					const glm::vec2 look = glm::normalize(node.lookAt - c);
					const glm::vec2 dir = !opt.alongRouteOnly && (node.destination || glm::length(node.lookAt - c) < 3.0f) && glm::length(node.lookAt - c) > 0.2f
						? look : node.outDir;
					best.arrowAngle = ArrowAngleFor(dir, f.normal, right2);
					placed = true;
				}
			}
		}
		if (!placed) { ++result.unplacedNodes; continue; }
		bool tooClose = false;
		for (const SignPlacement& s : result.signs)
			tooClose = tooClose || glm::length(glm::vec2(s.position) - glm::vec2(best.position)) < opt.minSignSpacing;
		if (tooClose && !best.destination) continue;
		result.signs.push_back(best);
	}
	return result;
}

} // namespace game::nav
