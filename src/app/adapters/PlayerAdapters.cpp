#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/VrState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/NetworkState.h"
#include "src/app/adapters/HirityAdapters.h"
#include "src/app/render/RetroCapture.h"
#include "src/app/input/GamepadInput.h"
#include "src/gameplay/intro/IntroSequence.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/input/CursorCapture.h"
#include "src/legacy_vgi/VgiMenuCallbacks.h"

// State used only by this file.
namespace
{
	glm::vec3 previousFrameFeet(0.0f);
	game::intro::Sequence intro;
	game::intro::FlashlightHint flashlightHint;
	unsigned int phoneScreenTexture = 0;
	glm::vec3 introPhoneCenter(0.0f);
	glm::vec3 introSeatedEyes(0.0f);
	game::intro::CameraTrack introTrack;
	bool pendingNetworkIntro = false;
	float phoneReminderSeconds = 0.0f;
	unsigned phoneReminderStage = 0;

	bool IntroModeSupported()
	{
		return fpsModeActive() && !sceneEditor.IsEnabled() &&
			!stereoTestMode && !openXrManager.IsSessionRunning() && !retroCaptureEnabled();
	}

	game::intro::GazePose IntroGaze(const glm::vec3& v)
	{
		return { std::atan2(v.y, v.x), std::atan2(v.z, glm::length(glm::vec2(v.x, v.y))) };
	}

	void SetIntroLook(game::intro::GazePose pose)
	{
		const glm::vec3 forward(std::cos(pose.pitch) * std::cos(pose.yaw),
			std::cos(pose.pitch) * std::sin(pose.yaw), std::sin(pose.pitch));
		n[0] = opvN.x + forward.x;
		n[1] = opvN.y + forward.y;
		n[2] = opvN.z + forward.z;
	}

	// A seated head is above the chair, not at crouching height above the feet.
	// Keep the collision capsule in the clear gap between the chair and desk.
	void SetIntroEyePosition(const glm::vec3& eyes)
	{
		const glm::dvec3 move = glm::dvec3(eyes) - glm::dvec3(opvN.x, opvN.y, opvN.z);
		opvN.x += move.x; opvN.y += move.y; opvN.z += move.z;
		n[0] += move.x; n[1] += move.y; n[2] += move.z;
	}

	void IntroPhoneInstruction()
	{
		// Scripted introduction records the discovery without the normal
		// first-look impulse or duplicate wakeup dialogue.
		hiritiAnimator.DiscoverByInteraction();
		phoneReminderSeconds = 0.0f;
		phoneReminderStage = 0;
		// Chained after the wake-up line so that skipping the camera does not cut it off.
		triggerHirityDialogueAfterCurrent("intro.phone");
	}

	bool collectIntroPhone(bool confirmedHit)
	{
		if (!intro.CollectPhone(confirmedHit)) return false;
		phoneReminderStage = 2; // Pending reminders belong to the uncollected phone only.
		cancelQueuedHirityDialogue();
		phoneReminderSeconds = 0.0f;
		playerSpawnCrouchPending = false;
		audioManager.playSound("phone_vibration", 0.58f);
		flashlightHint.PhonePickedUp(phoneFlashlightEnabled);
		// This line has no button name, so it remains correct with keyboard or DS4.
		// Multiplayer introductions are individual; avoid broadcasting a local pickup cue.
		if (!networkGame.IsHosting() && !networkGame.IsClient())
			triggerHirityDialogue("intro.flashlight_generic", true);
		return true;
	}
}

