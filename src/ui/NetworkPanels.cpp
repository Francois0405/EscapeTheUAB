#include "src/ui/RuntimeUi.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include <GLFW/glfw3.h>

#include "src/networking/preferences/NetworkPreferences.h"
#include "src/gameplay/hirity/HiritiAnimation.h"
#include "src/networking/replication/NetAdapters.h"
#include "src/networking/replication/NetGame.h"
#include "src/physics/PhysicsScene.h"
#include "src/scene/SceneLoader.h"
#include "src/ui/RuntimeUiLogic.h"
#include "src/ui/UiScale.h"

namespace runtimeui
{
// Panel de multijugador: seleccion Offline/Host/Cliente, IP y puerto, y diagnostico. Offline es el valor por defecto.
void DrawMultiplayerPanel(const MultiplayerContext& context, float uiScale, bool cinematicMenu)
{
	auto& networkGame = context.session;
	auto& pendingNetworkConfig = context.pendingConfig;
	using netgame::NetworkPhase;
	const netgame::NetworkDiagnostics d = networkGame.GetDiagnosticInfo();
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const float designWidth = cinematicMenu ? 640.0f : 480.0f;
	const float designHeight = cinematicMenu ? 570.0f : 500.0f;
	const float top = cinematicMenu ? 148.0f * uiScale : 12.0f;
	const float panelScale = uiscale::FitUiScale(uiScale, display.x,
		std::max(0.0f, display.y - top), designWidth, designHeight, 12.0f);
	const float panelWidth = std::min(designWidth * panelScale, std::max(0.0f, display.x - 24.0f));
	const float panelHeight = std::min(designHeight * panelScale, std::max(0.0f, display.y - top - 12.0f));
	const float panelX = cinematicMenu ? (display.x - panelWidth) * 0.5f
		: std::max(12.0f, display.x - panelWidth - 12.0f);
	const float panelY = cinematicMenu ? top : std::max(12.0f, (display.y - panelHeight) * 0.5f);
	ImGui::SetNextWindowPos(ImVec2(std::max(12.0f, panelX), panelY), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(panelWidth, panelHeight), ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * panelScale, 18.0f * panelScale));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(7, 16, 18, cinematicMenu ? 244 : 0));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(233, 193, 110, cinematicMenu ? 150 : 0));
	ImGui::PushStyleColor(ImGuiCol_TitleBg, IM_COL32(7, 16, 18, 255));
	ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(13, 27, 29, 255));
	ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(21, 31, 31, 255));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(34, 45, 41, 255));
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(7, 16, 18, 30));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(7, 16, 18, 100));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(7, 16, 18, 145));
	ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(233, 193, 110, 255));
	ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(233, 193, 110, 230));
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(230, 227, 216, 255));
	ImGui::Begin("##multiplayer-menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
	const float globalFontScale = ImGui::GetIO().FontGlobalScale;
	// The cinematic design box is wide: plain 13 px text left it unreadable and bunched on the left.
	const float itemScale = panelScale * (cinematicMenu ? 1.5f : 1.0f);
	ImGui::SetWindowFontScale(globalFontScale > 0.0f ? itemScale / globalFontScale : itemScale);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(233, 193, 110, 255));
	ImGui::TextUnformatted("ESTADO DE LA SESION");
	ImGui::PopStyleColor();
	ImGui::Text("%s   /   %s", d.modo.c_str(), d.estado.c_str());
	if (d.fase != NetworkPhase::Offline)
	{
		if (d.modo == "Host") ImGui::Text("Escucha UDP: %s:%u (todas las interfaces)", d.endpoint.c_str(), static_cast<unsigned>(d.puerto));
		else ImGui::Text("Servidor: %s:%u", d.endpoint.c_str(), static_cast<unsigned>(d.puerto));
	}
	if (!d.mensaje.empty()) ImGui::TextWrapped("%s", d.mensaje.c_str());
	const bool libre = d.fase == NetworkPhase::Offline || d.fase == NetworkPhase::Error;
	static int modo = -1; static char ip[64]; static int puerto = netgame::kPuertoPorDefecto; static char nombre[33];
	static std::string errorEntrada;
	if (modo < 0)
	{
		modo = pendingNetworkConfig.rol == net::Role::Host ? 1 : (pendingNetworkConfig.rol == net::Role::Client ? 2 : 0);
		netgame::LastEndpoint ultimo;
		const bool hayUltimo = netgame::LoadLastEndpoint(ultimo);
		const std::string& hostInicial = pendingNetworkConfig.rol == net::Role::Client ? pendingNetworkConfig.host : (hayUltimo ? ultimo.host : pendingNetworkConfig.host);
		std::snprintf(ip, sizeof ip, "%s", hostInicial.c_str());
		std::snprintf(nombre, sizeof nombre, "%s", pendingNetworkConfig.nombre.c_str());
		puerto = pendingNetworkConfig.rol == net::Role::Client || pendingNetworkConfig.rol == net::Role::Host
			? pendingNetworkConfig.puerto : (hayUltimo ? ultimo.puerto : pendingNetworkConfig.puerto);
	}
	if (libre)
	{
		const auto modoTexto = [&](const char* label, int valor)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, modo == valor ? IM_COL32(233, 193, 110, 255) : IM_COL32(170, 178, 166, 255));
			if (ImGui::Selectable(label, modo == valor, ImGuiSelectableFlags_None, ImVec2(cinematicMenu ? (ImGui::GetWindowContentRegionMax().x - ImGui::GetWindowContentRegionMin().x -
				2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f : 90.0f * panelScale, 28.0f * itemScale))) modo = valor;
			ImGui::PopStyleColor();
		};
		modoTexto("SIN RED##modo", 0); ImGui::SameLine();
		modoTexto("CREAR SALA##modo", 1); ImGui::SameLine();
		modoTexto("CONECTAR##modo", 2);
		if (modo == 2) ImGui::InputText("IP del host", ip, sizeof ip);
		if (modo != 0)
		{
			ImGui::InputInt("Puerto", &puerto);
			ImGui::InputText("Nombre", nombre, sizeof nombre);
			static int enet = -1;
			if (enet < 0) enet = netgame::NetworkGame::IsEnetAvailable() ? 1 : 0;   // solo al elegir red; no inicializa ENet
			if (!enet) ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "ENet no incluido en esta compilacion.");
			if (!errorEntrada.empty()) ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", errorEntrada.c_str());
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(233, 193, 110, 255));
			if (ImGui::Button(modo == 1 ? "CREAR SALA##accion" : "CONECTAR##accion"))
			{
				errorEntrada.clear();
				std::fprintf(stderr, "Menu multijugador: boton %s pulsado (modo %d, puerto %d).\n", modo == 1 ? "CREAR SALA" : "CONECTAR", modo, puerto);
				netgame::NetworkConfig cfg;
				if (BuildNetworkStartRequest(modo, nombre, ip, puerto, cfg, errorEntrada))
				{
					if (cfg.rol == net::Role::Client)
					{
						std::string errorGuardado;
						if (!netgame::SaveLastEndpoint({ cfg.host, cfg.puerto }, errorGuardado))
							errorEntrada = "No se guardo la ultima direccion: " + errorGuardado;
					}
					pendingNetworkConfig = cfg; context.startNetwork(cfg);
				}
				else std::fprintf(stderr, "Menu multijugador: configuracion rechazada: %s\n", errorEntrada.c_str());
			}
			ImGui::PopStyleColor();
		}
	}
	else
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(233, 193, 110, 255));
		if (ImGui::Button(d.fase == NetworkPhase::Starting ? "CANCELAR" : "DESCONECTAR")) context.stopNetwork();
		ImGui::PopStyleColor();
	}
	if (d.fase == NetworkPhase::Active)
	{
		ImGui::Separator();
		if (networkGame.HasSessionPhase()) {
			const auto phase = networkGame.CurrentSessionPhase();
			if (phase == netgame::SessionPhase::Waiting) {
				if (networkGame.IsHosting()) {
					ImGui::Text("Sala de espera | jugadores: %zu / 5", d.remotos + 1);
					ImGui::TextUnformatted("La partida y el reloj comenzaran cuando el anfitrion inicie.");
					if (ImGui::Button("INICIAR PARTIDA")) context.startGameplay();
				} else {
					ImGui::Text("Sala de espera | conectados: %zu", d.remotos);
					ImGui::TextUnformatted("Esperando que el anfitrion inicie la partida...");
				}
			} else if (phase == netgame::SessionPhase::Intro) ImGui::TextUnformatted("Introduccion en curso");
			else if (phase == netgame::SessionPhase::Active) ImGui::TextUnformatted("Partida activa");
			else ImGui::TextUnformatted("Partida finalizada");
		}
		ImGui::Text("Escena: %s | peer local: %u", d.escena.c_str(), static_cast<unsigned>(d.peerLocal));
		ImGui::Text("Remotos: %zu | puertas en red: %zu", d.remotos, d.puertasEnRed);
		ImGui::Text("Eventos ignorados: %zu | descartados: %zu", d.eventosIgnorados, d.eventosDescartados);
		const auto& obj = networkGame.Objeto();
		if (obj.conocido)
			ImGui::Text("Objeto compartido: %s", obj.dueno == netgame::kSinDueno ? "libre"
				: (networkGame.OwnsObject() ? "lo tengo yo" : "en manos de otro jugador"));
	}
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 12.0f * panelScale);
	ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(170, 178, 166, 255));
	if (ImGui::Selectable("<  VOLVER AL MENU", false, ImGuiSelectableFlags_None, ImVec2(cinematicMenu ? 0.0f : 210.0f * panelScale, 28.0f * itemScale)))
		context.panelVisible = false;
	ImGui::PopStyleColor();
	ImGui::PopTextWrapPos();
	ImGui::SetWindowFontScale(1.0f);
	ImGui::End();
	ImGui::PopStyleColor(12);
	ImGui::PopStyleVar(3);
}

