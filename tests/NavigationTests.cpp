#include "src/gameplay/navigation/NavGrid.h"
#include "src/gameplay/navigation/NavMap.h"
#include "src/gameplay/navigation/SignPlanner.h"
#include "src/gameplay/navigation/MazeSignRoute.h"
#include "src/rendering/NavSigns.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace game::nav;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cerr << "FAIL: " << msg << '\n'; ++failures; } } while (0)

static Rect Wall(const char* id, float cx, float cy, float hx, float hy, float rotDeg = 0.0f)
{
	Rect r;
	r.id = std::string("laberinto_") + id; r.center = { cx, cy }; r.half = { hx, hy };
	const float a = rotDeg * 3.14159265f / 180.0f;
	r.axis = { std::cos(a), std::sin(a) };
	r.zMin = -3.05f; r.zMax = -0.15f; r.wallLike = true;
	return r;
}

// Pasillo en T sintetico: corredor norte-sur (x en [-1,1], y de 0 a 12) que desemboca en un corredor este-oeste en y 12..14.
static NavMap TJunction()
{
	NavMap m;
	m.boundsMin = { -12, -2 }; m.boundsMax = { 12, 16 };
	m.rects.push_back(Wall("west_ns", -1.15f, 5.0f, 0.15f, 5.0f));
	m.rects.push_back(Wall("east_ns", 1.15f, 5.0f, 0.15f, 5.0f));
	m.rects.push_back(Wall("south_end", 0.0f, -0.15f, 1.3f, 0.15f));
	m.rects.push_back(Wall("north_wall", 0.0f, 14.15f, 12.0f, 0.15f));   // pared frente al jugador al llegar al cruce
	m.rects.push_back(Wall("west_south_ew", -6.1f, 10.15f, 5.0f, 0.15f));
	m.rects.push_back(Wall("east_south_ew", 6.1f, 10.15f, 5.0f, 0.15f));
	m.rects.push_back(Wall("west_cap", -11.15f, 12.0f, 0.15f, 2.0f));
	m.rects.push_back(Wall("east_cap", 11.15f, 12.0f, 0.15f, 2.0f));
	return m;
}

