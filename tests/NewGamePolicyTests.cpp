#include "src/gameplay/run/NewGamePolicy.h"
#include <iostream>
using game::run::NewGameQuery;
using game::run::ShouldRebuildWorld;
static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; } }
int main()
{
	NewGameQuery q;
	Check(!ShouldRebuildWorld(q), "idle frame never rebuilds");
	q.enteredPlayingFromMenuOrResult = true;
	Check(!ShouldRebuildWorld(q), "first JUGAR on a fresh world does not reload it");
	q.worldPlayed = true;
	Check(ShouldRebuildWorld(q), "JUGAR after an abandoned run (pause -> main menu) rebuilds the world");
	q.onlineSession = true;
	Check(!ShouldRebuildWorld(q), "online sessions never rebuild from the menu path (host controls restarts)");
	q = {}; q.enteredPlayingFromMenuOrResult = true; q.resultPending = true;
	Check(ShouldRebuildWorld(q), "JUGAR after a victory/defeat rebuilds");
	q = {}; q.leftResultToMenu = true; q.resultPending = true;
	Check(ShouldRebuildWorld(q), "result -> main menu leaves a clean world");
	q = {}; q.worldPlayed = true;
	Check(!ShouldRebuildWorld(q), "PAUSED -> PLAYING (REANUDAR) keeps the run");
	// Two consecutive games: the flag is cleared by the rebuild and set again only by playing.
	bool worldPlayed = false; int rebuilds = 0;
	for (int game = 0; game < 3; ++game) {
		NewGameQuery n; n.enteredPlayingFromMenuOrResult = true; n.worldPlayed = worldPlayed;
		if (ShouldRebuildWorld(n)) { ++rebuilds; worldPlayed = false; }
		worldPlayed = true;   // the game is played, then abandoned through the menu
	}
	Check(rebuilds == 2, "game 1 is fresh; games 2 and 3 each rebuild exactly once");
	return failures ? 1 : 0;
}
