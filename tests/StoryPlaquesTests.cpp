#include "src/gameplay/interaction/Plaques.h"
#include "src/gameplay/story/Notes.h"

#include <cstdio>
#include <string>

namespace
{
	int failures = 0;
	void Check(bool ok, const char* name)
	{
		if (!ok) { std::printf("FAIL: %s\n", name); ++failures; }
	}
}

int main()
{
	using game::plaques::Kind;
	{
		game::objectives::Snapshot s;
		s.enabled = true;
		s.phoneRequired = true;
		s.generation = 1;
		game::plaques::Queue queue;
		const auto observe = [&] { queue.Observe(s, game::objectives::Build(s)); };
		observe();
		Check(queue.Pending() == 1, "picking up the phone is announced as a mission");
		{
			const auto first = queue.Update(1.0, true);
			Check(first.plaque && first.plaque->kind == Kind::NewMission && first.plaque->text == "Recoge el movil",
				"phone mission title without key hint");
			queue.Update(6.0, true);
		}
		Check(queue.Pending() == 0, "the phone plaque leaves; the persistent banner is separate");
		s.phoneCollected = true; s.moved = true; observe();
		Check(queue.Pending() == 2, "phone completed, then the next mission");
		observe(); observe();
		Check(queue.Pending() == 2, "repeated snapshots do not duplicate");
		s.enabled = false; observe(); s.enabled = true; observe();
		Check(queue.Pending() == 2, "a pause does not replay");
		queue.Update(6.5, true);
		auto view = queue.Update(11.0, true);
		Check(view.started && view.plaque && view.plaque->kind == Kind::NewMission && view.plaque->text == "Abre una puerta",
			"title without key hint");
		Check(!queue.Update(11.1, true).started, "one sound per plaque");
		Check(!queue.Update(11.2, false).plaque, "held during cinematics");
		Check(queue.Update(20.0, true).started, "shown whole afterwards");
		queue.Update(30.0, true);
		Check(queue.Pending() == 0, "it leaves on its own");
		s.doorOpened = true; s.puzzleAvailable = true; s.hiddenPieces = 2; observe();
		Check(queue.Pending() == 2, "completion and the next mission queue together");
		view = queue.Update(40.0, true);
		Check(view.plaque && view.plaque->kind == Kind::Completed, "completion comes first");
		view = queue.Update(45.0, true);
		Check(view.plaque && view.plaque->text == "Encuentra las piezas escondidas", "counter removed from the title");
		s.generation = 2; s.doorOpened = false; observe();
		Check(queue.Pending() == 1, "a new run starts clean");
	}
	{
		// Late joiner: everything already done stays silent, only the open mission shows.
		game::objectives::Snapshot s;
		s.enabled = true; s.moved = true; s.doorOpened = true; s.puzzleAvailable = true; s.puzzleSolved = true; s.generation = 7;
		game::plaques::Queue queue;
		queue.Observe(s, game::objectives::Build(s));
		const auto view = queue.Update(1.0, true);
		Check(queue.Pending() == 1 && view.plaque && view.plaque->kind == Kind::NewMission, "no historical completions");
	}
	{
		game::objectives::Snapshot s;
		s.enabled = s.moved = s.doorOpened = s.broomAvailable = s.broomTaken =
			s.stainCleaned = s.codeSolved = true;
		auto rows = game::objectives::Build(s);
		Check(rows.current < rows.count && rows.items[rows.current].id == game::objectives::Id::Water,
			"opening the safe directs the player to pick up the water");
		s.waterHeld = true;
		rows = game::objectives::Build(s);
		Check(rows.current < rows.count && rows.items[rows.current].id == game::objectives::Id::Servers,
			"holding the water directs the player to the server racks");
		s.escaped = true;
		rows = game::objectives::Build(s);
		Check(rows.current == rows.count || rows.current == game::objectives::kMaxRows,
			"the final objective completes after the authoritative victory");
	}
	{
		game::story::Journal journal;
		Check(journal.Empty(), "empty journal");
		Check(game::story::NoteIndex("story_maze_note") == 2 && game::story::NoteIndex("obj_radio") == -1, "note ids");
		Check(journal.Add(2) && !journal.Add(2), "announced once");
		Check(journal.Step(2, 1) == 2, "single note stays");
		journal.Add(0);
		Check(journal.Step(2, 1) == 0 && journal.Step(0, -1) == 2, "paging over found notes only");
		journal.Reset();
		Check(journal.Empty(), "new run");
		// The chemistry solution is never written down.
		for (int i = 0; i < game::story::kPaperNoteCount; ++i)
			Check(std::string(game::story::kNotes[static_cast<std::size_t>(i)].body).find_first_of("0123456789") == std::string::npos,
				"no quantities in notes");
		// V7.5: the discovered-code entry is composed from the puzzle's own constant and is not a scene paper.
		{
			const std::string code = game::story::kNotes[game::story::kCodeNote].body;
			Check(code.find(std::string(game::puzzle3::kSolution)) != std::string::npos, "code entry shows the lock solution");
			Check(game::story::NoteIndex("") == -1, "the code entry is not reachable as a scene object");
			game::story::Journal found;
			Check(!found.Has(game::story::kCodeNote), "code hidden before the stain is clean");
			Check(found.Add(game::story::kCodeNote) && !found.Add(game::story::kCodeNote), "code is registered once");
			found.Reset();
			Check(!found.Has(game::story::kCodeNote), "restart forgets the code entry");
		}
		Check(std::string(game::story::kNotes[0].body).find("flor") == std::string::npos &&
			std::string(game::story::kNotes[1].body).find("Cada aparición") == std::string::npos,
			"team-approved chemistry notes preserve the deduction without revealing the color-to-dose rule");
	}
	if (failures) return 1;
	std::puts("StoryPlaques: OK");
	return 0;
}
