#include "src/ui/RuntimeUiLogic.h"
#include "src/gameplay/interaction/DesktopObjectives.h"
#include <limits>
#include "src/ui/StatusBar.h"
#include "src/gameplay/interaction/Tutorial.h"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace
{
	int failures = 0;

	void Check(bool condition, const char* what)
	{
		if (condition) return;
		std::cerr << "FAIL: " << what << '\n';
		++failures;
	}

	bool Contains(const std::string& text, const std::string& part)
	{
		return text.find(part) != std::string::npos;
	}

	runtimeui::StatusBarState BaseState()
	{
		runtimeui::StatusBarState state{};
		state.projection = PERSPECT;
		state.camera = CAM_ESFERICA;
		state.object = CUB;
		state.polarAxis = POLARZ;
		state.sphericalView = { 10.0, 0.0, 0.0 };
		state.geodeView = { 5.0, 0.0, 0.0 };
		state.navigationOrigin = { 3.0, 4.0, 0.0, 1.0 };
		return state;
	}

	// Golden text follows Barra_Estat in EntornVGI/main.cpp at 852920c (lines 3112-3320). A static diff of
	// that body against FormatStatusBar differs only in fprintf(stderr, ...) -> Append(output, ...)
	// and one trailing blank line, so every literal, space and format is the original one.
	void TestStatusBar()
	{
		auto state = BaseState();
		Check(runtimeui::FormatStatusBar(state) ==
			"R=: 10.000000 a=: 0.000000 \xC3\x9F=: 0.000000  "
			"PVx= 10.000000 PVy= 0.000000 PVz= 0.000000 \n"
			"FONS     0.000000 0.000000 0.000000 \n"
			"           \n", "spherical camera full output");

		state.projection = CAP;
		Check(Contains(runtimeui::FormatStatusBar(state), "R=:         a=:        "), "no projection blanks");
		state.projection = ORTO;
		Check(Contains(runtimeui::FormatStatusBar(state), "R=:  ORTO    a=: ORTO   "), "orthographic labels");

		state = BaseState();
		state.camera = CAM_NAVEGA;
		Check(Contains(runtimeui::FormatStatusBar(state), "R=:  NAV   "), "navigation label");
		Check(Contains(runtimeui::FormatStatusBar(state), "PVx= 3.000000 PVy= 4.000000"), "navigation origin");

		state = BaseState();
		state.camera = CAM_GEODE;
		Check(Contains(runtimeui::FormatStatusBar(state), "PVx= 6.000000"), "geode adds the view direction");

		state = BaseState();
		state.polarAxis = POLARY;
		Check(Contains(runtimeui::FormatStatusBar(state), "PVx= 0.000000 PVy= 0.000000 PVz= 10.000000"), "POLARY axes");
		state.polarAxis = POLARX;
		Check(Contains(runtimeui::FormatStatusBar(state), "PVx= 0.000000 PVy= 10.000000 PVz= 0.000000"), "POLARX axes");

		state = BaseState();
		state.pan = true;
		state.panTranslation = { 1.0, 2.0, 3.0, 0.0 };
		Check(Contains(runtimeui::FormatStatusBar(state), "PVx= 1.000000 PVy= 2.000000 PVz= 3.000000 \nPAN "), "pan values");

		state = BaseState();
		state.transformMode = true;
		state.scale = true;
		state.transform.VScal = { 2.0, 3.0, 4.0, 0.0 };
		// The third component has always repeated X; the extraction keeps that output.
		Check(Contains(runtimeui::FormatStatusBar(state), "ESC  2.000000 3.000000 2.000000 \n"), "scale values");

		state = BaseState();
		state.backgroundRed = state.backgroundBlue = true;
		state.objectColorMode = true;
		state.objectColor = { 0.5, 0.25, 1.0, 1.0 };
		Check(Contains(runtimeui::FormatStatusBar(state), "OBJ   R   B  0.500000 0.250000 1.000000 \n"), "object colour");

		state = BaseState();
		state.fileName = "escena.obj";
		state.object = O_FRACTAL;
		state.fractalStep = 7;
		const std::string fractal = runtimeui::FormatStatusBar(state);
		Check(fractal.rfind("Fitxer: escena.obj \n", 0) == 0, "file name line");
		Check(Contains(fractal, "Pas= 7 \n"), "fractal step");
	}

	void TestNetworkStartRequest()
	{
		netgame::NetworkConfig config;
		std::string error;
		Check(runtimeui::BuildNetworkStartRequest(1, "", "ignored", 27015, config, error) &&
			config.rol == net::Role::Host && config.puerto == 27015 && config.nombre == "jugador" && error.empty(),
			"host request with default name");

		config = {};
		Check(runtimeui::BuildNetworkStartRequest(2, "ana", "192.168.1.20", 4000, config, error) &&
			config.rol == net::Role::Client && config.host == "192.168.1.20" && config.puerto == 4000 && config.nombre == "ana",
			"client request");

		config = {};
		Check(!runtimeui::BuildNetworkStartRequest(1, "ana", "", 70000, config, error) &&
			error == "Puerto fuera de rango: usa un valor entre 1 y 65535.", "port out of range");

		config = {};
		error.clear();
		Check(!runtimeui::BuildNetworkStartRequest(2, "ana", "999.1.1.1", 4000, config, error) && !error.empty(),
			"invalid client address");
	}

	struct Row
	{
		std::string id;
		bool sujeto = false;
		bool activo = false;
	};

	void TestDynamicRows()
	{
		std::vector<Row> rows{ {"c"}, {"b", false, true}, {"z", true, false}, {"a"} };
		runtimeui::OrderAndLimitDynamicRows(rows);
		Check(rows.size() == 4 && rows[0].id == "z" && rows[1].id == "b" && rows[2].id == "a" && rows[3].id == "c",
			"held, active, then id");

		rows.assign(12, Row{ "x" });
		runtimeui::OrderAndLimitDynamicRows(rows);
		Check(rows.size() == 8, "table limited to 8 rows");

		Check(std::string(runtimeui::HiritiFollowStatus(true, true, true)) == " | Hiriti: seguimiento autoritativo desconocido (host)", "client status");
		Check(std::string(runtimeui::HiritiFollowStatus(false, false, true)) == " | Hiriti: seguimiento local inactivo", "inactive status");
		Check(std::string(runtimeui::HiritiFollowStatus(false, true, true)) == " | Hiriti: seguimiento local suspendido", "suspended status");
		Check(std::string(runtimeui::HiritiFollowStatus(false, true, false)) == " | Hiriti: seguimiento local elegible", "eligible status");
	}
}

