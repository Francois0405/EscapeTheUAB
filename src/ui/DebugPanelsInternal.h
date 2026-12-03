#pragma once

#include "src/ui/RuntimeUi.h"

namespace runtimeui::debugpanels
{
	void DrawGeneral(const DebugPanelsContext& context);
	void DrawPhysics(const DebugPanelsContext& context);
	void DrawScene(const DebugPanelsContext& context);
	void DrawGraphics(const DebugPanelsContext& context);
	void DrawGameplay(const DebugPanelsContext& context);
	void DrawDiagnostics(const DebugPanelsContext& context);
	void DrawTools(const DebugPanelsContext& context);
}
