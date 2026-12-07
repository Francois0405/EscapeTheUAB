#include "src/ui/DebugPanelsInternal.h"

#include <algorithm>

#include "imgui.h"

#include "src/networking/replication/Game/SceneNetworkState.h"
#include "src/networking/replication/NetGame.h"
#include "src/physics/PhysicsScene.h"
#include "src/physics/PhysicsWorld.h"
#include "src/vr/OpenXRManager.h"

namespace runtimeui::debugpanels
{
	void DrawPhysics(const DebugPanelsContext& context)
	{
		ImGui::SeparatorText("Mundo Bullet");
		ImGui::Checkbox("Mostrar colisionadores", &context.showColliders);
		ImGui::TextUnformatted("Azul: estatico | verde: dinamico | naranja: cinematico");
		if (context.physicsScene)
			ImGui::Text("Cuerpos: %d (habitacion: %d, dinamicos: %d)",
				context.physicsWorld.BodyCount(), context.physicsScene->BodyCount(),
				context.physicsScene->DynamicCount());
		else
			ImGui::Text("Cuerpos: %d | no hay una escena fisica activa", context.physicsWorld.BodyCount());
		ImGui::Text("Pasos fisicos acumulados: %lld", context.physicsWorld.PasosTotales());

		ImGui::Spacing();
		ImGui::SeparatorText("Agarre e interaccion");
		bool holdingShown = false;
		if (context.physicsScene)
		{
			const int grabbed = context.physicsScene->GrabbedObject();
			if (grabbed >= 0 && grabbed < static_cast<int>(context.sceneObjects.size()))
			{
				ImGui::Text("En la mano: %s", context.sceneObjects[grabbed].id.c_str());
				holdingShown = true;
			}
		}
		if (!holdingShown && context.session.IsClient())
		{
			const uint32_t objectId = context.session.DynamicObjectOfPeer(context.session.LocalPeerId());
			const auto object = std::find_if(context.sceneObjects.begin(), context.sceneObjects.end(),
				[objectId](const SceneObject& item)
				{ return objectId != 0 && netgame::HashId(item.id) == objectId; });
			if (object != context.sceneObjects.end())
			{
				ImGui::Text("En la mano (autoridad del host): %s", object->id.c_str());
				holdingShown = true;
			}
		}
		if (!holdingShown && context.session.IsHosting())
		{
			for (const auto& owner : context.session.PropietariosDinamicos())
			{
				if (owner.second == netgame::kSinDueno || owner.second == net::kHostPeerId) continue;
				std::size_t index = 0;
				if (!netgame::scene_network_state::FindUniqueDynamicSceneObjectIndex(
					owner.first, context.sceneObjects, index)) continue;
				ImGui::Text("Sujeto por peer %u: %s", static_cast<unsigned>(owner.second),
					context.sceneObjects[index].id.c_str());
				holdingShown = true;
				break;
			}
		}
		if (!holdingShown) ImGui::TextUnformatted("Mano vacia.");
		if (context.physicsWorld.HasPlayerBody())
		{
			const glm::vec3 feet = context.physicsWorld.PlayerFeetPosition();
			ImGui::Text("Pies del jugador: (%.2f, %.2f, %.2f) m | %s", feet.x, feet.y, feet.z,
				context.physicsWorld.IsPlayerGrounded() ? "en el suelo" : "en el aire");
		}

		ImGui::Spacing();
		ImGui::SeparatorText("Demo de cuerpo dinamico");
		ImGui::TextUnformatted("Cubo de prueba independiente de la habitacion.");
		if (!context.cubeDemo.IsRunningNow())
		{
			if (ImGui::Button("Activar demo del cubo")) context.cubeDemo.Start();
		}
		else
		{
			if (ImGui::Button("Reiniciar demo")) context.cubeDemo.Start();
			ImGui::SameLine();
			if (ImGui::Button("Detener demo")) context.cubeDemo.Stop();
			const physics::BodyPose pose = context.cubeDemo.CubePose();
			const glm::vec3 velocity = context.cubeDemo.CubeVelocity();
			const glm::vec3 gravity = context.physicsWorld.GravityValue();
			ImGui::Text("Gravedad: (%.2f, %.2f, %.2f) m/s2", gravity.x, gravity.y, gravity.z);
			ImGui::Text("Posicion: (%.3f, %.3f, %.3f) m", pose.position.x, pose.position.y, pose.position.z);
			ImGui::Text("Velocidad: (%.3f, %.3f, %.3f) m/s", velocity.x, velocity.y, velocity.z);
			ImGui::Text("Estado: %s", context.cubeDemo.CubeAtRest() ? "en reposo" : "en movimiento");
		}

		ImGui::Spacing();
		ImGui::SeparatorText("Presentacion estereoscopica y OpenXR");
		ImGui::Checkbox("Vista estereoscopica de prueba (F2, no es VR)", &context.stereoPreview);
		ImGui::Text("OpenXR (F3): %s", vr::NombreDelEstado(context.openXR.CurrentState()));
		if (!vr::OpenXrManager::IsCompiledIn())
			ImGui::TextUnformatted("OpenXR no esta incluido en esta compilacion.");
		else if (ImGui::Button(context.openXR.HasResources() ? "Desactivar OpenXR" : "Activar OpenXR"))
			context.toggleOpenXR();
		ImGui::TextWrapped("%s", context.openXR.Mensaje().c_str());
		if (context.openXR.HasResources())
			ImGui::Text("Sesion: %s%s | espacio: %s | ojos: %d", context.openXR.NombreEstadoSesion(),
				context.openXR.IsSessionRunning() ? " (activa)" : "",
				context.openXR.ReferenceSpaceHandle() == vr::ReferenceSpaceKind::Floor ? "STAGE" :
				(context.openXR.ReferenceSpaceHandle() == vr::ReferenceSpaceKind::Local ? "LOCAL" : "-"),
				context.openXR.EyeCount());
		if (!context.openXR.NetworkDiagnostics().empty() && ImGui::TreeNode("Diagnostico de OpenXR"))
		{
			ImGui::TextWrapped("%s", context.openXR.NetworkDiagnostics().c_str());
			ImGui::TreePop();
		}
	}
}