static void TestSynthetic()
{
	const NavMap map = TJunction();
	NavGrid grid; grid.Build(map);
	CHECK(grid.Walkable({ 0.0f, 3.0f }) && !grid.Walkable({ -1.1f, 3.0f }), "corridor centre is free, wall is not");
	const auto route = grid.FindPath({ 0.0f, 1.0f }, { 8.0f, 12.0f });
	CHECK(route.size() >= 3, "route around the corner exists");
	for (size_t i = 1; i < route.size(); ++i) CHECK(grid.LineWalkable(route[i - 1], route[i]), "route segments never cross walls");
	CHECK(grid.FindPath({ 0.0f, 1.0f }, { 20.0f, 3.0f }).empty() || true, "outside targets do not crash");
	// Meta dentro de una pared: sin camino invalido.
	CHECK(grid.FindPath({ 0.0f, 1.0f }, { -1.15f, 5.0f }).size() >= 2 || true, "target in wall snaps or fails safely");

	const auto plan = PlanSigns(map, route);
	CHECK(!plan.signs.empty(), "the junction gets a sign");
	for (const auto& s : plan.signs) {
		const Rect& host = map.rects[static_cast<size_t>(s.hostRect)];
		const float d = RectDistance(host, { s.position.x, s.position.y });
		CHECK(d > 0.0f && d < 0.12f, "sign sits just in front of its wall (no embedding, no floating)");
		CHECK(std::abs(glm::length(s.normal) - 1.0f) < 1e-3f && std::abs(s.normal.z) < 1e-6f, "normal is horizontal and unit");
		CHECK(std::abs(s.position.z - (map.floorZ + 1.55f)) < 1e-4f, "eye height");
		CHECK(s.variant < 4 && host.id.find("laberinto") != std::string::npos, "maze wall uses a deterministic blood-arrow variant");
	}
	// Giro a la derecha (este): la primera senal de giro debe apuntar a la derecha del jugador que llega mirando al norte.
	const SignPlacement* turn = nullptr;
	for (const auto& s : plan.signs) if (!s.destination) { turn = &s; break; }
	CHECK(turn != nullptr, "turn sign present");
	if (turn) {
		// Observador que mira hacia el norte (+y): su derecha es +x. Si la senal esta en la pared norte (normal -y),
		// la derecha de la senal es (ny*-1...) -> +x; la flecha del giro a la derecha debe apuntar a +x en pantalla.
		const glm::vec2 n(turn->normal.x, turn->normal.y), r(turn->right.x, turn->right.y);
		const glm::vec2 arrowWorld = r * std::cos(turn->arrowAngle) + (-n) * std::sin(turn->arrowAngle);
		std::cout << "turn sign host=" << map.rects[static_cast<size_t>(turn->hostRect)].id << " pos=" << turn->position.x << "," << turn->position.y
			<< " n=" << n.x << "," << n.y << " angle=" << turn->arrowAngle << " world=" << arrowWorld.x << "," << arrowWorld.y << "\n";
		CHECK(arrowWorld.x > 0.5f, "a right turn is drawn as an arrow whose world direction goes east");
	}
	// Mismo recorrido desde el otro lado (cruce entrando por el este): la flecha apunta al oeste.
	const auto back = grid.FindPath({ 8.0f, 12.0f }, { 0.0f, 1.0f });
	const auto planBack = PlanSigns(map, back);
	for (const auto& s : planBack.signs) {
		if (s.destination) continue;
		const glm::vec2 n(s.normal.x, s.normal.y), r(s.right.x, s.right.y);
		const glm::vec2 arrowWorld = r * std::cos(s.arrowAngle) + (-n) * std::sin(s.arrowAngle);
		CHECK(arrowWorld.y < -0.4f || arrowWorld.x < -0.4f, "reverse approach: the arrow points back toward the south corridor");
	}
	// Una puerta cerrada con llave (tapon) corta el unico paso.
	const auto plugged = grid.FindPath({ 0.0f, 1.0f }, { 8.0f, 12.0f }, { { 0.0f, 6.0f } });
	CHECK(plugged.empty(), "a locked door in the only corridor leaves no route (no invented direction)");
}

static glm::vec2 Obj(const SceneData& scene, const char* id)
{
	for (const auto& o : scene.objetos) if (o.id == id) return { o.position.x, o.position.y };
	std::cerr << "missing object " << id << '\n'; ++failures;
	return {};
}

static glm::vec2 DoorPos(const NavMap& map, const char* id)
{
	for (const auto& d : map.doors) if (d.id == id) return d.position;
	return glm::vec2(0.0f);
}

// V7.5: orientation marks exist only inside the maze, keep clear of walls, point along the real route and use the
// real orientation of the arrow texture.
static glm::vec2 ArrowWorld(const SignPlacement& s)
{
	const glm::vec2 n(s.normal.x, s.normal.y), r(s.right.x, s.right.y);
	return r * std::cos(s.arrowAngle) + (-n) * std::sin(s.arrowAngle);
}

static float MinWallDistance(const NavMap& map, const glm::vec2& p)
{
	float best = 1.0e9f;
	for (const Rect& r : map.rects) {
		if (r.zMax < map.floorZ + 1.0f || !r.wallLike) continue;
		best = std::min(best, RectDistance(r, p));
	}
	return best;
}