// Snapshot solo de lectura para el panel F4. Bullet se consulta en una captura
// agrupada y acotada; la tabla no vuelve a consultar cuerpos durante el dibujo.
void DrawDynamicObjectsPanel(const DynamicObjectsContext& context)
{
	auto& networkGame = context.session;
	const auto& physicsScene = context.physicsScene;
	const auto& sceneObjects = context.sceneObjects;
	struct TableRow
	{
		std::string id;
		uint32_t idRed = 0;
		net::PeerId propietario = netgame::kSinDueno;
		physics::BodyPose aplicado;
		physics::BodyPose authoritative;
		bool tieneAutoritativo = false;
		bool activo = false;
		bool sujeto = false;
		bool hiriti = false;
		const char* estadoSeguimiento = "";
	};
	static std::vector<TableRow> filas;
	static double siguienteActualizacion = 0.0;
	const double ahora = glfwGetTime();
	if (ahora >= siguienteActualizacion)
	{
		filas.clear();
		siguienteActualizacion = ahora + 0.5;
		if (physicsScene)
		{
			std::vector<physics::PhysicsScene::DynamicState> cuerpos;
			physicsScene->CaptureDynamicStates(cuerpos);
			const auto remotos = networkGame.IsClient()
				? networkGame.EstadosFisicosRemotos() : std::map<uint32_t, net::DynamicStateEntry>{};
			for (const auto& cuerpo : cuerpos)
			{
				if (cuerpo.objectIndex < 0 || cuerpo.objectIndex >= static_cast<int>(sceneObjects.size())) continue;
				const SceneObject& objeto = sceneObjects[static_cast<std::size_t>(cuerpo.objectIndex)];
				TableRow fila;
				fila.id = objeto.id;
				fila.idRed = netgame::HashId(objeto.id);
				fila.propietario = networkGame.IsActive()
					? networkGame.DynamicOwner(fila.idRed) : netgame::kSinDueno;
				fila.aplicado = cuerpo.pose;
				fila.activo = cuerpo.activo;
				fila.sujeto = cuerpo.agarrado || fila.propietario != netgame::kSinDueno;
				fila.hiriti = objeto.id == "hiriti";
				if (fila.hiriti)
					fila.estadoSeguimiento = HiritiFollowStatus(networkGame.IsClient(), context.hiritiFollowEnabled,
						context.hiriti.IsFollowSuspended());
				if (networkGame.IsClient())
				{
					const auto remoto = remotos.find(fila.idRed);
					if (remoto != remotos.end() && netgame::IsValidPhysicsState(remoto->second))
					{
						fila.authoritative.position = netgame::PositionOfPose(remoto->second.transform);
						fila.authoritative.eulerRotation = netgame::RotationOfPose(remoto->second.transform);
						fila.tieneAutoritativo = true;
					}
				}
				else
				{
					fila.authoritative = cuerpo.pose;
					fila.tieneAutoritativo = true;
				}
				filas.push_back(std::move(fila));
			}
			OrderAndLimitDynamicRows(filas);
		}
	}

	ImGui::Begin("Objetos dinamicos | F4");
	ImGui::Text("Modo: %s | maximo 8 | refresco 500 ms",
		networkGame.IsHosting() ? "host" : networkGame.IsClient() ? "client" : "offline");
	if (filas.empty()) ImGui::TextUnformatted("Sin objetos dinamicos en la escena.");
	for (const TableRow& fila : filas)
	{
		const char* rol = networkGame.IsHosting() ? "host" : networkGame.IsClient() ? "client" : "offline";
		const char* cuerpo = networkGame.IsClient() ? "replica cinematica" : "body dinamico";
		if (fila.propietario == netgame::kSinDueno)
			ImGui::Text("%s  id=%08x  owner=libre  %s/%s  %s%s", fila.id.c_str(), fila.idRed,
				rol, cuerpo, fila.sujeto ? "SUJETO" : (fila.activo ? "activo" : "reposo"),
				fila.estadoSeguimiento);
		else
			ImGui::Text("%s  id=%08x  owner=%u  %s/%s  %s%s", fila.id.c_str(), fila.idRed,
				static_cast<unsigned>(fila.propietario), rol, cuerpo,
				fila.sujeto ? "SUJETO" : (fila.activo ? "activo" : "reposo"),
				fila.estadoSeguimiento);
		const auto dibujarPose = [](const char* nombre, const physics::BodyPose& pose)
		{
			ImGui::Text("%s p(%.2f,%.2f,%.2f) q(%.2f,%.2f,%.2f,%.2f)", nombre,
				pose.position.x, pose.position.y, pose.position.z,
				pose.eulerRotation.x, pose.eulerRotation.y, pose.eulerRotation.z, pose.eulerRotation.w);
		};
		if (fila.tieneAutoritativo) dibujarPose("  auth", fila.authoritative);
		else ImGui::TextUnformatted("  auth: esperando snapshot del host");
		dibujarPose("  aplicado", fila.aplicado);
	}
	ImGui::End();
}
}