// Reticula y anillo de carga: visibilidad, progreso, lanzamiento y cancelacion.
void TestReticle()
{
	using runtimeui::EvaluateReticle;
	Check(!EvaluateReticle(false, false, true, true, 1.0f, true, true, 0.5f).reticle, "hidden outside desktop gameplay");
	Check(!EvaluateReticle(true, true, true, true, 1.0f, true, true, 0.5f).reticle, "hidden while ImGui captures input");
	const auto libre = EvaluateReticle(true, false, false, false, 0.0f, true, true, 1.0f);
	Check(libre.reticle && libre.stamina && !libre.throwScale, "square and stamina arc without object");
	const auto clasico = EvaluateReticle(true, false, true, true, 0.625f, false, true, 0.5f);
	Check(clasico.reticle && !clasico.stamina && clasico.classicCharge && !clasico.throwScale,
		"classic mode retains the old charge blocks without duplicating retro indicators");
	const auto media = EvaluateReticle(true, false, true, true, 0.625f, true, true, 0.5f);
	Check(media.stamina && media.staminaFraction == 0.5f && media.throwScale && media.throwFraction == 0.5f,
		"stamina and throw progress are independent and each half full");
	const auto cargaInicial = EvaluateReticle(true, false, true, true, 0.0f, true, false, 1.0f);
	Check(cargaInicial.throwScale && cargaInicial.throwFraction == 0.0f && !cargaInicial.stamina, "valid charge is visible at zero and independent of stamina");
	const auto cargaCancelada = EvaluateReticle(true, false, true, false, 0.5f, true, true, 0.75f);
	Check(!cargaCancelada.throwScale && cargaCancelada.stamina,
		"cancelled charge hides its scale immediately without changing stamina");
	const auto completa = EvaluateReticle(true, false, true, true, 5.0f, true, true, 0.0f);
	Check(completa.throwScale && completa.throwFraction == 1.0f && completa.stamina, "full throw is clamped while empty stamina stays visible");
	Check(!EvaluateReticle(true, false, false, true, 1.0f, true, true, 1.0f).throwScale, "losing the object removes the scale");
	Check(!EvaluateReticle(false, false, true, true, 0.5f, true, true, 1.0f).reticle, "gameplay visibility gate remains active");
	Check(game::interaction::kMaxThrowChargeSeconds == 1.25f && game::interaction::ThrowSpeed(0.0f) == 3.0f &&
		game::interaction::ThrowSpeed(1.0f) == 15.0f, "throw timing and speeds are unchanged");
}

