# Tasks

| ID | State | Evidence / remaining |
|---|---|---|
| DUX-01 Mouse sensitivity | Implemented, automated pass | Preference is versioned/persisted; raw input follows focused cursor capture. Physical sensitivity and DPI matrix remain pending. |
| DUX-02 HUD rings | Implemented, automated pass | Stamina and throw use separate continuous arcs; center reticle unchanged. Review screenshots and human readability pending. |
| DUX-03 Responsive UI/DPI | Implemented, focused automated pass | UI scale is applied once in GLFW logical units and fit to the viewport; cinematic panels center from their actual page height; LAN panel width/height are bounded and scroll when needed. High-resolution atlas retained. Visual verification at the requested DPI/resolution matrix pending. |
| DUX-04 Held viewmodel | Implemented with exceptions | Local-only viewmodel admits up to 1.2 m overall bounds. Hiriti, invalid geometry and larger cargo deliberately fall back to physics rendering. Gameplay checks remain pending. |