gameplay::player::PlayerContext& playerBindings()
{
	static gameplay::player::PlayerContext context{
		physicsWorld, physicsScene, sceneHasValidGeometry, activeSceneSpawn, activeSceneName,
		opvN, n, angleZ, camera, projeccio, CAM_NAVEGA, PERSPECT,
		show_EntornVGI_window, oProjeccio, oCamera, oObjecte, oIlumina, oShader, ifixe, SkyBoxCube,
		[] { OnProjeccioPerspectiva(); }, [] { OnCameraNavega(); }, [] { OnObjecteCub(); },
		[] { OnShaderPhong(); }, [] { OnVistaSkyBox(); },
		[] {
			llumGL[0].encesa = true;
			llumGL[0].difusa.r = 0.12f; llumGL[0].difusa.g = 0.15f; llumGL[0].difusa.b = 0.18f;
			llumGL[0].especular.r = 0.03f; llumGL[0].especular.g = 0.03f; llumGL[0].especular.b = 0.03f;
		},
		 playerMovement, cameraBob, hasPreviousFrameFeet, previousFrameFeet,
		 walkWeight, walkPhase, mouseSwayX, mouseSwayY, mouseDeltaX, mouseDeltaY, mouseSwayIntensity,
		 fpsTime, deltaFPS, [] { return fpsInputActive(); }
	};
	return context;
}

void placeCameraAtSpawn(const SceneSpawn& spawn) { gameplay::player::fixCameraAtSpawn(playerBindings(), spawn); }

void applyStartupPreset() { gameplay::player::applyGamePreset(playerBindings()); }

void pitchFpsPlayer(double deltaY) { gameplay::player::look(playerBindings(), deltaY); }
void turnFpsPlayer(double radians) { gameplay::player::rotateYaw(playerBindings(), radians); }

void debugFinishIntro()
{
	if (!IntroModeSupported()) return;
	if (intro.SkipCinematic()) IntroPhoneInstruction();
	if (intro.Current() == game::intro::Phase::AwaitPhone) collectIntroPhone(true);
}

void debugPlacePlayer(const glm::vec3& feet, float yawDegrees, float pitchDegrees)
{
	if (!physicsWorld.HasPlayerBody()) return;
	physicsWorld.TeleportPlayer(feet);
	const float yaw = glm::radians(yawDegrees), pitch = glm::radians(pitchDegrees);
	SceneSpawn spawn;
	spawn.presente = true;
	spawn.pies = feet;
	spawn.direccion = glm::vec3(std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch));
	gameplay::player::fixCameraAtSpawn(playerBindings(), spawn);
}

// --- JUGADOR FÍSICO (Fase 3) ---------------------------------------------------------
// Reparto de trabajo (el mismo que se usará con VR):
//   * El teclado (o el mando, en VR) solo dice "quiero ir en esta dirección a 3 m/s".
//   * Bullet (la cápsula del jugador) decide hasta dónde se puede llegar: choca, desliza, cae.
//   * La cámara se COLOCA donde quedó la cápsula (ojos = pies + 1,7 m). La cámara nunca
//     mueve a la cápsula, salvo al salir del modo FPS (ver sincronizarJugadorYCamara).
// La orientación (ratón) NO pasa por Bullet: sigue siendo cosa de la cámara.
// (las velocidades -caminar, agachado, sprint- viven en fps::ParametrosMovimiento, editables en F1)

bool movementKeyPressed(GLFWwindow* window)
{
	return glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS ||
		glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS;
}

glm::vec3 feetPositionFromCamera()
{
	return glm::vec3(opvN.x, opvN.y, opvN.z - physicsWorld.PlayerEyeHeight());
}

void gazeOriginAndDirection(glm::vec3& origen, glm::vec3& direccion)
{
	if (openXrManager.IsSessionRunning())
	{
		vr::XrPose controllerPose;
		if (openXrManager.ControllerAimPose(1, controllerPose)) // Solo mando derecho (1)
		{
			const glm::vec3 pies = physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : feetPositionFromCamera();
			const glm::vec3 frenteFPS(static_cast<float>(n[0] - opvN.x), static_cast<float>(n[1] - opvN.y), static_cast<float>(n[2] - opvN.z));
			const vr::Anchor anclaje = vr::PlayerAnchor(pies, frenteFPS,
				openXrManager.ReferenceSpaceHandle() == vr::ReferenceSpaceKind::Floor, physicsWorld.PlayerEyeHeight());

			const glm::mat4 vistaMando = vr::VrEyeViewMatrix(controllerPose, anclaje);
			const glm::mat4 mundoMando = glm::inverse(vistaMando);

			origen = glm::vec3(mundoMando[3]);
			direccion = glm::normalize(-glm::vec3(mundoMando[2]));
			return;
		}
	}

	// Modo escritorio (PC): cámara FPS
	origen = glm::vec3(opvN.x, opvN.y, opvN.z);
	direccion = glm::vec3(n[0] - opvN.x, n[1] - opvN.y, n[2] - opvN.z);
}

