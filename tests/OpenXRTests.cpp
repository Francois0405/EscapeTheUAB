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
