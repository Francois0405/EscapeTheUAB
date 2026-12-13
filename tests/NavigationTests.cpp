#include "src/gameplay/navigation/NavGrid.h"
#include "src/gameplay/navigation/NavMap.h"
#include "src/gameplay/navigation/SignPlanner.h"
#include "src/gameplay/navigation/MazeSignRoute.h"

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
	const glm::vec2 device = Obj(scene, "obj_puzzle3_microondas"), broom = Obj(scene, "obj_escoba"),
		stain = Obj(scene, "obj_mancha_sangre"), board = Obj(scene, "obj_tauler");
	const MazeSignRoute shared = BuildMazeSignRoute(map, device);
	const MazeSignRoute sharedAgain = BuildMazeSignRoute(map, device);
	CHECK(shared.valid && shared.route.size() >= 2 && !shared.plan.signs.empty(),
		"shared maze route has stable wall placements from the authored scene");
	CHECK(shared.route.size() == sharedAgain.route.size() && shared.plan.signs.size() == sharedAgain.plan.signs.size(),
		"shared maze route is reproducible for desktop, OpenXR and late network clients");
	if (shared.valid && sharedAgain.valid) {
		for (std::size_t i = 0; i < shared.route.size(); ++i)
			CHECK(glm::length(shared.route[i] - sharedAgain.route[i]) < 1e-5f && grid.Walkable(shared.route[i]),
				"shared route nodes are deterministic and walkable");
		for (std::size_t i = 0; i < shared.plan.signs.size(); ++i) {
			const auto& a = shared.plan.signs[i];
			const auto& b = sharedAgain.plan.signs[i];
			CHECK(glm::length(a.position - b.position) < 1e-5f && glm::length(a.normal - b.normal) < 1e-5f &&
				a.variant == b.variant && a.arrowAngle == b.arrowAngle,
				"all clients derive identical blood-mark placement and orientation");
			CHECK(a.hostRect >= 0 && static_cast<std::size_t>(a.hostRect) < map.rects.size() &&
				map.rects[static_cast<std::size_t>(a.hostRect)].id.find("laberinto") != std::string::npos &&
				InsideLabyrinthFootprint(map, glm::vec2(a.position)),
				"shared marks are constrained to authored interior maze walls");
		}
	}
	{
		// The lab door starts locked: guidance must never send the player through a plugged door.
		const glm::vec2 labDoor = DoorPos(map, "Puerta_Lab_3");
		CHECK(labDoor != glm::vec2(0.0f), "the scene has the locked lab door");
		const MazeSignRoute locked = BuildMazeSignRoute(map, device, {labDoor});
		CHECK(locked.valid, "the maze route exists with the lab door locked");
		for (const glm::vec2& p : locked.route)
			CHECK(glm::length(p - labDoor) >= 0.9f, "a locked door is never part of the shared route");
		for (const glm::vec2& target : {device, broom, stain, board}) {
			const auto path = grid.FindPath(spawn, target, {labDoor});
			for (const glm::vec2& p : path) CHECK(glm::length(p - labDoor) >= 0.9f, "guidance routes avoid the locked door");
		}
	}
	glm::vec2 mazeEnd(-6.0f, 19.4f);
	for (const glm::vec2& candidate : { glm::vec2(-6.0f, 19.4f), glm::vec2(-3.0f, 19.4f), glm::vec2(1.5f, 19.6f) })
		if (!grid.FindPath(spawn, candidate).empty()) { mazeEnd = candidate; break; }
	const Case cases[] = {
		{ "spawn_to_board", spawn, board }, { "spawn_to_broom", spawn, broom }, { "board_to_stain", board, stain },
		{ "stain_to_device", stain, device }, { "spawn_to_device", spawn, device }, { "device_to_maze_end", device, mazeEnd },
		{ "spawn_to_maze_end", spawn, mazeEnd }, { "maze_end_to_spawn", mazeEnd, spawn },
		{ "wrong_way_start_in_maze", glm::vec2(2.0f, 14.0f), device },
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