void TestStaminaArcAndThrowScale()
{
	using namespace runtimeui;
	const auto& cells = StaminaArcCells();
	Check(cells.size() > 100 && cells.size() < 180, "23-cell stamina arc has expected compact geometry");
	Check(StaminaLitCells(0.0f) == 0 && StaminaLitCells(0.25f) <= StaminaLitCells(0.5f) &&
		StaminaLitCells(0.5f) <= StaminaLitCells(0.75f) && StaminaLitCells(0.75f) <= StaminaLitCells(1.0f) &&
		StaminaLitCells(1.0f) == static_cast<int>(cells.size()), "stamina arc fill is monotonic and full at max");
	bool ordered = true;
	float previous = -1.0f;
	for (const Cell c : cells)
	{
		const float angle = CellAngle(c);
		ordered = ordered && angle >= previous;
		previous = angle;
	}
	Check(ordered, "stamina arc cells follow one stable clockwise angular order");
	const ThrowScalePoint start = ThrowScalePosition(0.0f, 10.0f);
	const ThrowScalePoint middle = ThrowScalePosition(0.5f, 10.0f);
	const ThrowScalePoint end = ThrowScalePosition(1.0f, 10.0f);
	Check(std::abs(start.x + 10.0f) < 0.001f && std::abs(start.y) < 0.001f &&
		std::abs(middle.x + 7.071f) < 0.01f && std::abs(middle.y + 7.071f) < 0.01f &&
		std::abs(end.x) < 0.001f && std::abs(end.y + 10.0f) < 0.001f, "throw indicator moves smoothly from horizontal through diagonal to vertical");
	const auto p25 = ThrowScalePosition(0.25f, 10.0f), p75 = ThrowScalePosition(0.75f, 10.0f);
	Check(p25.x < p75.x && p25.y > p75.y, "throw marker advances monotonically along the angular scale");
	Check(kThrowScaleRadiusUnits > kStaminaArcOuterRadius + 4.0f,
		"angular scale remains outside the stamina arc and its marker bounds");
	Check(ShouldShowPickupNotice(true, true, false) && !ShouldShowPickupNotice(false, true, false) &&
		!ShouldShowPickupNotice(true, true, true) && !ShouldShowPickupNotice(true, false, false),
		"pickup notice only arms on a newly recognized held state during visible gameplay HUD");
	Check(SubtitleBottomRatio(true) < SubtitleBottomRatio(false), "subtitles move up when object HUD needs lower-right space");
}

