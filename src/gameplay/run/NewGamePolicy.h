#pragma once
// Decides when pressing JUGAR (MAIN_MENU -> PLAYING) must rebuild the world from the saved scene.
// Pure logic: the actual reload lives in src/app (restartCompletedGameplayRun).
namespace game::run
{
	struct NewGameQuery
	{
		bool enteredPlayingFromMenuOrResult = false;   // MAIN_MENU/RESULT -> PLAYING (never PAUSED -> PLAYING: that is REANUDAR)
		bool leftResultToMenu = false;                 // RESULT -> MAIN_MENU
		bool resultPending = false;                    // the previous run ended with a victory/defeat
		bool worldPlayed = false;                      // the world has been entered since it was last (re)built
		bool onlineSession = false;                    // hosting/joining: the host controls restarts, never this path
	};

	inline bool ShouldRebuildWorld(const NewGameQuery& q)
	{
		if (q.onlineSession) return false;
		if ((q.enteredPlayingFromMenuOrResult || q.leftResultToMenu) && q.resultPending) return true;
		return q.enteredPlayingFromMenuOrResult && q.worldPlayed;   // abandoned run (pause -> main menu -> JUGAR)
	}
}
