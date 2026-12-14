#pragma once

// Runtime ImGui UI. src/app owns every piece of game state and lends it through these
// contexts; nothing here may include the application state headers.
// All drawing is ImGui-native and happens after the PS1 scene pass.
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <glm/glm.hpp>
#include "src/ui/FpsOverlay.h"
#include "src/gameplay/interaction/DesktopObjectives.h"

class AudioManager;
struct GLFWwindow;
struct ImFont;
struct SceneObject;
namespace animation { struct Playback; }
namespace physics { class FallingCubeDemo; class PhysicsScene; class PhysicsWorld; }
namespace fps { class CameraBob; class StaminaBar; class PlayerMovement; }
namespace sanity { class SanitySystem; class SanityEffects; }
namespace game::run { class Clock; }
namespace game::feedback { class MessageBoard; }
namespace glb { struct AnimatedScene; }
namespace game { class HiritiAnimator; }
namespace netgame { class NetworkGame; struct NetworkConfig; }
namespace retro { struct Settings; }
namespace app::input { struct GamepadSettings; }
namespace subtitles { class Manager; }
namespace vr { class OpenXrManager; }

enum GameState {
	GAME_STATE_MAIN_MENU,
	GAME_STATE_PLAYING,
	GAME_STATE_PAUSED,
	GAME_STATE_RESULT
};

namespace game::plaques { class Queue; }

namespace runtimeui
{
	// The last escapee's paper reader; state lives in src/app.
	struct NoteHooks
	{
		std::function<int()> open;         // note on screen, -1 = none
		std::function<void(int)> show;     // -1 closes
		std::function<int(int, int)> step; // next found note in a direction
	};

	// Teclado numerico del dispositivo del puzle 3. El estado vive en src/app; la UI solo lo dibuja.
	struct CodeEntryHooks
	{
		std::function<bool()> open;
		std::function<std::string()> entry;        // digitos escritos hasta ahora
		std::function<std::string()> message;      // "Codigo incorrecto", vacio si no hay aviso
		std::function<void(char)> press;
		std::function<void()> backspace;
		std::function<void()> submit;
		std::function<void()> close;
	};

	// Predicates are callbacks because their answer can change in the middle of a frame.
	struct HudContext
	{
		std::function<bool()> isFpsMode;
		std::function<bool()> isFpsInputActive;
		std::function<bool()> isEditorActive;
		std::function<bool()> playerHoldsObject;
		std::function<bool()> isDesktopHudVisible;
		const fps::StaminaBar& staminaBar;
		const fps::PlayerMovement& movement;
		const bool& showStaminaPercent;
		const bool& throwCharging;
		const float& throwChargeSeconds;
		float maxThrowChargeSeconds;
		const std::unique_ptr<physics::PhysicsScene>& physicsScene;
		std::function<const char*()> interactionPrompt;   // nullptr when nothing is targeted
		const unsigned int& handTexture;
		const bool& showPickupNotice;
		const bool& retroHudEnabled;
		std::function<const char*()> tutorialPrompt;
		const sanity::SanitySystem& sanitySystem;
		const sanity::SanityEffects& sanityEffects;
		const game::run::Clock* clock = nullptr;
		std::function<game::objectives::Snapshot()> objectives;
		std::function<game::objectives::PhoneMarker()> phoneMarker;
		std::function<std::string(const char*)> formatPrompt;
		std::function<bool()> questPanelOpen;   // missions and sanity overlay (touchpad / Tab)
		std::function<game::objectives::ObjectiveMarker()> deviceMarker;   // dispositivo del puzle 3 (tras limpiar la mancha)
		CodeEntryHooks codeEntry;
		// Transient banner drawn over the objectives panel (phone picked up -> how to switch the flashlight on).
		std::function<const char*()> pickupBanner;
		const game::feedback::MessageBoard* feedback = nullptr;                // door and key messages
		std::function<game::objectives::PhoneMarker(const glm::vec3&)> projectWorldPoint;
		std::function<std::span<const std::string_view>()> inventoryItems;     // ids, in slot order
		const unsigned int* keyIconTexture = nullptr;                          // GL texture of the key photo
		std::function<bool()> inventoryPage;   // narrow windows show missions and inventory as two pages (key I)
		std::function<float()> horrorVignette;  // 0..1 edge darkening of the Hirity horror sequence
		game::plaques::Queue* plaques = nullptr;   // mission plaques (desktop)
		std::function<void()> plaqueSound;
		NoteHooks notes;
		std::function<std::vector<const char*>()> documents;   // titles of the notes found
	};

	struct MenuContext
	{
		GLFWwindow* window;
		GameState& state;
		float& masterVolumePercent;
		AudioManager& audio;
		retro::Settings& retroSettings;
		std::function<void()> resetMouseLook;
		const char* restartError = nullptr;
		app::input::GamepadSettings* gamepadSettings = nullptr;
		bool gamepadConnected = false;
		const char* lastInputDevice = "Teclado y raton";
		const char* controllerStatus = "";
		std::function<void()> leaveSession{}; // set only while in a LAN session
	};