// Crea la cápsula bajo la cámara actual. Se llama tras cargar la primera habitación, para que
// el suelo ya exista y el jugador no caiga al vacío.
bool spawnPhysicsPlayer()
{
	const bool spawned = gameplay::player::createPhysicsPlayer(playerBindings());
	playerSpawnCrouchPending = spawned;
	return spawned;
}

// Convierte las teclas WASD en una velocidad horizontal DEL MUNDO (sin tocar la posición).
void moveFirstPersonPlayer(GLFWwindow* window, double velocidadJugador, double stickX, double stickY,
	const glm::vec2* stickForward)
{
	gameplay::player::moveFpsPlayer(playerBindings(), window, velocidadJugador, stickX, stickY, stickForward);
}

// Después de simular: la cámara va a donde está la cápsula (conservando hacia dónde mira).
// Si NO estamos en modo FPS (cámaras de depuración), ocurre lo contrario: la cápsula sigue a la
// cámara, para que al volver al modo FPS esté donde toca y no haya un salto.
void syncPlayerWithCamera()
{
	gameplay::player::synchronizePlayerAndCamera(playerBindings());
	if (!intro.Active() || !IntroModeSupported() || !physicsWorld.HasPlayerBody()) return;

	// The eyes stay seated until pickup. During StandUp they travel smoothly
	// from the seat to the normal standing eye position as the capsule expands.
	const glm::vec3 standingEyes = physicsWorld.PlayerFeetPosition() +
		glm::vec3(0.0f, 0.0f, physics::PlayerDimensions::AlturaOjos);
	const float seatedWeight = intro.ForceSeated() ? 1.0f : physicsWorld.CrouchFraction();
	SetIntroEyePosition(glm::mix(standingEyes, introSeatedEyes, seatedWeight));
}

void updatePhoneMotion(GLFWwindow* window, float deltaTime) { (void)window; gameplay::player::updateMobile(playerBindings(), deltaTime); }

// Despues de simular: el balanceo visual sigue el desplazamiento REAL de la capsula (no la tecla pulsada),
// asi que la camara y el movil comparten la misma fase y se quedan quietos al chocar con una pared.
void updateCameraBobbing(float delta) { gameplay::player::updateVisualBob(playerBindings(), delta); }

// Desplazamiento SOLO VISUAL del ojo en pantalla (derecha y arriba de la camara). No modifica opvN/n, que usan la
// fisica, las puertas y el agarre. No se aplica en VR: alli manda la cabeza real.
glm::dvec3 cameraVisualOffset() { return gameplay::player::visualCameraDisplacement(playerBindings()); }

