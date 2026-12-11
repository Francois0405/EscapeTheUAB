#pragma once

namespace app::input {
// Feeds the selected pad into ImGui's gamepad keys (D-pad, left stick, Cross, Circle). ImGui's own spatial
// navigation stays off: the menus keep a single row selection, and ImGui supplies the key state and the
// controlled auto-repeat (io.KeyRepeatDelay/Rate). Called once per frame, right after the backend NewFrame.
void FeedImGuiGamepad(bool uiActive, bool imguiNavigation = false);
// Shared helpers used by menus: true on press, with ImGui's auto-repeat while held.
bool MenuUpPressed();
bool MenuDownPressed();
bool MenuLeftPressed();
bool MenuRightPressed();
bool MenuConfirmPressed(); // Enter, Space or Cross (no repeat)
bool MenuBackPressed();    // Circle (no repeat); Escape is handled by the keyboard path
}