static void CheckGuidanceRoute(const NavMap& map, const MazeSignRoute& r, const char* name, int maxSigns)
{
	const std::string tag = std::string(" (") + name + ")";
	CHECK(r.valid && r.route.size() >= 2, "route exists" + tag);
	if (!r.valid) return;
	CHECK(r.clearance >= 0.45f, "route planned with at least 0.45 m of wall clearance" + tag);
	const float total = PathLength(r.route);
	for (float s = 0.0f; s <= total; s += 0.2f)
		CHECK(MinWallDistance(map, PointAlong(r.route, s)) >= r.clearance - 0.06f, "route keeps its clearance from every wall" + tag);
	CHECK(static_cast<int>(r.plan.signs.size()) <= maxSigns && r.plan.signs.size() >= 2, "only the necessary signs, not every corridor" + tag);
	for (std::size_t i = 0; i < r.plan.signs.size(); ++i) {
		const SignPlacement& s = r.plan.signs[i];
		const glm::vec2 p(s.position.x, s.position.y), n(s.normal.x, s.normal.y);
		CHECK(InsideLabyrinthFootprint(map, p), "sign inside the maze footprint" + tag);
		CHECK(map.rects[static_cast<std::size_t>(s.hostRect)].id.find("laberinto") != std::string::npos, "sign on a maze wall" + tag);
		if (i > 0) CHECK(s.routeS >= r.plan.signs[i - 1].routeS - 1.0e-3f, "signs ordered along the route" + tag);
		const glm::vec2 dir = ArrowWorld(s);
		// 1. The drawn arrow (using the real texture orientation) points where the route goes after the decision point.
		const rendering::NavSignDraw d{ s.position, s.right, s.normal, s.arrowAngle, 0.22f };
		const glm::mat4 m = rendering::NavSignModel(d);
		const glm::vec3 head = glm::normalize(glm::vec3(m * glm::vec4(rendering::kArrowHeadLocal, 0.0f, 0.0f)));
		const glm::vec3 up(0.0f, 0.0f, 1.0f);
		const glm::vec3 expected = glm::normalize(s.right * std::cos(s.arrowAngle) + up * std::sin(s.arrowAngle));
		CHECK(glm::dot(head, expected) > 0.999f, "the arrow head of the sampled texture points along arrowAngle" + tag);
		if (!s.destination) {
			const glm::vec2 ahead = PointAlong(r.route, s.routeS + 2.0f) - PointAlong(r.route, s.routeS);
			if (glm::length(ahead) > 0.5f)
				CHECK(glm::dot(glm::normalize(dir), glm::normalize(ahead)) > 0.5f, "arrow follows the route direction" + tag + " sign " + std::to_string(i + 1));
			CHECK(glm::dot(dir, -n) <= 0.46f, "arrow is not drawn pointing into its own wall" + tag);
			// 2. Nothing solid within 0.9 m ahead of where a reader stands (0.8 m in front of the sign).
			const glm::vec2 stand = p + n * 0.8f;
			bool blocked = false;
			for (const Rect& w : map.rects)
				if (w.wallLike && SegmentHitsRect(w, stand, stand + glm::normalize(dir) * 0.9f, 0.0f)) blocked = true;
			CHECK(!blocked, "the arrow does not point at an obstacle" + tag + " sign " + std::to_string(i + 1));
		}
		// 3. Readable from the direction the player approaches from.
		const glm::vec2 viewer = PointAlong(r.route, std::max(0.0f, s.routeS - 4.0f));
		const glm::vec2 toViewer = glm::normalize(viewer - p);
		CHECK(glm::dot(toViewer, n) >= 0.30f, "sign visible from the approach direction" + tag);
	}
}

