#pragma once

#include "src/ui/RuntimeUi.h"

namespace runtimeui
{
	enum class EscapeAction { Unhandled, Consumed, Pause, Resume };

	// Gameplay state, not the current camera or ImGui keyboard capture, owns ESC.
	// An editor shortcut remains the responsibility of the editor.
	inline EscapeAction EvaluateDesktopEscape(GameState state, bool editorActive, bool navigatedBack)
	{
		if (navigatedBack || state == GAME_STATE_RESULT) return EscapeAction::Consumed;
		if (editorActive) return EscapeAction::Unhandled;
		if (state == GAME_STATE_PLAYING) return EscapeAction::Pause;
		if (state == GAME_STATE_PAUSED) return EscapeAction::Resume;
		return EscapeAction::Consumed; // title root stays open, never quits accidentally
	}
}