// Anillo de bloques: geometria en rejilla, sentido horario y progreso por cuartos.
void TestChargeBlocks()
{
	using namespace runtimeui;
	static_assert(kChargeSegments >= 16 && kChargeSegments <= 24 && kChargeSegments % 4 == 0);
	Check(LitChargeSegments(0.0f, false) == 0, "no blocks before charging");
	Check(LitChargeSegments(0.25f, false) == 5 && LitChargeSegments(0.5f, false) == 10 &&
		LitChargeSegments(0.75f, false) == 15, "quarters light whole quadrants");
	Check(LitChargeSegments(0.999f, false) == kChargeSegments - 1, "last block waits for full charge");
	Check(LitChargeSegments(1.0f, true) == kChargeSegments, "full ring");

	Check(ChargeSegmentCell(0).x == 0 && ChargeSegmentCell(0).y == -kChargeRadiusCells, "starts at the top");
	Check(ChargeSegmentCell(5).x == kChargeRadiusCells && ChargeSegmentCell(5).y == 0, "quarter is on the right");
	Check(ChargeSegmentCell(10).x == 0 && ChargeSegmentCell(10).y == kChargeRadiusCells, "half is at the bottom");
	Check(ChargeSegmentCell(15).x == -kChargeRadiusCells && ChargeSegmentCell(15).y == 0, "three quarters on the left");
	float anterior = -1.0f;
	bool horario = true, separados = true;
	for (int i = 0; i < kChargeSegments; ++i)
	{
		const Cell c = ChargeSegmentCell(i);
		float angulo = std::atan2(static_cast<float>(c.x), static_cast<float>(-c.y));
		if (angulo < 0.0f) angulo += 6.2831853f;
		horario = horario && angulo > anterior;
		anterior = angulo;
		for (int j = 0; j < i; ++j)
			separados = separados && (ChargeSegmentCell(j).x != c.x || ChargeSegmentCell(j).y != c.y);
	}
	Check(horario, "blocks advance clockwise");
	Check(separados, "blocks never overlap");
	Check(ChargeCellPixels(1.0f, 1.0f) == 4 && ChargeCellPixels(1.5f, 1.0f) == 6 &&
		ChargeCellPixels(1.0f, 2.0f) == 8 && ChargeCellPixels(0.1f, 1.0f) == 2, "block size follows DPI in whole pixels");
}


