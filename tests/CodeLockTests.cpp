#include "src/gameplay/broomPuzzle/CodeLock.h"
#include "src/gameplay/interaction/DesktopObjectives.h"
#include "src/gameplay/interaction/QuestPanelModel.h"

#include <cstring>
#include <iostream>

using game::puzzle3::CodeLock;
using namespace game::objectives;

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cerr << "FAIL: " << msg << '\n'; ++failures; } } while (0)

int main()
{
	CodeLock lock;
	CHECK(lock.Submit() == CodeLock::Result::Incomplete, "empty entry is incomplete");
	for (char c : std::string("46")) lock.Press(c);
	CHECK(lock.Submit() == CodeLock::Result::Incomplete && lock.Entry() == "46", "short entry is kept, not judged");
	CHECK(!lock.Press('x') && !lock.Press(' '), "non digits are ignored");
	lock.Press('9'); lock.Press('9');
	CHECK(!lock.Press('1') && lock.Entry() == "4699", "more than four digits are ignored");
	CHECK(lock.Submit() == CodeLock::Result::Wrong && lock.Entry().empty() && lock.Failures() == 1, "wrong code clears and counts");
	lock.Press('4'); lock.Press('6'); lock.Press('9'); lock.Press('5');
	lock.Backspace(); lock.Press('5');
	CHECK(lock.Submit() == CodeLock::Result::Correct && lock.Solved(), "4695 is accepted after backspace edit");
	CHECK(!lock.Press('1') && lock.Submit() == CodeLock::Result::Correct, "solved lock stays solved");
	lock.Reset();
	CHECK(!lock.Solved() && lock.Failures() == 0, "reset restores the lock");

	// Objectives: the device row must not exist before the stain is clean, and must close with the code.
	Snapshot s;
	s.enabled = true; s.phoneRequired = true; s.phoneCollected = true; s.moved = true; s.doorOpened = true;
	auto rows = Build(s);
	CHECK(rows.count == 3, "without puzzle 3, only phone, movement, and door rows are known");
	s.broomAvailable = true;
	rows = Build(s);
	bool hasCode = false;
	for (unsigned i = 0; i < rows.count; ++i) hasCode |= rows.items[i].id == Id::Code;
	CHECK(rows.count == 5 && !hasCode, "broom and stain rows appear, the device row does not (no spoiler)");
	CHECK(rows.items[rows.current].id == Id::Broom, "the broom is the current objective");
	s.broomTaken = true;
	rows = Build(s);
	CHECK(rows.items[rows.current].id == Id::Stain, "taking the broom moves the objective to the stain");
	s.stainCleaned = true;
	rows = Build(s);
	CHECK(rows.count == 6 && rows.items[rows.current].id == Id::Code &&
		std::strstr(rows.items[rows.current].label, "caja fuerte"), "cleaning the stain makes the safe the objective");
	s.codeSolved = true;
	rows = Build(s);
	CHECK(rows.count == 8 && rows.items[rows.current].id == Id::Water,
		"opening the safe directs the player to the water without inventing an exit");
	s.waterHeld = true;
	rows = Build(s);
	CHECK(rows.items[rows.current].id == Id::Servers,
		"holding the water directs the player to the server racks");
	s.escapeAvailable = true;
	rows = Build(s);
	CHECK(rows.count == 9 && rows.items[rows.current].id == Id::Servers &&
		rows.items[rows.count - 1].id == Id::Escape,
		"an optional real exit does not replace the required water interaction");
	QuestPanelInput in; in.rows = rows;
	CHECK(BuildQuestPanelModel(in).completed.size() >= 5, "the panel lists the puzzle 3 steps as completed");

	// Marker side hint when the target is off screen.
	CHECK(ProjectPhone(-3.0f, 0.0f, 0.5f, 1.0f).side == -1 && ProjectPhone(3.0f, 0.0f, 0.5f, 1.0f).side == 1, "off-screen side");
	CHECK(ProjectPhone(0.0f, 0.0f, 0.5f, -1.0f).side == 0, "behind the camera has no side");
	CHECK(ProjectPhone(0.2f, 0.1f, 0.5f, 1.0f).visible, "on-screen target is visible");

	if (failures == 0) std::cout << "CodeLockTests: PASS\n";
	return failures;
}