// Temblor por baja cordura: desplaza SOLO el punto mirado (un giro pequeño de yaw/pitch), nunca opvN ni n,
// asi que la fisica, el agarre y la direccion real de la camara no cambian y al volver a cordura 100 % o salir
// de PLAYING el desplazamiento es exactamente cero.
glm::dvec3 cameraSanityLookOffset()
{
	if (currentGameState != GAME_STATE_PLAYING || fpsPaused || !fpsInputActive() || sceneEditor.IsEnabled() ||
		stereoTestMode || openXrManager.IsSessionRunning())
		return glm::dvec3(0.0);
	const glm::dvec3 horror = hirityHorrorLookOffset();
	sanity::Shake shake = sanitySystem.CameraShake();
	if (serverDread > 0.0f) {
		// Moderate server-room tremble, strongest next to the racks; only the looked-at point moves.
		const float t = static_cast<float>(glfwGetTime()), amplitude = 0.0030f * serverDread * serverDread;
		shake.yaw += amplitude * (std::sin(t * 23.0f) + 0.5f * std::sin(t * 41.0f));
		shake.pitch += amplitude * (std::sin(t * 29.0f + 1.7f) + 0.5f * std::sin(t * 47.0f));
	}
	if (const float scare = behindScare.Intensity(); scare > 0.0f) {
		const float t = static_cast<float>(glfwGetTime()), amplitude = 0.010f * scare * scare;
		shake.yaw += amplitude * std::sin(t * 67.0f);
		shake.pitch += amplitude * std::sin(t * 53.0f + 0.9f);
	}
	if (shake.yaw == 0.0f && shake.pitch == 0.0f) return horror;
	const glm::dvec3 forward(n[0] - opvN.x, n[1] - opvN.y, n[2] - opvN.z);
	const double length = glm::length(forward);
	if (length < 1.0e-6) return glm::dvec3(0.0);
	const glm::dvec3 dir = forward / length;
	glm::dvec3 right = glm::cross(dir, glm::dvec3(0.0, 0.0, 1.0));   // Z es "arriba"
	const double rightLength = glm::length(right);
	if (rightLength < 1.0e-6) return glm::dvec3(0.0);                // mirando recto arriba o abajo
	right /= rightLength;
	const glm::dvec3 up = glm::cross(right, dir);
	return (right * std::tan(static_cast<double>(shake.yaw)) + up * std::tan(static_cast<double>(shake.pitch))) * length + horror;
}

// First desktop/offline opening. The phone is the existing render model, not
// a second network object. Its table pose uses the current scene collider.
void resetDesktopIntro()
{
	intro.Reset();
	flashlightHint.Reset();
	pendingNetworkIntro = false;
	phoneReminderSeconds = 0.0f;
	phoneReminderStage = 0;
	introPhoneCenter = introSeatedEyes = glm::vec3(0.0f);
	introTrack = {};
	phoneFlashlightEnabled = false;
	fpsHasPreviousPosition = hasPreviousFrameFeet = false;
	mouseDeltaX = mouseDeltaY = 0.0;
	walkWeight = walkPhase = mouseSwayX = mouseSwayY = 0.0f;
	fpsTime = 0.0f;
	playerMovement.Reset();
	cameraBob.Reset();
	staminaBar = {};
}

