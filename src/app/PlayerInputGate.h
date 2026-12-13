#pragma once

// The Tab panel takes the player's controls but the world keeps running. The player's movement state
// (stamina, exhaustion, speed) must keep updating, so the gate zeroes the requested input instead of
// switching the update off: no walking, no sprinting, stamina recovers at rest.
#include "src/gameplay/player/FpsMovement.h"

namespace app
{
	inline fps::MovementInput GateMovementInput(fps::MovementInput input, bool controlActive)
	{
		if (!controlActive)
		{
			input.wantsToMove = false;
			input.sprintRequested = false;
		}
		return input;
	}
}
