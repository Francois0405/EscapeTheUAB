#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/VrState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/RenderState.h"
#include "src/app/adapters/NavigationAdapters.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/gameplay/navigation/NavGrid.h"
#include "src/gameplay/navigation/NavMap.h"
#include "src/gameplay/navigation/SignPlanner.h"
#include "src/gameplay/navigation/MazeSignRoute.h"
#include "src/rendering/NavSigns.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
	using namespace game::nav;

	NavMap navMap;
	NavGrid navGrid;
	MazeGuidance sharedMazeGuidance;
	bool navReady = false;

	struct Guide
	{
		std::string key;                 // destino actual (cambia -> recalcular)
		glm::vec2 target{0.0f};
		std::vector<glm::vec2> route;
		PlanResult plan;
		std::vector<float> fade;         // opacidad por senal (aparicion y desaparicion progresivas)
		glm::vec2 computedFrom{0.0f};
		double lastAttempt = -100.0;
		bool valid = false;
		size_t plugCount = 0;            // puertas bloqueadas cuando se calculo la ruta
	} guide;

	double navTime = 0.0;
	double helpUntil = 0.0;
	std::string debugDestination;

	const SceneObject* FindObject(const char* id)
	{
		for (const SceneObject& o : sceneObjects) if (o.id == id) return &o;
		return nullptr;
	}

	// Doors that still need their key are impassable for guidance: the route plans around them.
	std::vector<glm::vec2> LockedDoorPlugs()
	{
		std::vector<glm::vec2> plugs;
		for (const DoorPoint& door : navMap.doors)
			if (gameplayDoorLocked(door.id)) plugs.push_back(door.position);
		return plugs;
	}

	// Distancia de un punto a la polilinea y posicion proyectada a lo largo de ella.
	float Project(const std::vector<glm::vec2>& route, const glm::vec2& p, float& along)
	{
		float best = 1.0e9f, walked = 0.0f;
		along = 0.0f;
		for (size_t i = 1; i < route.size(); ++i) {
			const glm::vec2 ab = route[i] - route[i - 1];
			const float len = glm::length(ab);
			const float t = len > 1.0e-6f ? std::clamp(glm::dot(p - route[i - 1], ab) / (len * len), 0.0f, 1.0f) : 0.0f;
			const float d = glm::length(route[i - 1] + ab * t - p);
			if (d < best) { best = d; along = walked + t * len; }
			walked += len;
		}
		return best;
	}

	// Destino segun la mision actual. Devuelve false si no hay un destino que mostrar (no se inventa ninguno).
	bool CurrentDestination(std::string& key, glm::vec2& target)
	{
		const auto at = [&](const char* id, const char* k) {
			const SceneObject* o = FindObject(id);
			if (!o) return false;
			key = k; target = glm::vec2(o->position.x, o->position.y);
			return true;
		};
		if (debugDestination.rfind("pos:", 0) == 0) {   // "pos:X,Y": destino por coordenadas (pruebas)
			float x = 0.0f, y = 0.0f;
			if (std::sscanf(debugDestination.c_str() + 4, "%f,%f", &x, &y) != 2) return false;
			key = debugDestination; target = glm::vec2(x, y);
			return true;
		}
		if (!debugDestination.empty()) return at(debugDestination.c_str(), debugDestination.c_str());
		const auto snapshot = gameplayObjectives();
		const auto rows = game::objectives::Build(snapshot);
		if (!snapshot.enabled || snapshot.cinematic || rows.current >= rows.count) return false;
		switch (rows.items[rows.current].id) {
		case game::objectives::Id::Pieces:   // misma guia al tablero; las piezas no se senalan
		case game::objectives::Id::Puzzle:
			return at("obj_tauler", "puzzle1.board");
		case game::objectives::Id::Key:
			return at("obj_llave_puzle1", "puzzle1.key");
		case game::objectives::Id::Chemical:
			return at("obj_plantaPuzle2", "puzzle2.bench");
		case game::objectives::Id::Keycard:
			return at("obj_keycard", "puzzle2.card");
		case game::objectives::Id::Broom:
			return at("obj_escoba", "puzzle3.broom");
		case game::objectives::Id::Stain:
			return at("obj_mancha_sangre", "puzzle3.stain");
		case game::objectives::Id::Code:
			return at("lab_safe", "puzzle3.safe");
		default:
			// Movil, movimiento, puertas y salida: o ya tienen su propio marcador o el destino aun no esta definido por
			// la historia (docs/FIN_DE_PARTIDA.md). Sin destino no hay flechas.
			return false;
		}
	}

	bool NavigationAllowed()
	{
		return navReady && currentGameState == GAME_STATE_PLAYING && !sceneEditor.IsEnabled() &&
			!stereoTestMode && physicsWorld.HasPlayerBody();
	}

	// Before the glass of water is taken the marks lead to the safe; afterwards only to the way out. Never both.
	MazePhase currentMazePhase()
	{
		return broomPuzzle && broomPuzzle->vasoGuardado() ? MazePhase::ToExit : MazePhase::ToSafe;
	}

	const char* PhaseKey(MazePhase phase) { return phase == MazePhase::ToSafe ? "shared-maze-route-in" : "shared-maze-route-out"; }

	void UseGuidanceRoute(MazePhase phase)
	{
		guide = Guide{};
		const MazeSignRoute& route = phase == MazePhase::ToSafe ? sharedMazeGuidance.toSafe : sharedMazeGuidance.toExit;
		if (!route.valid) return;
		guide.key = PhaseKey(phase);
		guide.target = route.destination;
		guide.route = route.route;
		guide.plan = route.plan;
		guide.valid = true;
		guide.fade.assign(guide.plan.signs.size(), 0.0f);
	}

	void ClearSigns()
	{
		rendering::SetNavSigns({});
		std::fill(guide.fade.begin(), guide.fade.end(), 0.0f);
	}
}