void beginDesktopIntro(bool allowSessionIntro)
{
	if (intro.Current() != game::intro::Phase::NotStarted) return;
	if (networkGame.IsClient() && !networkGame.HasAuthoritativeRunClock() && !networkGame.HasSessionPhase())
	{
		pendingNetworkIntro = true;
		return;
	}
	pendingNetworkIntro = false;
	const bool sessionSaysShowIntro = !networkGame.IsClient() ||
		(networkGame.HasSessionPhase() ? networkGame.JoinedWhileWaiting() :
			game::intro::ShouldPresentForSession(true, networkGame.HasAuthoritativeRunClock(), runClock.Elapsed()));
	if (!allowSessionIntro || !sessionSaysShowIntro)
	{
		intro.Begin(false);
		return;
	}
	const auto desk = std::find_if(sceneObjects.begin(), sceneObjects.end(),
		[](const SceneObject& obj) { return obj.id == "obj_desk_7"; });
	const auto chair = std::find_if(sceneObjects.begin(), sceneObjects.end(),
		[](const SceneObject& obj) { return obj.id == "obj_chairCushion_copy_copy_copy_copy_copy_copy_copy_copy_copy_copy"; });
	if (!IntroModeSupported() || phoneOBJ == nullptr || !showPhone || !physicsScene || !physicsWorld.HasPlayerBody() ||
		!physicsWorld.IsPlayerCrouched() || desk == sceneObjects.end() || !desk->fisica.presente ||
		chair == sceneObjects.end() ||
		std::abs(desk->eulerRotation.x) > 0.01f || std::abs(desk->eulerRotation.y) > 0.01f)
	{
		intro.Begin(false);
		return;
	}

	const glm::mat4 yaw = glm::rotate(glm::mat4(1.0f), glm::radians(desk->eulerRotation.z), glm::vec3(0, 0, 1));
	const glm::vec3 center = desk->position +
		glm::vec3(yaw * glm::vec4(desk->escala * desk->fisica.desplazamiento, 0.0f));
	const glm::vec3 feet = physicsWorld.PlayerFeetPosition();
	const glm::vec2 toward(feet.x - center.x, feet.y - center.y);
	const float distance = glm::length(toward);
	// The calibrated spawn is directly behind this table. If the editor
	// moves the spawn, fail open rather than locking an inaccessible pickup.
	if (!std::isfinite(distance) || distance < 0.2f || distance > 1.0f)
	{
		intro.Begin(false);
		return;
	}
	// The Kenney chair has a 0.48 m seat. Eyes sit 0.80 m above it,
	// slightly forward of its centre, while the feet remain on the floor.
	const glm::vec3 eyes(physics::ObjectMatrix(*chair) * glm::vec4(0.0f, 0.04f, 1.28f, 1.0f));
	if (glm::length(glm::vec2(eyes.x - feet.x, eyes.y - feet.y)) > 0.65f)
	{
		intro.Begin(false);
		return;
	}
	const glm::vec2 offset = toward / distance * 0.26f;
	introPhoneCenter = center + glm::vec3(offset, std::abs(desk->escala.z) * desk->fisica.halfExtents.z + 0.015f);
	const glm::vec3 look = introPhoneCenter - eyes;
	if (glm::length(look) < 0.01f || glm::length(look) > 1.2f)
	{
		intro.Begin(false);
		return;
	}
	const auto hirity = std::find_if(sceneObjects.begin(), sceneObjects.end(),
		[](const SceneObject& obj) { return obj.id == "hiriti"; });
	if (hirity == sceneObjects.end()) { intro.Begin(false); return; }
	glm::vec3 hirityPosition = hirity->position;
	physicsScene->DynamicObjectPosition(static_cast<int>(std::distance(sceneObjects.begin(), hirity)), hirityPosition);
	introTrack.phone = IntroGaze(look);
	introTrack.forward = IntroGaze(activeSceneSpawn.direccion);
	introTrack.forward.pitch = 0.0f;
	introTrack.left = { introTrack.forward.yaw + glm::radians(35.0f), 0.0f };
	introTrack.hirity = IntroGaze(hirityPosition - eyes);
	if (intro.Begin(true))
	{
		// One host event for the initial players; clients joining later do not replay it.
		if (!networkGame.IsClient()) triggerHirityDialogue("intro.awake_new");
		introSeatedEyes = eyes;
		phoneFlashlightEnabled = false;
		playerSpawnCrouchPending = true;
		SetIntroEyePosition(introSeatedEyes);
		SetIntroLook(introTrack.Sample(0.0f));
	}
}

