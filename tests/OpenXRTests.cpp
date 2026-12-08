// OpenXRTests.cpp
// -----------------------------------------------------------------------------
// Pruebas de OpenXRManager que NO necesitan visor ni ventana. Se ejecutan igual con y sin OpenXR
// compilado:
//   * sin OpenXR   -> Activar() debe decir "NoCompilado" y no hacer nada.
//   * con OpenXR   -> en una maquina sin runtime/visor debe fallar con un motivo claro, sin colgarse
//                     ni dejar recursos vivos. Si la maquina SI tiene runtime y visor, esas comprobaciones
//                     se saltan (no se puede suponer que no lo hay).
//
// NO se prueba aqui (requiere un casco real, ver docs/OPENXR.md): crear la sesion, eventos reales,
// version de OpenGL aceptada por Quest Link, bucle de fotogramas.
// -----------------------------------------------------------------------------
#include "src/vr/OpenXRManager.h"
#include "src/vr/VrInputState.h"
#include "src/vr/VrSpaceTransforms.h"
#include "src/gameplay/player/VrMovement.h"

#include <cmath>
#include <iostream>

using namespace vr;

namespace
{
	int fallos = 0;
	void comprobar(bool condicion, const char* caso)
	{
		if (!condicion) { std::cerr << "FALLO: " << caso << '\n'; ++fallos; }
	}

	bool EsFallo(OpenXrState e)
	{
		return e == OpenXrState::NoRuntime || e == OpenXrState::NoHeadset || e == OpenXrState::MissingOpenGLExtension ||
			e == OpenXrState::OpenGLTooOld || e == OpenXrState::Error;
	}
}