	struct SubtitleContext
	{
		subtitles::Manager& manager;
		const retro::Settings& settings;
		std::function<bool(unsigned int)> isPlaying;
		std::function<float(unsigned int)> cursorSeconds;
		const bool& developerOverlay;   // F1: solo entonces se anota «grabacion pendiente» en el subtitulo
	};

	struct MultiplayerContext
	{
		netgame::NetworkGame& session;
		netgame::NetworkConfig& pendingConfig;
		bool& panelVisible;
		std::function<void(const netgame::NetworkConfig&)> startNetwork;
		std::function<void()> startGameplay;
		std::function<void()> stopNetwork;
	};

	struct DynamicObjectsContext
	{
		netgame::NetworkGame& session;
		const std::unique_ptr<physics::PhysicsScene>& physicsScene;
		const std::vector<SceneObject>& sceneObjects;
		const bool& hiritiFollowEnabled;
		const game::HiritiAnimator& hiriti;
	};

	#ifdef ENTORNVGI_DEBUG_UI
	// F1 gameplay panels: phone, movement/render metrics, lighting, door demo, physics/OpenXR, GLB.
	struct DebugPanelsContext
	{
		bool& showPhone;
		glm::vec3& phonePosition;
		glm::vec3& phoneRotation;
		float& phoneScale;
		float& idleIntensity;
		float& walkingIntensity;
		float& mouseIntensity;
		const float& frameDeltaSeconds;
		fps::PlayerMovement& movement;
		fps::CameraBob& cameraSway;
		bool& showStaminaPercent;
		FpsOverlayMode& fpsOverlayMode;
		bool& optimizedRendering;
		const double& lastGpuMs;
		int& lightingView;
		const animation::Playback& doorDemoPlayer;
		const float& doorDemoAngle;
		bool& showColliders;
		const bool& hiritiFollowEnabled;
		float& hiritiStopDistance;
		float& hiritiMaxSpeed;
		bool& stereoPreview;
		vr::OpenXrManager& openXR;
		physics::PhysicsWorld& physicsWorld;
		const std::unique_ptr<physics::PhysicsScene>& physicsScene;
		physics::FallingCubeDemo& cubeDemo;
		netgame::NetworkGame& session;
		const std::vector<SceneObject>& sceneObjects;
		glb::AnimatedScene& animatedObjects;
		std::function<void()> startDoorDemo;
		std::function<void()> toggleOpenXR;
		retro::Settings& retroSettings;
		subtitles::Manager& hirityDialogues;
		std::function<bool(const std::string&, bool)> triggerHirityDialogue;
		std::function<void()> resetHirityDialogue;
		game::HiritiAnimator& hirityAnimator;
		bool& hirityAmbientEnabled;
		float& hirityVoiceVolume;
		float& hirityAmbientInterval;
		std::function<void()> resetTutorial;
		float& sanityDegradationDurationSeconds;
		std::function<void()> drawVgiTools;
		std::function<void()> finishRehearsal;
		const game::run::Clock* runClock = nullptr;
		std::function<bool()> canPreviewResult;
		std::function<void(bool)> previewResult;
        AudioManager& audio;
        const std::string& studioSceneName;
        std::function<bool()> studioCanEdit;
        std::function<bool()> studioEditorActive;
        std::function<bool()> studioCanSkip;
        std::function<bool(bool collect)> studioSolvePuzzle;
	};
	#endif

	struct FrameContext
	{
		HudContext hud;
		MenuContext menu;
		MultiplayerContext network;
		DynamicObjectsContext dynamicObjects;
		#ifdef ENTORNVGI_DEBUG_UI
		DebugPanelsContext debug;
		#endif
		SubtitleContext subtitle;
		bool useLightStyle;
		#ifdef ENTORNVGI_DEBUG_UI
		const bool& showDebugPanels;
		#endif
		const FpsOverlayMode& fpsOverlayMode;
		std::function<void()> drawLegacyWindows;            // legacy VGI windows stay in src/app
		std::function<void(int width, int height)> drawEditor;
	};

	// Starts the ImGui frame, builds every window and calls ImGui::Render().
	void DrawRuntimeUiFrame(const FrameContext& context);
	// Pixel font for the door/key messages and the inventory only; nullptr falls back to the ImGui default.
	void SetPixelFont(ImFont* font);
	ImFont* PixelFont();   // null if the font file is missing
	// Adds assets/fonts/PixelifySans.ttf to the atlas. Returns nullptr (and logs) when it cannot be loaded.
	ImFont* LoadPixelFont(float rasterScale);
	// Returns true when Escape closed a menu subpage instead of changing game state.
	bool HandleMenuEscape(GameState state, bool& multiplayerPanelVisible);

	void DrawMultiplayerPanel(const MultiplayerContext& context, float uiScale, bool cinematicMenu = false);
	void DrawDynamicObjectsPanel(const DynamicObjectsContext& context);
	#ifdef ENTORNVGI_DEBUG_UI
	void DrawDebugPanels(const DebugPanelsContext& context);
	#endif
}