void updateDesktopIntro(float delta, bool running)
{
	if (pendingNetworkIntro && (networkGame.HasAuthoritativeRunClock() || networkGame.HasSessionPhase()))
	{
		pendingNetworkIntro = false;
		const bool hostAlreadyStarted = networkGame.HasSessionPhase()
			? !networkGame.JoinedWhileWaiting()
			: !game::intro::ShouldPresentForSession(true, true, runClock.Elapsed());
		beginDesktopIntro(!hostAlreadyStarted);
	}
	flashlightHint.Update(delta, phoneFlashlightEnabled);
	if (!intro.Active())
	{
		intro.Advance(delta, running, false); // expire completion notice
		return;
	}
	if (!IntroModeSupported() || !showPhone || !physicsWorld.HasPlayerBody())
	{
		intro.BypassUnsupportedMode();
		playerSpawnCrouchPending = false;
		return;
	}
	if (!running) return;
	if (intro.Current() == game::intro::Phase::AwaitPhone &&
		!networkGame.IsHosting() && !networkGame.IsClient() && phoneReminderStage < 2)
	{
		phoneReminderSeconds += (std::min)(delta, 0.25f);
		const float delay = phoneReminderStage == 0 ? 8.0f : 12.0f;
		if (phoneReminderSeconds >= delay &&
			triggerHirityDialogue(phoneReminderStage == 0 ? "intro.phone_reminder2" : "intro.phone_reminder3"))
		{
			++phoneReminderStage;
			phoneReminderSeconds = 0.0f;
		}
	}
	const bool wasCinematic = intro.CameraControlled();
	const bool reachedHirity = intro.Advance(delta, true, !physicsWorld.IsPlayerCrouched());
	if (wasCinematic)
		SetIntroLook(introTrack.Sample(intro.CinematicTime()));
	if (reachedHirity) IntroPhoneInstruction();
	if (!intro.ForceSeated()) playerSpawnCrouchPending = false;
}

bool desktopIntroActive() { return intro.Active(); }
bool desktopIntroCameraControlled() { return intro.CameraControlled(); }
bool desktopIntroPhoneOnDesk() { return intro.PhoneOnDesk(); }
bool desktopIntroPhoneCollected() { return intro.PhoneCollected(); }

glm::mat4 desktopIntroPhoneWorldMatrix()
{
	// The rear camera is on +Y (see HandheldDevices): rotate screen -Y towards +Z.
	glm::mat4 model = glm::translate(glm::mat4(1.0f), introPhoneCenter);
	model = glm::rotate(model, glm::radians(-90.0f), glm::vec3(1, 0, 0));
	return glm::scale(model, glm::vec3(phoneScale));
}

void skipDesktopIntroCinematic()
{
	if (intro.SkipCinematic()) IntroPhoneInstruction();
}

void interactDesktopIntro()
{
	if (intro.Current() != game::intro::Phase::AwaitPhone || !IntroModeSupported()) return;
	glm::vec3 origin, direction;
	gazeOriginAndDirection(origin, direction);
	if (glm::length(direction) < 0.001f) return;
	direction = glm::normalize(direction);
	const glm::vec3 toPhone = introPhoneCenter - origin;
	const float along = glm::dot(toPhone, direction);
	const bool hit = along > 0.0f && along <= 1.2f &&
		glm::length(toPhone - along * direction) <= 0.16f;
	collectIntroPhone(hit);
}

const char* desktopIntroNotice()
{
	// Persistent from the end of the cinematic until the pickup is confirmed, with the control in use.
	if (intro.Current() == game::intro::Phase::AwaitPhone) {
		static std::string prompt;
		prompt = app::input::FormatPrompt("RECOGE EL MÓVIL | Míralo de cerca y pulsa E");
		return prompt.c_str();
	}
	return nullptr;
}

bool desktopFlashlightNoticePending() { return flashlightHint.Pending(); }
float desktopFlashlightNoticeAlpha() { return flashlightHint.Alpha(); }
float desktopFlashlightNoticeLift() { return flashlightHint.Lift(); }
void setDesktopPhoneScreenTexture(unsigned int texture) { phoneScreenTexture = texture; }
unsigned int desktopPhoneScreenTexture() { return phoneScreenTexture; }

const char* desktopIntroPrompt()
{
	switch (intro.Current())
	{
	case game::intro::Phase::Cinematic: return "Despertando... [Espacio] Saltar animacion";
	case game::intro::Phase::AwaitPhone: return "OBJETIVO: Recoge el movil [E]";
	default:
		return nullptr;   // after the pickup, the phone notification is the only flashlight hint
	}
}
