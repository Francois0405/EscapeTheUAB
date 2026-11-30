# Desktop UX Polish

Scope: mouse camera sensitivity and cursor capture, pixel-aligned HUD indicators, responsive ImGui layout, and the local held-object viewmodel. Physics, ENet ownership, editor input and VR input remain unchanged.

## Policy

- Mouse deltas are measured in GLFW cursor units and converted once to camera angle; never scale by frame time, framebuffer size, PSX render size or UI DPI.
- Persist input/UI preferences separately from retro image presets. Cursor capture and raw motion are active only for focused desktop FPS gameplay.
- Preserve independent stamina and throw-charge state. The local viewmodel is presentation only; Bullet and replicated transforms remain authoritative.
- Validate desktop modes with automated tests and captures, then record human-only checks as pending.