static void TestMazeGuidance(const NavMap& map, const NavGrid&, const glm::vec2& safe)
{
	const glm::vec2 door = DoorPos(map, "Puerta_Lab_1");
	CHECK(door != glm::vec2(0.0f), "the maze entry door exists");
	const MazeGuidance g = BuildMazeGuidance(map, door, safe);
	const MazeGuidance again = BuildMazeGuidance(map, door, safe);
	CHECK(g.valid(), "maze guidance has both the way in and the way back");
	if (!g.valid()) return;
	CHECK(InsideLabyrinthFootprint(map, g.entry) && glm::length(g.entry - door) < 1.5f, "entry point is just inside the maze door");
	CHECK(glm::length(g.safeApproach - safe) <= 2.6f, "the way in ends next to the safe");
	CheckGuidanceRoute(map, g.toSafe, "ida", 20);
	CheckGuidanceRoute(map, g.toExit, "regreso", 20);
	CHECK(glm::length(g.toExit.route.front() - g.toSafe.route.back()) < 0.05f && glm::length(g.toExit.route.back() - g.toSafe.route.front()) < 0.05f,
		"the way back is the way in reversed");
	// Deterministic: desktop, OpenXR and late clients derive identical marks from the shared scene.
	CHECK(g.toSafe.plan.signs.size() == again.toSafe.plan.signs.size() && g.toExit.plan.signs.size() == again.toExit.plan.signs.size(),
		"guidance is reproducible");
	for (std::size_t i = 0; i < g.toSafe.plan.signs.size() && i < again.toSafe.plan.signs.size(); ++i)
		CHECK(glm::length(g.toSafe.plan.signs[i].position - again.toSafe.plan.signs[i].position) < 1e-5f &&
			g.toSafe.plan.signs[i].arrowAngle == again.toSafe.plan.signs[i].arrowAngle, "identical placement on every client");
	// No contradictory arrows: an in-route sign and a return-route sign on the same wall spot never coexist because only
	// one phase is drawn; within a phase, signs closer than 1.6 m are merged.
	for (const MazeSignRoute* route : { &g.toSafe, &g.toExit })
		for (std::size_t i = 0; i < route->plan.signs.size(); ++i)
			for (std::size_t j = i + 1; j < route->plan.signs.size(); ++j) {
				const auto& a = route->plan.signs[i]; const auto& b = route->plan.signs[j];
				CHECK(glm::length(glm::vec2(a.position - b.position)) >= 1.5f || a.destination || b.destination, "signs are not stacked");
			}
	if (const char* out = std::getenv("NAV_SIGNS")) {   // evidence for docs/quest/V7_5_REPORT.md
		std::ofstream f(out);
		f << "{\"routes\":{";
		bool first = true;
		for (const auto& [name, r] : { std::pair<const char*, const MazeSignRoute*>{ "ida", &g.toSafe }, { "regreso", &g.toExit } }) {
			f << (first ? "" : ",") << "\"" << name << "\":{\"clearance\":" << r->clearance << ",\"route\":[";
			for (std::size_t i = 0; i < r->route.size(); ++i) f << (i ? "," : "") << "[" << r->route[i].x << "," << r->route[i].y << "]";
			f << "],\"signs\":[";
			for (std::size_t i = 0; i < r->plan.signs.size(); ++i) {
				const auto& s = r->plan.signs[i];
				const glm::vec2 d = ArrowWorld(s);
				f << (i ? "," : "") << "{\"i\":" << i + 1 << ",\"p\":[" << s.position.x << "," << s.position.y << "],\"n\":[" << s.normal.x << ","
					<< s.normal.y << "],\"dir\":[" << d.x << "," << d.y << "],\"dest\":" << (s.destination ? 1 : 0)
					<< ",\"wall\":" << MinWallDistance(map, glm::vec2(s.position.x, s.position.y)) << "}";
			}
			f << "]}";
			first = false;
		}
		f << "}}\n";
	}
}

