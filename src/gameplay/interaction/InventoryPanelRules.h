#pragma once

// When the Tab panel (inventory + missions + sanity) may open or must close. Pure decision: src/app fills
// the situation from its own state. The game does not pause while the panel is open.
#include "src/gameplay/slidingPuzzle/PuzzleReward.h"

#include <string_view>

namespace game::interaction
{
	// Name printed under an item's picture; nullptr for an id the inventory does not know.
	inline const char* InventoryItemName(std::string_view id)
	{
		return game::puzzle::IsKey(id) ? "Llave 1" : nullptr;
	}

	struct PanelSituation
	{
		bool playing = false;        // GAME_STATE_PLAYING (not menu, pause or result)
		bool inputActive = false;    // FPS input allowed (focused, not paused, no debug panels)
		bool editor = false;
		bool xrSession = false;
		bool online = false;         // LAN host or client: the key and door state are shared, so the panel works there too
		bool stereoPreview = false;
		bool introCinematic = false; // the opening camera animation owns the view
		bool textInput = false;      // ImGui is capturing the keyboard
	};

	// Opening requires the full set of conditions. LAN play is allowed: the inventory mirrors the host state.
	inline bool CanOpenInventoryPanel(const PanelSituation& s)
	{
		return s.playing && s.inputActive && !s.editor && !s.xrSession && !s.stereoPreview &&
			!s.introCinematic && !s.textInput;
	}

	// Once open it stays open while the game is in PLAYING on the desktop.
	inline bool MustCloseInventoryPanel(const PanelSituation& s)
	{
		return !s.playing || s.editor || s.xrSession || s.stereoPreview;
	}
}
