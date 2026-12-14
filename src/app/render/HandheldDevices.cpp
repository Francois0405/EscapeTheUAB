#include "src/app/AppIncludes.h"
#include "src/app/state/SceneState.h"
#include "src/app/state/RenderState.h"
#include "src/app/state/PlayerState.h"
#include "src/app/state/GameplayState.h"
#include "src/app/state/VrState.h"
#include "src/app/render/HandheldDevices.h"
#include "src/app/adapters/InteractionAdapters.h"
#include "src/app/adapters/PlayerAdapters.h"
#include "src/app/input/CursorCapture.h"

namespace
{
glm::mat4 phoneLocalMatrix(float lift)
{
	const float idle = idleSwayIntensity;
	const float bob = walkWeight * walkSwayIntensity;
	glm::mat4 matriz(1.0f);
	// Raised: left of the crosshair, close and almost upright, so the screen can be read at 360 lines.
	matriz = glm::translate(matriz, glm::mix(phonePosition, glm::vec3(-0.145f, -0.035f, -0.34f), lift) + glm::vec3(
		std::sin(walkPhase) * bob * 0.45f,
		std::sin(fpsTime * 1.4f) * idle + std::abs(std::sin(walkPhase)) * bob, 0.0f) * (1.0f - 0.7f * lift));
	matriz = glm::rotate(matriz, glm::radians(phoneRotation.x) + std::sin(fpsTime * 1.4f) * idle + mouseSwayY, glm::vec3(1, 0, 0));
	matriz = glm::rotate(matriz, glm::radians(phoneRotation.y) - std::sin(walkPhase) * bob * 0.8f - mouseSwayX, glm::vec3(0, 1, 0));
	matriz = glm::rotate(matriz, glm::radians(glm::mix(phoneRotation.z, -3.0f, lift)) + std::cos(walkPhase) * bob * 0.4f, glm::vec3(0, 0, 1));
	return glm::scale(matriz, glm::vec3(phoneScale));
}
}

glm::mat4 currentPhoneLocalMatrix() { return phoneLocalMatrix(0.0f); }
glm::mat4 raisedPhoneLocalMatrix(float lift) { return phoneLocalMatrix(lift); }

void updatePhoneFlashlight(const glm::mat4& matrizMovilMundo)
{
	constexpr int idx = 3;
	auto& luz = llumGL[idx];
	if (!phoneFlashlightEnabled || !showPhone || !fpsModeActive() || sceneEditor.IsEnabled())
	{ luz.encesa = false; return; }

	const bool desktopLight = !openXrManager.IsSessionRunning();
	glm::vec3 origen(0.0f), direccion(0.0f);
	if (desktopLight)
	{
		// Desktop: the UV atlas identifies +Y as the screen and -Y as the rear.
		// The rear camera artwork is near (+0.30,-0.08,-1.15) in model units.
		// Place the emitter just outside the rear geometry (min Y = -0.114278).
		origen = glm::vec3(matrizMovilMundo * glm::vec4(0.30f, -0.15f, -1.15f, 1.0f));
		const glm::vec3 normal = glm::vec3(matrizMovilMundo * glm::vec4(0,-1,0,0));
		const float normalLength = glm::length(normal);
		if (!std::isfinite(normalLength) || normalLength < 1e-5f) { luz.encesa = false; return; }
		direccion = normal / normalLength;
		// Never move the emitter back to the player's face. If the viewmodel
		// penetrates a real wall, suppress the beam until the LED is clear.
		const glm::vec3 ojo(glm::inverse(ViewMatrix)[3]);
		const glm::vec3 toLed = origen - ojo;
		const float distance = glm::length(toLed);
		if (!std::isfinite(distance) || distance < 1e-5f) { luz.encesa = false; return; }
		if (physicsWorld.ObstacleDistanceOnRay(ojo, toLed / distance, distance) < distance - 0.001f)
		{ luz.encesa = false; return; }
	}
	else
	{
		// Existing PC OpenXR controller path, unchanged.
		const glm::vec3 ledLocal(0.614f, 0.068f, -1.412f);
		origen = glm::vec3(matrizMovilMundo * glm::vec4(ledLocal, 1.0f));
		const glm::vec3 frenteTelefono = glm::normalize(glm::vec3(matrizMovilMundo * glm::vec4(0, -1, 0, 0)));
		glm::vec3 mirada = glm::vec3(glm::inverse(ViewMatrix) * glm::vec4(0, 0, -1, 0));
		if (glm::length(mirada) < 0.0001f) { luz.encesa = false; return; }
		mirada = glm::normalize(mirada);
		direccion = glm::normalize(glm::mix(frenteTelefono, mirada, 0.68f));
	}

	luz.encesa = true;
	luz.posicio = { origen.x, origen.y, origen.z, 1.0 };
	if (desktopLight) luz.difusa = { 0.67f, 0.69f, 0.65f, 1.0f };
	else luz.difusa = { 0.88f, 0.90f, 0.84f, 1.0f };
	// La fuente pequeña del móvil produce reflejos demasiado concentrados en superficies
	// brillantes; deja que cada material module un especular moderado.
	if (desktopLight) luz.especular = { 0.055f, 0.060f, 0.055f, 1.0f };
	else luz.especular = { 0.13f, 0.14f, 0.13f, 1.0f };
	// Caída progresiva: conserva alcance, pero evita que la intensidad sea casi constante
	// al aproximar la fuente a una superficie.
	luz.atenuacio.a = desktopLight ? 0.040 : 0.035;
	luz.atenuacio.b = desktopLight ? 0.18 : 0.12;
	luz.atenuacio.c = desktopLight ? 1.15 : 1.0;
	luz.restringida = true;
	luz.spotdirection = { direccion.x, direccion.y, direccion.z, 0.0 };
	luz.spotcoscutoff = std::cos(glm::radians(desktopLight ? 48.0f : 55.0f));
	// Sin meseta interior: el shader interpola suavemente desde el eje hasta el borde.
	luz.spotInnerCosCutoff = 1.0f;
	luz.spotexponent = desktopLight ? 1.35f : 1.6f;
	luz.areaSource = false;
}