void resetNavigation()
{
	navReady = false;
	ClearSigns();
	if (sceneObjects.empty()) return;
	const float floorZ = sceneAnimatedData.empty() ? -3.05f : sceneAnimatedData.front().position.z;
	navMap = BuildNavMap(sceneObjects, sceneAnimatedData, floorZ);
	navGrid.Build(navMap);
	navReady = navGrid.Valid() && navGrid.CountWalkable() > 1000;
	guide = Guide{};
	sharedMazeGuidance = {};
	if (navReady) {
		const SceneObject* safe = FindObject("lab_safe");
		glm::vec2 door(0.0f);
		for (const DoorPoint& d : navMap.doors) if (d.id == "Puerta_Lab_1") door = d.position;
		// The safe position is read from the live scene so a hand-placed safe is respected. Doors are not plugged: the
		// player is already inside the maze when the marks matter.
		if (safe && door != glm::vec2(0.0f))
			sharedMazeGuidance = BuildMazeGuidance(navMap, door, glm::vec2(safe->position.x, safe->position.y));
		UseGuidanceRoute(currentMazePhase());
	}
}

void requestNavigationHelp() { helpUntil = navTime + 45.0; }

void setNavigationDebugDestination(const std::string& objectId)
{
	debugDestination = objectId;
	guide.key.clear();
}

int navigationActiveSignCount()
{
	int n = 0;
	for (float f : guide.fade) n += f > 0.05f ? 1 : 0;
	return n;
}

bool navigationHasRoute() { return guide.valid && guide.route.size() >= 2; }