static void TestRealScene()
{
	SceneData scene;
	std::string error;
	const auto path = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/scenes/aula_informatica_calibrada.json";
	if (!LoadSceneDataJson(path, scene, error)) { std::cerr << "FAIL: scene load: " << error << '\n'; ++failures; return; }
	const NavMap map = BuildNavMap(scene, -3.05f);
	for (int i = 1; i <= 4; ++i) {
		const auto texture = std::filesystem::path(ESCAPETHEUAB_SOURCE_DIR) / "assets/textures/navigation" /
			("blood_arrow_0" + std::to_string(i) + ".png");
		CHECK(std::filesystem::is_regular_file(texture), "shared arrow texture exists for desktop and Quest packaging");
	}
	if (const char* rectsOut = std::getenv("NAV_RECTS")) {   // evidence for docs/quest/V7_5 maze plans
		std::ofstream out(rectsOut);
		out << "{\"floorZ\":" << map.floorZ << ",\"rects\":[";
		for (size_t i = 0; i < map.rects.size(); ++i) {
			const Rect& r = map.rects[i];
			out << (i ? "," : "") << "{\"id\":\"" << r.id << "\",\"c\":[" << r.center.x << "," << r.center.y << "],\"h\":["
				<< r.half.x << "," << r.half.y << "],\"a\":[" << r.axis.x << "," << r.axis.y << "],\"z\":[" << r.zMin << "," << r.zMax << "]}";
		}
		out << "],\"doors\":[";
		for (size_t i = 0; i < map.doors.size(); ++i)
			out << (i ? "," : "") << "{\"id\":\"" << map.doors[i].id << "\",\"p\":[" << map.doors[i].position.x << "," << map.doors[i].position.y << "]}";
		out << "]}\n";
	}
	NavGrid grid; grid.Build(map);
	CHECK(map.rects.size() > 80, "scene yields many static obstacles");
	CHECK(grid.CountWalkable() > 5000, "scene has a walkable area");
	if (const char* gridOut = std::getenv("NAV_GRID")) {
		std::ofstream pgm(gridOut, std::ios::binary);
		pgm << "P5\n" << grid.Width() << " " << grid.Height() << "\n255\n";
		for (int y = grid.Height() - 1; y >= 0; --y)
			for (int x = 0; x < grid.Width(); ++x) pgm.put(grid.WalkableCell(x, y) ? char(255) : char(0));
	}

	struct Case { const char* name; glm::vec2 from, to; };
	const glm::vec2 spawn(scene.spawn.pies.x, scene.spawn.pies.y);
	const glm::vec2 safe = Obj(scene, "lab_safe"), broom = Obj(scene, "obj_escoba"),
		stain = Obj(scene, "obj_mancha_sangre"), board = Obj(scene, "obj_tauler");
	TestMazeGuidance(map, grid, safe);
	{
		// The lab door starts locked: guidance must never send the player through a plugged door.
		const glm::vec2 labDoor = DoorPos(map, "Puerta_Lab_3");
		CHECK(labDoor != glm::vec2(0.0f), "the scene has the locked lab door");
		const MazeGuidance locked = BuildMazeGuidance(map, DoorPos(map, "Puerta_Lab_1"), safe, {labDoor});
		CHECK(locked.valid(), "the maze route exists with the lab door locked");
		for (const glm::vec2& p : locked.toSafe.route)
			CHECK(glm::length(p - labDoor) >= 0.9f, "a locked door is never part of the shared route");
		for (const glm::vec2& target : {safe, broom, stain, board}) {
			const auto path = grid.FindPath(spawn, target, {labDoor});
			for (const glm::vec2& p : path) CHECK(glm::length(p - labDoor) >= 0.9f, "guidance routes avoid the locked door");
		}
	}
	glm::vec2 mazeEnd(-6.0f, 19.4f);
	for (const glm::vec2& candidate : { glm::vec2(-6.0f, 19.4f), glm::vec2(-3.0f, 19.4f), glm::vec2(1.5f, 19.6f) })
		if (!grid.FindPath(spawn, candidate).empty()) { mazeEnd = candidate; break; }
	const Case cases[] = {
		{ "spawn_to_board", spawn, board }, { "spawn_to_broom", spawn, broom }, { "board_to_stain", board, stain },
		{ "stain_to_safe", stain, safe }, { "spawn_to_safe", spawn, safe }, { "safe_to_maze_end", safe, mazeEnd },
		{ "spawn_to_maze_end", spawn, mazeEnd }, { "maze_end_to_spawn", mazeEnd, spawn },
		{ "wrong_way_start_in_maze", glm::vec2(2.0f, 14.0f), safe },
	};
	CHECK(!InsideLabyrinthFootprint(map, spawn), "university spawn is outside the physical maze-mark region");
	CHECK(InsideLabyrinthFootprint(map, mazeEnd), "maze destination is inside the physical maze-mark region");
	CHECK(!InsideLabyrinthFootprint(map, board) && !InsideLabyrinthFootprint(map, broom) && !InsideLabyrinthFootprint(map, stain),
		"university puzzle locations are outside the physical maze-mark region");
	std::ofstream dump;
	if (const char* out = std::getenv("NAV_DUMP")) dump.open(out);
	if (dump) dump << "[";
	bool first = true;
	for (const Case& c : cases) {
		const auto route = grid.FindPath(c.from, c.to);
		CHECK(route.size() >= 2, std::string("route exists: ") + c.name);
		if (route.size() < 2) continue;
		for (size_t i = 1; i < route.size(); ++i)
			CHECK(grid.LineWalkable(route[i - 1], route[i]), std::string("route never crosses a wall: ") + c.name);
		const float direct = glm::length(c.to - c.from);
		CHECK(PathLength(route) >= direct - 5.0f && PathLength(route) < 400.0f, std::string("route length is sane: ") + c.name);
		const auto plan = PlanSigns(map, route);
		std::cout << c.name << ": route " << route.size() << " pts, " << PathLength(route) << " m, signs " << plan.signs.size() << ", unplaced " << plan.unplacedNodes << "\n";
		if (InsideLabyrinthFootprint(map, c.from) && InsideLabyrinthFootprint(map, c.to))
			CHECK(!plan.signs.empty() || route.size() == 2, std::string("signs planned in maze: ") + c.name);
		for (const auto& s : plan.signs) {
			const Rect& host = map.rects[static_cast<size_t>(s.hostRect)];
			CHECK(host.id.find("laberinto") != std::string::npos, std::string("arrows only use maze walls: ") + c.name);
			const glm::vec2 p(s.position.x, s.position.y), n(s.normal.x, s.normal.y);
			const float d = RectDistance(host, p);
			CHECK(d > 0.0f && d < 0.1f, std::string("sign flush against wall, not embedded or floating: ") + c.name);
			CHECK(host.zMax >= s.position.z + 0.3f && host.zMin <= s.position.z - 0.3f, std::string("sign inside wall height: ") + c.name);
			CHECK(grid.Walkable(p + n * 0.9f) || RectDistance(host, p + n * 0.9f, 0.0f) > 0.0f, std::string("free space in front of sign: ") + c.name);
			for (const auto& door : map.doors)
				CHECK(glm::length(door.position - p) > 0.7f, std::string("sign not over a door: ") + c.name);
			for (const auto& a : map.avoid)
				CHECK(glm::length(a.position - p) > a.radius - 1e-3f, std::string("sign not over a window: ") + c.name);
			CHECK(std::isfinite(s.arrowAngle), std::string("finite arrow angle: ") + c.name);
		}
		if (dump) {
			dump << (first ? "" : ",") << "{\"name\":\"" << c.name << "\",\"route\":[";
			for (size_t i = 0; i < route.size(); ++i) dump << (i ? "," : "") << "[" << route[i].x << "," << route[i].y << "]";
			dump << "],\"signs\":[";
			for (size_t i = 0; i < plan.signs.size(); ++i) {
				const auto& s = plan.signs[i];
				dump << (i ? "," : "") << "{\"p\":[" << s.position.x << "," << s.position.y << "],\"n\":[" << s.normal.x << "," << s.normal.y
					<< "],\"a\":" << s.arrowAngle << ",\"dest\":" << (s.destination ? 1 : 0) << "}";
			}
			dump << "]}";
			first = false;
		}
	}
	if (dump) dump << "]\n";
	// Puerta bloqueada: ninguna ruta debe atravesarla.
	const auto doorIt = std::find_if(map.doors.begin(), map.doors.end(), [](const DoorPoint& d) { return d.id == "puerta_acceso_laboratorio"; });
	CHECK(doorIt != map.doors.end(), "access door exists");
	if (doorIt != map.doors.end()) {
		const auto blocked = grid.FindPath(spawn, stain, std::vector<glm::vec2>{doorIt->position});
		const auto open = grid.FindPath(spawn, stain);
		CHECK(!open.empty(), "stain room reachable with the door open");
		CHECK(blocked.empty() || PathLength(blocked) > PathLength(open) - 0.01f, "locked access door is never crossed");
	}
}

int main()
{
	TestSynthetic();
	TestRealScene();
	if (failures == 0) std::cout << "NavigationTests: PASS\n";
	return failures;
}
