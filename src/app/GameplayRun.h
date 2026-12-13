#pragma once

#include "src/gameplay/inventory/KeyInventory.h"
#include "src/gameplay/run/RunClock.h"
#include "src/physics/PhysicsWorld.h"
#include "src/ui/RuntimeUi.h"

namespace app
{
	struct MenuRunTransition
	{
		bool startsRun;
		bool returnsFromResult;
		bool reloadsWorld;
	};

	inline MenuRunTransition GameplayMenuTransition(GameState previous, GameState current,
		const game::run::Clock& clock, bool localDesktop)
	{
		const bool startsRun = (previous == GAME_STATE_MAIN_MENU || previous == GAME_STATE_RESULT) &&
			current == GAME_STATE_PLAYING;
		const bool returnsFromResult = previous == GAME_STATE_RESULT && current == GAME_STATE_MAIN_MENU;
		const bool restartsFromResult = (startsRun || returnsFromResult) && clock.Result() != game::run::Outcome::None;
		const bool restartsFromMenu = localDesktop && startsRun && previous == GAME_STATE_MAIN_MENU &&
			(clock.Running() || clock.Finished());
		return {startsRun, returnsFromResult, restartsFromResult || restartsFromMenu};
	}

	inline bool ReloadGameplayWorld(physics::PhysicsWorld& world, game::inventory::KeyInventory& inventory,
		const std::function<bool()>& loadSavedScene, const std::function<bool()>& spawnPlayer)
	{
		// Recreate the capsule after loading. The old one may be crouched underneath furniture.
		world.RemovePlayerBody();
		if (!loadSavedScene() || !spawnPlayer()) return false;
		inventory.Reset();
		return true;
	}
}
