#pragma once

#include "src/ui/RuntimeUi.h"

namespace runtimeui
{
	// Presentation-only menu layer. Existing game, audio and network actions are
	// borrowed from their runtime contexts; this module owns only navigation UI.
	void DrawCinematicMenu(const MenuContext& menu, const MultiplayerContext& multiplayer,
		float uiScale);
	bool HandleCinematicMenuEscape(GameState state, bool& multiplayerPanelVisible);
	bool IsMultiplayerPageOpen();
}