void updateNavigation(float delta, bool gameplayActive)
{
	navTime += static_cast<double>(delta);
	const int level = retroSettings.navAssist;
	const bool showArrows = (level >= 2 || navTime < helpUntil || !debugDestination.empty());
	// Narrativa: las flechas son de Hirity; sin haberlo descubierto no se activa nada que revele su existencia.
	const bool narrative = hiritiAnimator.IsDiscovered() || !debugDestination.empty();
	if (!(gameplayActive || !debugDestination.empty()) || !showArrows || !narrative || !NavigationAllowed()) {
		ClearSigns();
		return;
	}
	const bool debugRoute = !debugDestination.empty();
	if (debugRoute) {
		std::string key;
		glm::vec2 target;
		if (!CurrentDestination(key, target) || !InsideLabyrinthFootprint(navMap, target)) { ClearSigns(); return; }
		bool recompute = key != guide.key || LockedDoorPlugs().size() != guide.plugCount;
		if (!recompute && guide.valid) {
			float ignored = 0.0f;
			const glm::vec2 currentFeet(physicsWorld.PlayerFeetPosition());
			if (Project(guide.route, currentFeet, ignored) > 1.6f || glm::length(currentFeet - guide.computedFrom) > 40.0f) recompute = true;
		}
		if (!recompute && !guide.valid && navTime - guide.lastAttempt > 2.0) recompute = true;
		if (recompute && navTime - guide.lastAttempt > 0.4) {
			guide.lastAttempt = navTime;
			guide.key = key; guide.target = target; guide.computedFrom = glm::vec2(physicsWorld.PlayerFeetPosition());
			const auto plugs = LockedDoorPlugs();
			guide.plugCount = plugs.size();
			guide.route = navGrid.FindPath(guide.computedFrom, target, plugs);
			SignOptions options; options.height = 1.40f; options.standoff = 0.018f; options.size = 0.22f;
			guide.plan = guide.route.size() >= 2 ? PlanSigns(navMap, guide.route, options) : PlanResult{};
			guide.valid = guide.route.size() >= 2;
			guide.fade.assign(guide.plan.signs.size(), 0.0f);
		}
	} else if (guide.key != PhaseKey(currentMazePhase())) {
		UseGuidanceRoute(currentMazePhase());
	}
	const glm::vec3 feet = physicsWorld.PlayerFeetPosition();
	const glm::vec2 here(feet.x, feet.y);
	// Positions and orientation come from one route computed from the shared scene at load.
	// Only the local reveal window changes, so co-op clients do not create different graffiti.
	if (!InsideLabyrinthFootprint(navMap, here) || !guide.valid) {
		ClearSigns();
		return;
	}
	if (debugRoute && guide.route.size() < 2) { ClearSigns(); return; }

	float along = 0.0f;
	Project(guide.route, here, along);
	const float total = PathLength(guide.route);
	// Cuando se llega (a menos de 2.5 m del final) las senales se apagan.
	const bool arrived = total - along < 2.5f;
	std::vector<rendering::NavSignDraw> draws;
	for (size_t i = 0; i < guide.plan.signs.size(); ++i) {
		const SignPlacement& s = guide.plan.signs[i];
		const float ahead = s.routeS - along;
		// Solo los dos o tres siguientes puntos de decision: aparecen al acercarse y se apagan una vez superados.
		const bool wanted = !arrived && ahead > -1.0f && ahead < 18.0f;
		float& f = guide.fade[i];
		f = std::clamp(f + (wanted ? 1.0f : -1.0f) * delta * 1.8f, 0.0f, 1.0f);
		if (f < 0.02f) continue;
		rendering::NavSignDraw d;
		d.position = s.position;
		d.right = s.right;
		d.normal = s.normal;
		d.arrowAngle = s.arrowAngle;
		d.halfSize = 0.18f + 0.03f * static_cast<float>(s.variant);
		d.destination = s.destination;
		d.variant = s.variant;
		const float pulse = 0.88f + 0.12f * static_cast<float>(std::sin(navTime * 2.2));   // pulsacion suave, sin parpadeo
		d.opacity = f * pulse;
		draws.push_back(d);
	}
	rendering::SetNavSigns(std::move(draws));
}