int main()
{
	comprobar(vr::space::HasValidViewTracking(true, true, 2, 2),
		"cabeza solo valida cuando posicion y orientacion estan disponibles para ambos ojos");
	comprobar(!vr::space::HasValidViewTracking(false, true, 2, 2),
		"pose sin posicion valida no se reutiliza para renderizar ni mover al jugador");
	comprobar(!vr::space::HasValidViewTracking(true, true, 1, 2),
		"un conteo parcial de vistas no se acepta como frame estereo");
	comprobar(!vr::space::IsUsablePose(glm::vec3(NAN, 0, 0), glm::quat(1, 0, 0, 0)) &&
		!vr::space::IsUsablePose(glm::vec3(0), glm::quat(0, 0, 0, 0)),
		"poses no finitas o con orientacion degenerada se rechazan");

	bool wasDown = false;
	const vr::input::ButtonEdges pressed = vr::input::UpdateButton(true, true, wasDown);
	comprobar(pressed.down && pressed.pressed && !pressed.released, "action activa genera un borde de pulsacion");
	const vr::input::ButtonEdges inactive = vr::input::UpdateButton(false, false, wasDown);
	comprobar(!inactive.down && !inactive.pressed && !inactive.released && !wasDown,
		"action inactiva reinicia sin simular liberacion");
	const vr::input::ButtonEdges reconnected = vr::input::UpdateButton(true, false, wasDown);
	comprobar(!reconnected.released, "reconectar una action no genera un lanzamiento falso");
	wasDown = true;
	const vr::input::ButtonEdges released = vr::input::UpdateButton(true, false, wasDown);
	comprobar(released.released && !released.down, "liberacion rastreada genera el borde de lanzamiento");
	wasDown = false;
	const vr::input::ButtonEdges analogIdle = vr::input::UpdateAnalogButton(true, 0.4f, wasDown);
	comprobar(!analogIdle.down && !analogIdle.pressed, "gatillo analogico por debajo del umbral no pulsa");
	const vr::input::ButtonEdges analogPressed = vr::input::UpdateAnalogButton(true, 0.7f, wasDown);
	comprobar(analogPressed.down && analogPressed.pressed, "gatillo analogico sobre el umbral produce pulsacion");
	const vr::input::ButtonEdges analogInactive = vr::input::UpdateAnalogButton(false, 1.0f, wasDown);
	comprobar(!analogInactive.down && !analogInactive.released && !wasDown,
		"gatillo analogico inactivo reinicia sin simular liberacion");

	const vr::input::Stick centered = vr::input::ApplyRadialDeadzone(0.1f, 0.1f, 0.15f);
	comprobar(centered.x == 0.0f && centered.y == 0.0f, "stick dentro de la deadzone queda neutral");
	const vr::input::Stick forward = vr::input::ApplyRadialDeadzone(0.0f, 1.0f, 0.15f);
	comprobar(std::abs(forward.x) < 1e-5f && std::abs(forward.y - 1.0f) < 1e-5f,
		"stick hacia delante conserva magnitud normalizada");
	const float halfTurn = 1.57079632679f;
	const glm::vec3 yawPivot(1.0f, 2.0f, 3.0f);
	const glm::vec3 yawPoint = vr::space::RotatePositionAroundYaw(yawPivot + glm::vec3(1, 0, 0), yawPivot, halfTurn);
	comprobar(glm::length(yawPoint - (yawPivot + glm::vec3(0, 0, -1))) < 1e-5f,
		"yaw virtual rota posicion de mando alrededor del pivot de cabeza");
	comprobar(glm::length(vr::space::RotatePositionAroundYaw(yawPivot, yawPivot, halfTurn) - yawPivot) < 1e-5f,
		"yaw virtual conserva la posicion de cabeza en el pivot");
	const float oppositeTurn = 3.14159265359f;
	const glm::vec3 headBeforeTurn(0.35f, 1.62f, -0.8f);
	const glm::vec3 handBeforeTurn = headBeforeTurn + glm::vec3(0.28f, -0.4f, -0.5f);
	const vr::space::RigPose headAfter180 = vr::space::ApplyVirtualRig(
		{headBeforeTurn, glm::quat(1, 0, 0, 0)}, headBeforeTurn, oppositeTurn, glm::vec3(0.0f));
	const vr::space::RigPose handAfter180 = vr::space::ApplyVirtualRig(
		{handBeforeTurn, glm::quat(1, 0, 0, 0)}, headBeforeTurn, oppositeTurn, glm::vec3(0.0f));
	comprobar(glm::length(headAfter180.position - headBeforeTurn) < 1e-5f &&
		std::abs(glm::length(handAfter180.position - headAfter180.position) - glm::length(handBeforeTurn - headBeforeTurn)) < 1e-5f,
		"giro artificial de 180 grados no traslada cabeza ni cambia la distancia mano-cabeza");
	for (const float yaw : {halfTurn, oppositeTurn}) {
		vr::space::VirtualOriginTransform origin;
		const glm::vec3 playerOffset(1.0f, 0.0f, -2.0f);
		const glm::vec3 headFrame0(1.23f, 1.6f, -0.4f);
		const glm::vec3 physicalDelta(0.02f, 0.0f, 0.0f);
		const glm::vec3 virtualHeadFrame0 = vr::space::ApplyVirtualOrigin(
			{headFrame0, glm::quat(1, 0, 0, 0)}, origin, playerOffset).position;
		vr::space::ApplyVirtualTurn(origin, headFrame0, yaw);
		const glm::vec3 virtualHeadAfterTurn = vr::space::ApplyVirtualOrigin(
			{headFrame0, glm::quat(1, 0, 0, 0)}, origin, playerOffset).position;
		const glm::vec3 virtualHeadFrame1 = vr::space::ApplyVirtualOrigin(
			{headFrame0 + physicalDelta, glm::quat(1, 0, 0, 0)}, origin, playerOffset).position;
		const glm::vec3 expectedDelta = vr::space::RotatePositionAroundYaw(physicalDelta, glm::vec3(0.0f), yaw);
		const glm::vec3 explicitExpected = yaw == halfTurn ? glm::vec3(0.0f, 0.0f, -0.02f) : glm::vec3(-0.02f, 0.0f, 0.0f);
		const glm::vec3 oldFrame0 = vr::space::ApplyVirtualRig(
			{headFrame0, glm::quat(1, 0, 0, 0)}, headFrame0, yaw, playerOffset).position;
		const glm::vec3 oldFrame1 = vr::space::ApplyVirtualRig(
			{headFrame0 + physicalDelta, glm::quat(1, 0, 0, 0)}, headFrame0 + physicalDelta, yaw, playerOffset).position;
		comprobar(glm::length(virtualHeadAfterTurn - virtualHeadFrame0) < 1e-5f,
			"giro artificial reancla el origen sin saltar la cabeza virtual");
		comprobar(glm::length(expectedDelta - explicitExpected) < 1e-5f &&
			glm::length((virtualHeadFrame1 - virtualHeadAfterTurn) - explicitExpected) < 1e-5f,
			"desplazamiento fisico de 2 cm sigue el yaw persistente (90/180 grados)");
		comprobar(glm::length((oldFrame1 - oldFrame0) - physicalDelta) < 1e-5f &&
			glm::length((oldFrame1 - oldFrame0) - expectedDelta) > 0.01f,
			"contraejemplo del pivote por frame: 2 cm raw siguen en X tras yaw 90/180");
	}
	{
		vr::space::VirtualOriginTransform origin;
		const glm::vec3 rawHead(0.7f, 1.6f, -0.3f), recenterDelta(rawHead.x, 0.0f, rawHead.z);
		vr::space::ApplyVirtualTurn(origin, rawHead, halfTurn);
		const glm::vec3 virtualBefore = vr::space::ApplyVirtualOrigin(
			{rawHead, glm::quat(1, 0, 0, 0)}, origin, glm::vec3(0.0f)).position;
		vr::space::RebaseVirtualOrigin(origin, recenterDelta);
		const glm::vec3 virtualAfter = vr::space::ApplyVirtualOrigin(
			{rawHead - recenterDelta, glm::quat(1, 0, 0, 0)}, origin, glm::vec3(0.0f)).position;
		comprobar(glm::length(virtualAfter - virtualBefore) < 1e-5f,
			"recentrar el espacio raw conserva la posicion virtual bajo yaw persistente");
	}
	const glm::quat yawOrientation = vr::space::RotateOrientationByYaw(glm::quat(1, 0, 0, 0), halfTurn);
	const glm::vec3 yawForward = yawOrientation * glm::vec3(0, 0, -1);
	comprobar(glm::length(yawForward - glm::vec3(-1, 0, 0)) < 1e-5f,
		"yaw virtual rota orientacion de aim en la misma convencion que la posicion");
	vr::input::SnapTurnState snap;
	const float thirtyDegrees = 0.5235987756f;
	comprobar(vr::input::UpdateSnapTurn(snap, true, 0.9f) == 0.0f,
		"snap turn requiere recentrar tras activarse");
	vr::input::UpdateSnapTurn(snap, true, 0.0f);
	comprobar(std::abs(vr::input::UpdateSnapTurn(snap, true, 0.9f) + thirtyDegrees) < 1e-5f,
		"stick derecho a la derecha gira 30 grados una vez");
	comprobar(vr::input::UpdateSnapTurn(snap, true, 0.9f) == 0.0f,
		"mantener el stick no repite el giro");
	vr::input::UpdateSnapTurn(snap, true, 0.0f);
	comprobar(std::abs(vr::input::UpdateSnapTurn(snap, true, -0.9f) - thirtyDegrees) < 1e-5f,
		"stick izquierdo gira 30 grados en sentido contrario");
	comprobar(vr::input::UpdateSnapTurn(snap, false, 0.9f) == 0.0f,
		"perder foco neutraliza y rearma snap turn");

	// --- Locomocion virtual (VR-LOCO-01..04): rig compartido por Quest y escritorio ---
	{
		using vr::space::RigPose;
		const auto closeTo = [](const glm::vec3& a, const glm::vec3& b) { return glm::length(a - b) < 1e-4f; };
		const glm::vec3 head(0.4f, 1.6f, -0.7f);          // la cabeza NO esta en el origen del espacio de tracking
		const glm::vec3 offset(2.0f, 0.0f, -5.0f);        // desplazamiento de la fisica del jugador
		const glm::vec3 eyeSeparation(0.032f, 0.0f, 0.0f); // semi-IPD en el eje X de la cabeza
		const float angles[] = {0.0f, 1.57079632679f, 3.14159265359f, 4.71238898038f};

		for (const float yaw : angles) {
			// Giro virtual: la posicion de la cabeza no se desplaza (solo se suma la fisica), ni orbita el origen.
			const RigPose headPose = vr::space::ApplyVirtualRig({head, glm::quat(1, 0, 0, 0)}, head, yaw, offset);
			comprobar(closeTo(headPose.position, head + offset), "girar no traslada la cabeza (sin orbita alrededor del origen)");

			// Ojos: la separacion interocular sigue al yaw (eje lateral de la cabeza virtual).
			const RigPose eye = vr::space::ApplyVirtualRig({head + eyeSeparation, glm::quat(1, 0, 0, 0)}, head, yaw, offset);
			const glm::vec3 lateral = eye.orientation * glm::vec3(1, 0, 0);
			comprobar(closeTo(eye.position - headPose.position, lateral * 0.032f), "los ojos se separan a lo largo del eje lateral girado");
			comprobar(std::abs(glm::length(eye.position - headPose.position) - 0.032f) < 1e-5f, "el giro conserva la separacion interocular");

			// Mando: posicion y rayo giran juntos alrededor de la cabeza (coherencia de manos y raycasts).
			const glm::vec3 handRaw = head + glm::vec3(0.3f, -0.4f, -0.5f);
			const RigPose hand = vr::space::ApplyVirtualRig({handRaw, glm::quat(1, 0, 0, 0)}, head, yaw, offset);
			comprobar(std::abs(glm::length(hand.position - headPose.position) - glm::length(handRaw - head)) < 1e-4f,
				"la distancia mano-cabeza se conserva al girar");
			const glm::vec3 rayEnd = hand.position + hand.orientation * glm::vec3(0, 0, -2);
			const glm::vec3 expectedEnd = vr::space::RotatePositionAroundYaw(handRaw + glm::vec3(0, 0, -2), head, yaw) + offset;
			comprobar(closeTo(rayEnd, expectedEnd), "el raycast gira con la mano, sin yaw duplicado");

			// Yaw aplicado exactamente una vez: la orientacion resultante tiene el yaw pedido, ni 0 ni 2x.
			const glm::vec3 forward = headPose.orientation * glm::vec3(0, 0, -1);
			const float measuredYaw = std::atan2(-forward.x, -forward.z);
			const float expectedYaw = yaw;
			comprobar(std::abs(std::remainder(measuredYaw - expectedYaw, 6.28318530718f)) < 1e-4f, "yaw virtual aplicado una sola vez");

			// Direccion horizontal de la cabeza con yaw fisico + virtual, con y sin inclinacion vertical.
			for (const float pitch : {0.0f, 0.6f, -0.6f, 1.45f, -1.45f}) {
				const glm::quat tilt = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(pitch, glm::vec3(1, 0, 0));
				const glm::vec3 flat = vr::space::HorizontalHeadForward(tilt);
				const glm::vec3 expected(-std::sin(yaw), 0.0f, -std::cos(yaw));
				comprobar(std::abs(flat.y) < 1e-6f, "mirar arriba o abajo no genera movimiento vertical");
				comprobar(closeTo(flat, expected), "adelante sigue la mirada horizontal con cualquier inclinacion");
			}
			// Mirar exactamente arriba/abajo no invierte ni descontrola la direccion.
			const glm::quat straightDown = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(-1.5707963f, glm::vec3(1, 0, 0));
			comprobar(closeTo(vr::space::HorizontalHeadForward(straightDown), glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw))),
				"mirando hacia abajo se conserva la direccion de avance");
		}

		// Stick izquierdo en el plano del juego (x derecha, y adelante): cuatro rumbos, atras, lateral y diagonal.
		const glm::vec2 headings[] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
		for (const glm::vec2& heading : headings) {
			const glm::vec2 right(heading.y, -heading.x);
			const auto near2 = [](const glm::vec2& a, const glm::vec2& b) { return glm::length(a - b) < 1e-5f; };
			comprobar(near2(gameplay::player::VrMovementVector({0, 1}, heading), heading), "stick adelante avanza hacia la mirada");
			comprobar(near2(gameplay::player::VrMovementVector({0, -1}, heading), -heading), "stick atras retrocede");
			comprobar(near2(gameplay::player::VrMovementVector({1, 0}, heading), right), "stick derecha es lateral derecho de la mirada");
			comprobar(near2(gameplay::player::VrMovementVector({-1, 0}, heading), -right), "stick izquierda es lateral izquierdo de la mirada");
			comprobar(std::abs(glm::length(gameplay::player::VrMovementVector({1, 1}, heading)) - 1.0f) < 1e-5f,
				"el movimiento diagonal se normaliza a 1");
		}

		// Snap turn: 30 grados, solo se acumula yaw; ninguna traslacion de la cabeza.
		vr::input::SnapTurnState snapNoMove;
		vr::input::UpdateSnapTurn(snapNoMove, true, 0.0f);
		float accumulated = 0.0f;
		for (int i = 0; i < 12; ++i) {
			accumulated += vr::input::UpdateSnapTurn(snapNoMove, true, 0.9f);
			vr::input::UpdateSnapTurn(snapNoMove, true, 0.0f);
		}
		comprobar(std::abs(std::remainder(accumulated + 2.0f * 3.14159265359f, 6.28318530718f)) < 1e-4f, "12 giros de 30 grados completan 360");
		const RigPose afterTurns = vr::space::ApplyVirtualRig({head, glm::quat(1, 0, 0, 0)}, head, accumulated, offset);
		comprobar(closeTo(afterTurns.position, head + offset), "tras 360 grados de snap turn la cabeza no se ha movido");
		comprobar(std::abs(vr::input::UpdateSnapTurn(snapNoMove, true, 0.5f)) < 1e-6f, "histeresis: 0.5 no dispara giro");
	}

	// --- VR-LOCO-05: giro suave (smooth turn) ---
	{
		using namespace vr::input;
		const auto degrees = [](float radians) { return radians * 57.29577951f; };
		TurnSettings settings;  // por defecto: smooth, 90 deg/s, zona muerta 0.15
		comprobar(settings.mode == TurnMode::Smooth, "el modo por defecto es smooth turn");
		comprobar(std::abs(settings.smoothDegreesPerSecond - 90.0f) < 1e-6f && std::abs(settings.deadzone - 0.15f) < 1e-6f,
			"valores por defecto 90 deg/s y zona muerta 0.15");

		// Independencia de la frecuencia: 1 s de deflexion completa da 90 grados a 72 y a 90 Hz (y a 60/120).
		for (const int hz : {60, 72, 90, 120}) {
			SnapTurnState st;
			float total = 0.0f;
			for (int i = 0; i < hz; ++i) total += UpdateTurn(st, settings, true, 1.0f, 1.0f / hz);
			comprobar(std::abs(degrees(total) + 90.0f) < 0.01f, "1 s de stick a la derecha gira 90 grados a la derecha, sin depender de los FPS");
		}
		// Direccion: derecha => yaw negativo (gira a la derecha); izquierda => positivo.
		comprobar(SmoothTurnRadians(1.0f, 0.01f, settings) < 0.0f, "stick a la derecha: yaw negativo (giro a la derecha)");
		comprobar(SmoothTurnRadians(-1.0f, 0.01f, settings) > 0.0f, "stick a la izquierda: yaw positivo (giro a la izquierda)");
		const glm::quat turnedRight = glm::angleAxis(SmoothTurnRadians(1.0f, 1.0f, settings), glm::vec3(0, 1, 0));
		comprobar((turnedRight * glm::vec3(0, 0, -1)).x > 0.0f, "girar a la derecha mueve la mirada hacia +X (derecha del jugador)");
		// Zona muerta y proporcionalidad.
		comprobar(SmoothTurnRadians(0.15f, 0.1f, settings) == 0.0f && SmoothTurnRadians(-0.10f, 0.1f, settings) == 0.0f,
			"dentro de la zona muerta no hay giro (sin deriva)");
		const float half = SmoothTurnRadians(0.575f, 1.0f / 72.0f, settings);
		const float full = SmoothTurnRadians(1.0f, 1.0f / 72.0f, settings);
		comprobar(std::abs(half / full - 0.5f) < 1e-4f, "el giro es proporcional a la deflexion analogica tras la zona muerta");
		// Rango de velocidad.
		TurnSettings fast = settings; fast.smoothDegreesPerSecond = 500.0f;
		TurnSettings slow = settings; slow.smoothDegreesPerSecond = 1.0f;
		comprobar(std::abs(degrees(SmoothTurnRadians(1.0f, 0.05f, fast)) + 9.0f) < 0.01f, "velocidad maxima limitada a 180 deg/s");
		comprobar(std::abs(degrees(SmoothTurnRadians(1.0f, 0.05f, slow)) + 2.25f) < 0.01f, "velocidad minima limitada a 45 deg/s");
		// Parada al soltar / perder foco, y entradas invalidas.
		SnapTurnState st;
		comprobar(UpdateTurn(st, settings, true, 0.0f, 1.0f / 72.0f) == 0.0f, "stick centrado: el giro se detiene");
		comprobar(UpdateTurn(st, settings, false, 1.0f, 1.0f / 72.0f) == 0.0f, "sin foco/seguimiento no hay giro");
		comprobar(SmoothTurnRadians(NAN, 0.01f, settings) == 0.0f && SmoothTurnRadians(1.0f, NAN, settings) == 0.0f, "entradas no finitas no giran");
		comprobar(std::abs(SmoothTurnRadians(1.0f, 5.0f, settings)) <= std::abs(SmoothTurnRadians(1.0f, 0.1f, settings)) + 1e-6f,
			"un frame muy largo no produce un salto grande");

		// Ausencia de traslaciones: tras girar de forma continua la cabeza sigue en su sitio y las manos giran con ella.
		const glm::vec3 head(0.4f, 1.6f, -0.7f), offset(1.0f, 0.0f, 2.0f);
		float yaw = 0.0f;
		for (int i = 0; i < 90; ++i) yaw += UpdateTurn(st, settings, true, 1.0f, 1.0f / 90.0f);
		const vr::space::RigPose h = vr::space::ApplyVirtualRig({head, glm::quat(1, 0, 0, 0)}, head, yaw, offset);
		comprobar(glm::length(h.position - (head + offset)) < 1e-4f, "giro continuo: la cabeza no se desplaza");
		const glm::vec3 handRaw = head + glm::vec3(0.25f, -0.35f, -0.45f);
		const vr::space::RigPose hand = vr::space::ApplyVirtualRig({handRaw, glm::quat(1, 0, 0, 0)}, head, yaw, offset);
		comprobar(std::abs(glm::length(hand.position - h.position) - glm::length(handRaw - head)) < 1e-4f, "giro continuo: la mano conserva su posicion relativa a la cabeza");
		comprobar(glm::length((hand.orientation * glm::vec3(0, 0, -1)) - (h.orientation * glm::vec3(0, 0, -1))) < 1e-4f,
			"giro continuo: el rayo de la mano gira igual que la mirada (sin yaw duplicado)");

		// Giro y avance simultaneos: el avance sigue a la mirada ya girada y el giro no altera la magnitud.
		const glm::quat gaze = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
		const glm::vec3 flat = vr::space::HorizontalHeadForward(gaze);
		const glm::vec2 game2d(flat.x, -flat.z);  // plano horizontal del juego (x derecha, y adelante)
		const glm::vec2 move = gameplay::player::VrMovementVector({0.0f, 1.0f}, game2d);
		comprobar(std::abs(glm::length(move) - 1.0f) < 1e-5f && glm::length(move - game2d) < 1e-5f, "avanzar mientras se gira sigue la mirada actual");

		// Snap turn sigue disponible como opcion de confort mediante UpdateTurn.
		TurnSettings snapSettings; snapSettings.mode = TurnMode::Snap;
		SnapTurnState snapState;
		UpdateTurn(snapState, snapSettings, true, 0.0f, 1.0f / 72.0f);
		comprobar(std::abs(degrees(UpdateTurn(snapState, snapSettings, true, 0.9f, 1.0f / 72.0f)) + 30.0f) < 1e-3f, "snap turn de 30 grados sigue disponible");
		// Cambiar de snap a smooth no deja el giro armado ni produce un salto.
		comprobar(UpdateTurn(snapState, settings, true, 0.0f, 1.0f / 72.0f) == 0.0f, "cambiar de modo no produce un giro espurio");

		// Preferencias: ida y vuelta, limites y ciclo de velocidad.
		TurnSettings saved; saved.mode = TurnMode::Snap; saved.smoothDegreesPerSecond = 135.0f; saved.deadzone = 0.2f;
		const TurnSettings loaded = ParseTurnSettings(SerializeTurnSettings(saved));
		comprobar(loaded.mode == TurnMode::Snap && std::abs(loaded.smoothDegreesPerSecond - 135.0f) < 1e-3f && std::abs(loaded.deadzone - 0.2f) < 1e-3f,
			"las preferencias de giro se guardan y se leen");
		const TurnSettings clamped = ParseTurnSettings("mode=smooth\nsmooth_degrees_per_second=9999\ndeadzone=-3\n");
		comprobar(clamped.smoothDegreesPerSecond == 180.0f && clamped.deadzone >= 0.05f, "valores fuera de rango se limitan al leer");
		comprobar(ParseTurnSettings("basura").mode == TurnMode::Smooth, "un archivo ilegible vuelve a smooth turn por defecto");
		float speed = 45.0f; float seen[4];
		for (float& value : seen) { speed = NextSmoothSpeed(speed); value = speed; }
		comprobar(seen[0] == 90.0f && seen[1] == 135.0f && seen[2] == 180.0f && seen[3] == 45.0f, "el ciclo de velocidad recorre 45, 90, 135, 180");
	}

	// --- VR-LOCO-06 / VR-COMFORT-01: estabilidad del giro, perfiles y vineta ---
	{
		using namespace vr::input;
		const float twoPi = 6.28318530718f;
		TurnSettings settings;  // 90 deg/s
		// Una vuelta completa con el stick a fondo dura ~4 s, a 72 y a 90 Hz, en ambos sentidos y sin frenarse en vueltas consecutivas.
		for (const int hz : {72, 90}) {
			for (const float direction : {1.0f, -1.0f}) {
				SnapTurnState st;
				for (int lap = 0; lap < 4; ++lap) {
					float turned = 0.0f; int frames = 0;
					while (std::abs(turned) < twoPi && frames < 10000) { turned += UpdateTurn(st, settings, true, direction, 1.0f / hz); ++frames; }
					const float seconds = static_cast<float>(frames) / hz;
					comprobar(std::abs(seconds - 4.0f) <= 1.5f / hz + 1e-3f, "una vuelta de 360 grados a 90 deg/s dura ~4 s (sin frenarse en vueltas sucesivas)");
					comprobar((direction > 0.0f) == (turned < 0.0f), "el sentido del giro continuo se conserva vuelta tras vuelta");
				}
			}
		}
		// El giro no depende del desplazamiento simultaneo ni de la frecuencia de entrada del stick.
		SnapTurnState st;
		float withMove = 0.0f, without = 0.0f;
		for (int i = 0; i < 72; ++i) { withMove += UpdateTurn(st, settings, true, 1.0f, 1.0f / 72.0f); without += UpdateTurn(st, settings, true, 1.0f, 1.0f / 72.0f); }
		comprobar(std::abs(withMove - without) < 1e-6f, "girar mientras se avanza no cambia la velocidad angular");
		// Conservacion de la posicion de la cabeza al acumular muchas vueltas.
		const glm::vec3 head(0.4f, 1.6f, -0.7f);
		float yaw = 0.0f;
		for (int i = 0; i < 72 * 12; ++i) yaw += UpdateTurn(st, settings, true, -0.8f, 1.0f / 72.0f);
		comprobar(glm::length(vr::space::ApplyVirtualRig({head, glm::quat(1, 0, 0, 0)}, head, yaw, glm::vec3(0.0f)).position - head) < 1e-4f,
			"tras varias vueltas la posicion de la cabeza no se ha movido");

		// Perfiles de confort.
		const ComfortSettings balanced = ProfileSettings(ComfortProfile::Balanced), comfort = ProfileSettings(ComfortProfile::Comfort), freeProfile = ProfileSettings(ComfortProfile::Free);
		comprobar(balanced.turn.mode == TurnMode::Smooth && std::abs(balanced.turn.smoothDegreesPerSecond - 90.0f) < 1e-6f && balanced.vignette > 0.0f, "perfil equilibrado: giro suave 90 deg/s con vineta moderada");
		comprobar(comfort.turn.mode == TurnMode::Snap && comfort.vignette > balanced.vignette, "perfil confort: giro por saltos y vineta mas fuerte");
		comprobar(freeProfile.turn.mode == TurnMode::Smooth && freeProfile.vignette == 0.0f && freeProfile.turn.smoothDegreesPerSecond > 90.0f, "perfil libre: giro suave mas rapido y sin vineta");
		ComfortSettings custom = comfort; custom.profile = ComfortProfile::Custom; custom.turn.smoothDegreesPerSecond = 135.0f; custom.vignette = 0.3f;
		const ComfortSettings reloaded = ParseComfortSettings(SerializeComfortSettings(custom));
		comprobar(reloaded.profile == ComfortProfile::Custom && std::abs(reloaded.turn.smoothDegreesPerSecond - 135.0f) < 1e-3f && std::abs(reloaded.vignette - 0.3f) < 1e-3f && reloaded.turn.mode == TurnMode::Snap,
			"las preferencias de confort se guardan y se leen");
		const ComfortSettings legacy = ParseComfortSettings("mode=smooth\nsmooth_degrees_per_second=45\ndeadzone=0.15\nsnap_degrees=30\n");
		comprobar(legacy.profile == ComfortProfile::Balanced && std::abs(legacy.turn.smoothDegreesPerSecond - 90.0f) < 1e-6f,
			"un archivo antiguo sin perfil (p. ej. 45 deg/s por clics accidentales) se descarta y vuelve a equilibrado");
		comprobar(ParseComfortSettings("profile=free\nvignette=7\n").vignette == 1.0f, "la vineta leida se limita a 0..1");

		// Menu: un paso por deflexion, sin repetir hasta recentrar; inactivo no hace nada.
		StickStepper stepper;
		comprobar(stepper.Update(true, 0.9f) == 0, "el selector del menu exige recentrar tras activarse");
		stepper.Update(true, 0.0f);
		comprobar(stepper.Update(true, 0.9f) == 1 && stepper.Update(true, 0.9f) == 0, "una deflexion = un paso");
		stepper.Update(true, 0.0f);
		comprobar(stepper.Update(true, -0.9f) == -1, "deflexion contraria = paso contrario");
		stepper.Update(true, 0.0f);
		comprobar(stepper.Update(false, 0.9f) == 0, "sin foco el menu no cambia nada");

		// Movimiento artificial y viñeta.
		comprobar(ArtificialMotion01(0.0f, 0.0f) == 0.0f, "sin stick ni giro virtual no hay movimiento artificial (el movimiento fisico de la cabeza no cuenta)");
		comprobar(ArtificialMotion01(1.0f, 0.0f) == 1.0f && std::abs(ArtificialMotion01(0.0f, 1.5707963f) - 1.0f) < 1e-6f && std::abs(ArtificialMotion01(0.0f, 0.785398f) - 0.5f) < 1e-3f,
			"el movimiento artificial sigue al stick o a la velocidad de giro virtual");
		for (const int hz : {72, 90}) {
			VignetteState v;
			for (int i = 0; i < hz; ++i) UpdateVignette(v, 0.5f, 1.0f, 1.0f / hz);
			comprobar(v.value > 0.45f && v.value <= 0.5f + 1e-4f, "la vineta alcanza su intensidad en menos de un segundo");
			const float peak = v.value;
			for (int i = 0; i < hz / 3; ++i) UpdateVignette(v, 0.5f, 0.0f, 1.0f / hz);
			comprobar(v.value > 0.0f && v.value < peak, "la vineta se desvanece progresivamente, no de golpe");
			for (int i = 0; i < hz * 4; ++i) UpdateVignette(v, 0.5f, 0.0f, 1.0f / hz);
			comprobar(v.value == 0.0f, "la vineta desaparece al detenerse");
			VignetteState off;
			for (int i = 0; i < hz; ++i) UpdateVignette(off, 0.0f, 1.0f, 1.0f / hz);
			comprobar(off.value == 0.0f, "con la vineta desactivada nunca aparece");
		}
		VignetteState a72, a90;
		for (int i = 0; i < 72; ++i) UpdateVignette(a72, 0.75f, 1.0f, 1.0f / 72.0f);
		for (int i = 0; i < 90; ++i) UpdateVignette(a90, 0.75f, 1.0f, 1.0f / 90.0f);
		comprobar(std::abs(a72.value - a90.value) < 0.01f, "la vineta no depende de la frecuencia de fotogramas");
		float cx = 1.0f, cy = 1.0f;
		VignetteCenterNdc(-0.8f, 0.8f, 0.8f, -0.8f, cx, cy);
		comprobar(std::abs(cx) < 1e-5f && std::abs(cy) < 1e-5f, "frustum simetrico: vineta centrada");
		VignetteCenterNdc(-1.0f, 0.6f, 0.7f, -0.9f, cx, cy);
		comprobar(cx != 0.0f && std::abs(cx) < 1.0f && cy != 0.0f, "frustum asimetrico: la vineta se centra en el eje optico de cada ojo");
	}

	// --- VR-COMFORT-02/03/05: velocidad de desplazamiento, postura y locomocion ---
	{
		using namespace vr::input;
		comprobar(std::abs(ProfileSettings(ComfortProfile::Balanced).moveSpeed - 1.4f) < 1e-6f, "equilibrado: 1,4 m/s");
		comprobar(std::abs(ProfileSettings(ComfortProfile::Free).moveSpeed - 2.4f) < 1e-6f, "libre conserva los 2,4 m/s anteriores");
		comprobar(ProfileSettings(ComfortProfile::Comfort).moveSpeed < 1.4f, "confort es mas lento que equilibrado");
		// Movimiento predecible: la velocidad entregada a la fisica depende del stick y de la preferencia, no de los FPS.
		for (const float speed : {1.4f, 2.4f}) {
			const glm::vec2 velocity = gameplay::player::VrMovementVector({0.0f, 1.0f}, {0.0f, 1.0f}) * speed;
			comprobar(std::abs(glm::length(velocity) - speed) < 1e-5f, "stick a fondo hacia delante = velocidad configurada");
			const glm::vec2 diagonal = gameplay::player::VrMovementVector({1.0f, 1.0f}, {0.0f, 1.0f}) * speed;
			comprobar(std::abs(glm::length(diagonal) - speed) < 1e-5f, "la diagonal no supera la velocidad configurada");
		}
		ComfortSettings custom = ProfileSettings(ComfortProfile::Balanced);
		custom.profile = ComfortProfile::Custom; custom.moveSpeed = 1.8f; custom.seated = false; custom.locomotion = LocomotionMode::Teleport;
		const ComfortSettings back = ParseComfortSettings(SerializeComfortSettings(custom));
		comprobar(std::abs(back.moveSpeed - 1.8f) < 1e-3f && !back.seated && back.locomotion == LocomotionMode::Teleport, "velocidad, postura y locomocion se guardan");
		const ComfortSettings oldFile = ParseComfortSettings("profile=free\nmode=smooth\nsmooth_degrees_per_second=120\nvignette=0\n");
		comprobar(std::abs(oldFile.moveSpeed - 2.4f) < 1e-6f && oldFile.seated && oldFile.locomotion == LocomotionMode::Continuous,
			"un archivo sin los campos nuevos toma la velocidad del perfil y los valores por defecto");
		comprobar(ParseComfortSettings("profile=custom\nmove_speed=99\n").moveSpeed == kMaxMoveSpeed && ParseComfortSettings("profile=custom\nmove_speed=0.1\n").moveSpeed == kMinMoveSpeed, "la velocidad se limita al rango permitido");
	}

	// 1) Seleccion del modo: solo es VR si se pidio Y existe la sesion. Nunca "por accidente".
	comprobar(ChooseGamePlayMode(false, OpenXrState::SessionCreated) == GamePlayMode::Screen, "sin pedir VR se juega en pantalla aunque haya sesion");
	comprobar(ChooseGamePlayMode(true, OpenXrState::NoRuntime) == GamePlayMode::Screen, "VR pedido sin runtime: pantalla");
	comprobar(ChooseGamePlayMode(true, OpenXrState::NotCompiled) == GamePlayMode::Screen, "VR pedido sin OpenXR compilado: pantalla");
	comprobar(ChooseGamePlayMode(true, OpenXrState::InstanceAndSystemReady) == GamePlayMode::Screen, "visor detectado pero sin sesion: pantalla");
	comprobar(ChooseGamePlayMode(true, OpenXrState::SessionCreated) == GamePlayMode::VR, "VR pedido y sesion creada: VR");

	// 2) Crear el gestor NO activa nada: OpenXR solo se inicia de forma explicita.
	{
		OpenXrManager gestor;
		comprobar(gestor.CurrentState() == OpenXrState::Disabled, "al crear el gestor, OpenXR esta desactivado");
		comprobar(!gestor.HasResources(), "al crear el gestor no hay instancia ni sesion");
		gestor.ProcessEvents();   // sin activar no debe hacer nada ni fallar
		comprobar(!gestor.HasResources(), "procesar eventos sin activar no crea nada");
		gestor.Deactivate();        // desactivar sin haber activado es seguro
		gestor.Deactivate();        // y repetirlo tambien
		comprobar(!gestor.HasResources(), "desactivar sin activar es seguro");
		// Bucle de fotogramas sin sesion: todo es inerte y no toca OpenGL.
		comprobar(!gestor.IsSessionRunning() && !gestor.IsFocused(), "sin sesion no hay sesion en marcha");
		comprobar(gestor.BeginXrFrame() == FrameResult::Inactive, "sin sesion no hay fotograma");
		VrEye ojo;
		comprobar(!gestor.AcquireEyeImage(0, ojo), "sin sesion no se adquiere ningun ojo");
		gestor.ReleaseEyeImage(0);
		gestor.EndXrFrame();   // sin fotograma abierto: no hace nada
		comprobar(gestor.EyeCount() == 0 && gestor.ReferenceSpaceHandle() == ReferenceSpaceKind::None, "sin sesion no hay ojos ni espacio");
	}

	// 3) Activacion explicita sin visor/runtime: falla con un motivo, sin recursos a medias.
	{
		OpenXrManager gestor;
		const OpenXrState resultado = gestor.SetActive(nullptr, 4, 6);
		std::cout << "  (info) Activar -> " << NombreDelEstado(resultado) << ": " << gestor.Mensaje() << "\n";
		comprobar(!gestor.Mensaje().empty(), "siempre hay un mensaje comprensible");
		if (!OpenXrManager::IsCompiledIn())
		{
			comprobar(resultado == OpenXrState::NotCompiled, "sin OpenXR compilado, Activar informa NoCompilado");
			comprobar(!gestor.HasResources(), "sin OpenXR no hay recursos");
		}
		else if (EsFallo(resultado))
		{
			comprobar(!gestor.HasResources(), "tras un fallo de inicializacion no queda ninguna instancia ni sesion viva");
			comprobar(gestor.CurrentState() == resultado, "el estado conserva el motivo del fallo");
			// Reintentar tras un fallo es seguro (no acumula recursos).
			gestor.SetActive(nullptr, 4, 6);
			comprobar(!gestor.HasResources() || !EsFallo(gestor.CurrentState()), "reintentar tras un fallo no deja recursos a medias");
		}
		else
			std::cout << "  (info) esta maquina tiene runtime y visor OpenXR: se omiten las pruebas de ausencia\n";

		gestor.Deactivate();
		comprobar(!gestor.HasResources(), "Desactivar libera todo");
		comprobar(gestor.CurrentState() == OpenXrState::Disabled || gestor.CurrentState() == OpenXrState::NotCompiled, "tras desactivar vuelve al estado inicial");
	}

	// 4) Version de OpenGL insuficiente: se informa y se limpia (solo comprobable si hay visor; si no, cae en SinRuntime/SinVisor antes).
	{
		OpenXrManager gestor;
		const OpenXrState e = gestor.SetActive(nullptr, 1, 0);   // OpenGL 1.0 nunca basta
		comprobar(e != OpenXrState::SessionCreated && e != OpenXrState::InstanceAndSystemReady, "OpenGL 1.0 nunca da una sesion valida");
		comprobar(!gestor.HasResources() || e == OpenXrState::NotCompiled, "y no deja recursos vivos");
	}

	if (fallos == 0) std::cout << "OpenXRTests: OK (sin hardware)\n";
	return fallos == 0 ? 0 : 1;
}