static bool TestDesktopObjectives()
{
    using namespace game::objectives;
#define OBJECTIVE_REQUIRE(x) do { if (!(x)) { std::cerr << "FAIL: desktop objectives: " << #x << '\n'; return false; } } while (false)
    Snapshot s; OBJECTIVE_REQUIRE(Build(s).count == 0);
    s.enabled = true; s.phoneRequired = true; s.puzzleAvailable = true;
    auto r = Build(s); OBJECTIVE_REQUIRE(r.count == 5 && r.current == 0 && r.mask == 0);
    Notices n; n.Update(s,r,1.0); OBJECTIVE_REQUIRE(n.Label(1.0)==nullptr);
    s.phoneCollected = true; r = Build(s); OBJECTIVE_REQUIRE(r.current == 1 && r.items[0].done);
    n.Update(s,r,2.0); OBJECTIVE_REQUIRE(n.Label(2.0) && !n.Label(5.0));
    n.Update(s,r,7.0); OBJECTIVE_REQUIRE(!n.Label(7.0));
    s.moved = true; s.doorOpened = true; r = Build(s);
    OBJECTIVE_REQUIRE(r.current == 3 && !r.items[3].done && !r.items[4].done);
    s.puzzleSolved = true; r = Build(s); OBJECTIVE_REQUIRE(r.current == 4 && r.items[3].done);
    s.keyCollected = true; r = Build(s); OBJECTIVE_REQUIRE(r.current == kMaxRows && r.items[4].done);
    s.escaped = true; r = Build(s); OBJECTIVE_REQUIRE(r.current == kMaxRows && r.mask == 63);
    n.Update(s,r,8.0); OBJECTIVE_REQUIRE(n.Label(8.0));
    ++s.generation; s.phoneCollected = false; s.moved = false; s.doorOpened = false;
    s.puzzleSolved = false; s.keyCollected = false; s.escaped = false;
    r = Build(s); n.Update(s,r,9.0); OBJECTIVE_REQUIRE(!n.Label(9.0) && r.current == 0);
    s.phoneRequired=false; r=Build(s); OBJECTIVE_REQUIRE(r.count==4 && r.items[0].id==Id::Move);
    s.enabled=false; n.Update(s,Build(s),10.0); OBJECTIVE_REQUIRE(!n.Label(10.0));
    {
        // Chemistry sits between the key and the broom, and every row fits.
        Snapshot c; c.enabled = true; c.phoneRequired = c.phoneCollected = c.moved = c.doorOpened = true;
        c.puzzleAvailable = c.puzzleSolved = c.keyCollected = true; c.hiddenPieces = c.foundPieces = 2;
        c.chemistryAvailable = true;
        auto q = Build(c); OBJECTIVE_REQUIRE(q.items[q.current].id == Id::Chemical);
        c.chemistrySolved = true; q = Build(c); OBJECTIVE_REQUIRE(q.items[q.current].id == Id::Keycard);
        c.keycardCollected = true; c.broomAvailable = true; q = Build(c);
        OBJECTIVE_REQUIRE(q.items[q.current].id == Id::Broom);
        c.stainCleaned = true; c.escapeAvailable = true; q = Build(c);
        OBJECTIVE_REQUIRE(q.count == kMaxRows && q.items[q.count - 1].id == Id::Escape);
    }
    const auto a=ProjectPhone(0,0,0,1); OBJECTIVE_REQUIRE(a.active && a.visible && a.x==0.5f && a.y==0.5f);
    const auto b=ProjectPhone(1,-1,0,2); OBJECTIVE_REQUIRE(b.visible && b.x==0.75f && b.y==0.75f);
    OBJECTIVE_REQUIRE(!ProjectPhone(3,0,0,1).visible && !ProjectPhone(0,0,0,-1).visible);
    OBJECTIVE_REQUIRE(!ProjectPhone(0,0,2,1).visible && !ProjectPhone(0,0,0,0).visible);
    OBJECTIVE_REQUIRE(!ProjectPhone(std::numeric_limits<float>::quiet_NaN(),0,0,1).visible);
#undef OBJECTIVE_REQUIRE
    return true;
}

int main()
{
    if (!TestDesktopObjectives()) return 1;
	game::tutorial::State tutorial;
	using game::tutorial::Event;
	using game::tutorial::Platform;
	Check(Contains(tutorial.Prompt(Platform::Desktop), "WASD"), "tutorial begins with desktop movement");
	tutorial.Observe(Event::Grab);
	Check(Contains(tutorial.Prompt(Platform::QuestControllers), "Joystick"), "out of order actions do not skip movement");
	tutorial.Observe(Event::Move);
	Check(Contains(tutorial.Prompt(Platform::QuestControllers), "gatillo"), "Quest door prompt uses trigger");
	tutorial.Observe(Event::OpenDoor);
	Check(Contains(tutorial.Prompt(Platform::Desktop), "lanzar"), "confirmed early grab is retained");
	tutorial.Observe(Event::Throw);
	tutorial.Observe(Event::PuzzleMove);
	Check(tutorial.Prompt(Platform::Desktop) == nullptr, "tutorial finishes on confirmed actions");
	tutorial.Reset();
	Check(!tutorial.Has(Event::Move), "tutorial reset clears confirmed actions");
	TestStatusBar();
	TestNetworkStartRequest();
	TestDynamicRows();
	TestReticle();
	TestStaminaArcAndThrowScale();
	TestChargeBlocks();
	if (failures != 0) return 1;
	std::cout << "RuntimeUiTests OK\n";
	return 0;
}
