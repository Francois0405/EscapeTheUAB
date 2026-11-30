# Decisions

- Keep Dear ImGui 1.89.4 WIP and the existing cinematic menu.
- Apply mouse sensitivity exactly once to desktop FPS deltas; do not multiply by delta time or display scale.
- GLFW raw motion is optional and enabled only while the desktop FPS cursor is captured.
- Keep VR, editor, Bullet and ENet behavior outside this polish.
- Viewmodel drawing must not move physical objects or alter network state.
- Held-view fallback is retained for Hiriti, invalid bounds/projection and objects with transformed extent above 1.2 m; normal and medium puzzle props use the screen-space viewmodel.