// Iluminacio() sube las luces antes de que la linterna se ancle al movil: sin esto iria un fotograma
// (o un ojo) por detras.
void uploadPhoneFlashlight()
{
	LLUM luz = llumGL[3];
	if (!ifixe)
	{	// con luz ligada a la camara el shader espera la posicion en coordenadas de vista
		const glm::vec4 vista = ViewMatrix * glm::vec4(luz.posicio.x, luz.posicio.y, luz.posicio.z, luz.posicio.w);
		luz.posicio = { vista.x, vista.y, vista.z, vista.w };
	}
	SubirLlum(shader_programID, 3, luz);
}

bool leftControllerWorldMatrix(glm::mat4& matrizMundo)
{
	if (!openXrManager.IsSessionRunning()) return false;

	vr::XrPose poseMandoIzq;
	if (!openXrManager.ControllerAimPose(0, poseMandoIzq)) return false;

	const glm::vec3 pies = physicsWorld.HasPlayerBody() ? physicsWorld.PlayerFeetPosition() : feetPositionFromCamera();
	const glm::vec3 frenteFPS(static_cast<float>(n[0] - opvN.x), static_cast<float>(n[1] - opvN.y), static_cast<float>(n[2] - opvN.z));
	const vr::Anchor anclaje = vr::PlayerAnchor(pies, frenteFPS,
		openXrManager.ReferenceSpaceHandle() == vr::ReferenceSpaceKind::Floor, physicsWorld.PlayerEyeHeight());

	const glm::mat4 vistaMando = vr::VrEyeViewMatrix(poseMandoIzq, anclaje);
	matrizMundo = glm::inverse(vistaMando);
	return true;
}

void drawVrControllerRay()
{
	if (!openXrManager.IsSessionRunning() || eixos_programID == 0) return;

	vr::XrPose controllerPose;
	if (!openXrManager.ControllerAimPose(1, controllerPose)) return; // Solo mando derecho (1)

	glm::vec3 origen, direccion;
	gazeOriginAndDirection(origen, direccion);
	direccion = glm::normalize(direccion);

	// Longitud del láser (mismo alcance que el agarre/interacción)
	const float alcance = std::max(physics::PhysicsScene::AlcanceDeAgarre, glb::RADIO_INTERACCION);
	const glm::vec3 destino = origen + direccion * alcance;

	// Color RGBA: verde si estás agarrando o apuntando a algo interactuable; cian por defecto
	const InteractionTarget objetivo = findCurrentInteractionTarget();
	const bool resaltado = physicsScene->HasGrab() || objetivo.accion != InteractionAction::None;
	const float r = resaltado ? 0.1f : 0.0f;
	const float g = resaltado ? 1.0f : 0.85f;
	const float b = resaltado ? 0.2f : 1.0f;
	const float a = 1.0f;

	// 7 floats por vértice: pos (vec3) + color (vec4)
	const float vertices[] = {
		origen.x,  origen.y,  origen.z,  r, g, b, a,
		destino.x, destino.y, destino.z, r, g, b, a
	};

	if (rayVao == 0)
	{
		glGenVertexArrays(1, &rayVao);
		glGenBuffers(1, &rayVbo);
		glBindVertexArray(rayVao);
		glBindBuffer(GL_ARRAY_BUFFER, rayVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_DYNAMIC_DRAW);

		// location = 0 -> vec3 posición
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)0);

		// location = 1 -> vec4 color
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), (void*)(3 * sizeof(float)));
	}
	else
	{
		glBindVertexArray(rayVao);
		glBindBuffer(GL_ARRAY_BUFFER, rayVbo);
		glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(vertices), vertices);
	}

	glUseProgram(eixos_programID);
	glUniformMatrix4fv(glcache::UniformLocation(eixos_programID, "projectionMatrix"), 1, GL_FALSE, &ProjectionMatrix[0][0]);
	glUniformMatrix4fv(glcache::UniformLocation(eixos_programID, "viewMatrix"), 1, GL_FALSE, &ViewMatrix[0][0]);

	glLineWidth(2.5f);
	renderMetrics::DrawArrays(GL_LINES, 0, 2);
	glLineWidth(1.0f);

	glBindVertexArray(0);
	glUseProgram(shader_programID);
}
