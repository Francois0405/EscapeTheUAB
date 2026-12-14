#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/VrState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/input/CursorCapture.h"
#include "src/app/adapters/PlayerAdapters.h"

bool fpsModeActive() { return gameplay::player::isFpsMode(playerBindings()); }

void setCursorCapture(GLFWwindow* window, bool capturar)
{
	if (fpsCursorCaptured == capturar) return;
	fpsCursorCaptured = capturar;
	fpsHasPreviousPosition = false;
	mouseDeltaX = mouseDeltaY = 0.0;
	glfwSetInputMode(window, GLFW_CURSOR, capturar ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
	if (glfwRawMouseMotionSupported())
		glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, capturar ? GLFW_TRUE : GLFW_FALSE);
	// Al cambiar GLFW_CURSOR se reinicia el delta antes de aplicar giro FPS.
}

void syncFpsCursor(GLFWwindow* window)
{
	const bool capturar = fpsModeActive() && !sceneEditor.IsEnabled() && !fpsPaused && !showDebugPanels && !codeEntryOpen && openNote < 0 && windowFocused && fpsCaptureRequested;
	setCursorCapture(window, capturar);
}

// Estado del juego FPS que permite la entrada (no hay pausa, ni foco perdido, ni paneles de depuracion).
bool fpsInputActive()
{
	return fpsModeActive() && !sceneEditor.IsEnabled() && !fpsPaused && !showDebugPanels && !questPanelOpen && !codeEntryOpen && openNote < 0 &&
		(windowFocused || openXrManager.IsSessionRunning()) && networkGame.MayControlWorld();
}

bool fpsControlActive()
{
	return fpsInputActive() && !questPanelOpen;
}
