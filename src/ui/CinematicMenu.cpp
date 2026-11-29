#include "src/ui/CinematicMenu.h"

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "src/audio/AudioManager.h"
#include "src/rendering/RetroSettings.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace runtimeui
{
namespace
{
enum class Page
{
	Main,
	Pause,
	Options,
	Audio,
	Graphics,
	Controls,
	Accessibility,
	Credits,
	Multiplayer
};

constexpr ImU32 kInk = IM_COL32(7, 16, 18, 255);
constexpr ImU32 kPaper = IM_COL32(230, 227, 216, 255);
constexpr ImU32 kGold = IM_COL32(233, 193, 110, 255);
constexpr ImU32 kMuted = IM_COL32(170, 178, 166, 255);

Page page = Page::Main;
Page rememberedStatePage = Page::Main;
std::array<Page, 5> pageStack{};
int stackSize = 0;
float transitionTime = 0.0f;
float hoverMix[6]{};
float pressTime[6]{};
int keyboardSelection = 0;

void PushPage(Page next)
{
	if (stackSize < static_cast<int>(pageStack.size())) pageStack[stackSize++] = page;
	page = next;
	transitionTime = 0.0f;
	keyboardSelection = 0;
}

void PopPage()
{
	if (stackSize > 0) page = pageStack[--stackSize];
	else page = rememberedStatePage;
	transitionTime = 0.0f;
	keyboardSelection = 0;
}

void ResetNavigation(Page root)
{
	page = root;
	rememberedStatePage = root;
	stackSize = 0;
	keyboardSelection = 0;
	transitionTime = 0.0f;
}

bool IsInsideMenu()
{
	return page != Page::Main && page != Page::Pause;
}

void DrawBackdrop(ImDrawList* draw, const ImVec2& topLeft, const ImVec2& size)
{
	const ImVec2 bottomRight(topLeft.x + size.x, topLeft.y + size.y);
	// Let the live scene remain visible; the color field is a readability gradient.
	draw->AddRectFilledMultiColor(topLeft, bottomRight,
		IM_COL32(3, 10, 12, 190), IM_COL32(3, 10, 12, 25),
		IM_COL32(3, 10, 12, 110), IM_COL32(3, 10, 12, 165));
	const float panelRight = topLeft.x + size.x * 0.49f;
	draw->AddRectFilledMultiColor(topLeft, ImVec2(panelRight, bottomRight.y),
		IM_COL32(5, 13, 15, 168), IM_COL32(5, 13, 15, 140),
		IM_COL32(5, 13, 15, 95), IM_COL32(5, 13, 15, 150));

	// Discreet pixel marks form a vignette without a full-screen post-process.
	const float cell = 7.0f;
	for (int i = 0; i < 5; ++i)
	{
		const float alpha = 15.0f + i * 4.0f;
		const float inset = i * cell;
		draw->AddRect(ImVec2(topLeft.x + inset, topLeft.y + inset),
			ImVec2(bottomRight.x - inset, bottomRight.y - inset),
			IM_COL32(0, 0, 0, static_cast<int>(alpha)), 0.0f, 0, 1.0f);
	}
}

void DrawMark(ImDrawList* draw, const ImVec2& origin, float scale)
{
	for (int block = 0; block < 3; ++block)
	{
		const float y = origin.y + block * 11.0f * scale;
		draw->AddRectFilled(ImVec2(origin.x, y), ImVec2(origin.x + 5.0f * scale, y + 8.0f * scale), kGold);
		draw->AddRectFilled(ImVec2(origin.x + 9.0f * scale, y + 2.0f * scale),
			ImVec2(origin.x + 13.0f * scale, y + 7.0f * scale), IM_COL32(233, 193, 110, 110));
	}
}

bool MenuRow(const char* label, const char* detail, int index, int rowCount,
	ImVec2 position, float width, float scale, float dt)
{
	const float rowHeight = 49.0f * scale;
	ImGui::SetCursorScreenPos(position);
	ImGui::PushID(index);
	const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, rowHeight));
	const bool hovered = ImGui::IsItemHovered();
	const bool active = hovered || keyboardSelection == index;
	if (hovered) keyboardSelection = index;
	const float target = active ? 1.0f : 0.0f;
	hoverMix[index] += (target - hoverMix[index]) * (1.0f - std::exp(-dt / 0.15f));
	if (clicked) pressTime[index] = 0.11f;
	pressTime[index] = std::max(0.0f, pressTime[index] - dt);
	const float pulse = pressTime[index] > 0.0f ? std::sin((0.11f - pressTime[index]) / 0.11f * 3.14159f) : 0.0f;
	const float mix = hoverMix[index];
	const float x = position.x + 7.0f * scale * mix - pulse * 2.0f * scale;
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 min(x, position.y);
	const ImVec2 max(position.x + width, position.y + rowHeight - 2.0f * scale);
	if (mix > 0.01f)
	{
		draw->AddRectFilled(min, max, IM_COL32(233, 193, 110, static_cast<int>(16.0f * mix)));
		DrawMark(draw, ImVec2(min.x, min.y + 8.0f * scale), scale);
	}
	const ImU32 titleColor = active ? kGold : kPaper;
	draw->AddText(ImVec2(min.x + 25.0f * scale, min.y + 4.0f * scale), titleColor, label);
	if (detail && detail[0] != '\0')
		draw->AddText(ImVec2(min.x + 25.0f * scale, min.y + 25.0f * scale), kMuted, detail);
	ImGui::PopID();
	if (!clicked && keyboardSelection == index && rowCount > 0 && ImGui::IsKeyPressed(ImGuiKey_Enter))
		return true;
	return clicked;
}

bool BackLink(const ImVec2& position, float scale)
{
	ImGui::SetCursorScreenPos(position);
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(233, 193, 110, 30));
	ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
	const bool back = ImGui::Button("<  VOLVER", ImVec2(130.0f * scale, 31.0f * scale));
	ImGui::PopStyleColor(3);
	return back;
}

void DrawHeader(ImDrawList* draw, ImVec2 origin, float scale, const char* eyebrow, const char* title,
	const char* subtitle)
{
	draw->AddText(ImVec2(origin.x, origin.y), kGold, eyebrow);
	draw->AddText(ImVec2(origin.x, origin.y + 26.0f * scale), kPaper, title);
	draw->AddText(ImVec2(origin.x, origin.y + 63.0f * scale), kMuted, subtitle);
	draw->AddLine(ImVec2(origin.x, origin.y + 91.0f * scale),
		ImVec2(origin.x + 315.0f * scale, origin.y + 91.0f * scale), IM_COL32(233, 193, 110, 110), 1.0f);
}

void BeginPanel(const char* id, ImVec2 position, ImVec2 size, float scale)
{
	ImGui::SetNextWindowPos(position, ImGuiCond_Always);
	ImGui::SetNextWindowSize(size, ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f * scale, 20.0f * scale));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(7, 16, 18, 238));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(233, 193, 110, 75));
	ImGui::PushStyleColor(ImGuiCol_Text, kPaper);
	ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(20, 31, 31, 255));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(34, 46, 42, 255));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(40, 48, 40, 255));
	ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(233, 193, 110, 255));
	ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(245, 208, 132, 255));
	ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(233, 193, 110, 255));
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(26, 36, 34, 255));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(62, 52, 36, 255));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(90, 68, 39, 255));
	ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
}

void EndPanel()
{
	ImGui::End();
	ImGui::PopStyleColor(12);
	ImGui::PopStyleVar(3);
}

void DrawMain(const MenuContext& menu, const MultiplayerContext& multiplayer, ImVec2 origin, float scale, float dt)
{
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float width = std::min(390.0f * scale, ImGui::GetMainViewport()->Size.x * 0.44f);
	draw->AddText(ImVec2(origin.x, origin.y), kMuted, "UAB  /  LABORATORIO DE SISTEMAS");
	draw->AddText(nullptr, 35.0f * scale, ImVec2(origin.x, origin.y + 31.0f * scale), kPaper, "ESCAPE");
	draw->AddText(nullptr, 35.0f * scale, ImVec2(origin.x, origin.y + 70.0f * scale), kGold, "THE UAB");
	draw->AddText(ImVec2(origin.x, origin.y + 119.0f * scale), kMuted, "NO TODAS LAS PUERTAS LLEVAN A LA SALIDA");
	draw->AddLine(ImVec2(origin.x, origin.y + 151.0f * scale),
		ImVec2(origin.x + width, origin.y + 151.0f * scale), IM_COL32(233, 193, 110, 115), 1.0f);

	const float startY = origin.y + 174.0f * scale;
	if (MenuRow("JUGAR", "Continuar al escenario", 0, 5, ImVec2(origin.x, startY), width, scale, dt))
	{
		menu.state = GAME_STATE_PLAYING;
		menu.resetMouseLook();
		ResetNavigation(Page::Main);
	}
	if (MenuRow("MULTIJUGADOR", "Crear o conectar una partida", 1, 5,
		ImVec2(origin.x, startY + 51.0f * scale), width, scale, dt))
	{
		multiplayer.panelVisible = true;
		PushPage(Page::Multiplayer);
	}
	if (MenuRow("OPCIONES", "Imagen, audio y accesibilidad", 2, 5,
		ImVec2(origin.x, startY + 102.0f * scale), width, scale, dt)) PushPage(Page::Options);
	if (MenuRow("CREDITOS", "El proyecto y la asignatura", 3, 5,
		ImVec2(origin.x, startY + 153.0f * scale), width, scale, dt)) PushPage(Page::Credits);
	if (MenuRow("SALIR", "Cerrar EscapeTheUAB", 4, 5,
		ImVec2(origin.x, startY + 204.0f * scale), width, scale, dt))
		glfwSetWindowShouldClose(menu.window, true);
}

void DrawPause(const MenuContext& menu, ImVec2 origin, float scale, float dt)
{
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float width = std::min(390.0f * scale, ImGui::GetMainViewport()->Size.x * 0.44f);
	draw->AddText(ImVec2(origin.x, origin.y), kGold, "SECTOR EN PAUSA");
	draw->AddText(nullptr, 38.0f * scale, ImVec2(origin.x, origin.y + 35.0f * scale), kPaper, "PAUSA");
	draw->AddLine(ImVec2(origin.x, origin.y + 90.0f * scale),
		ImVec2(origin.x + width, origin.y + 90.0f * scale), IM_COL32(233, 193, 110, 115), 1.0f);
	const float startY = origin.y + 119.0f * scale;
	if (MenuRow("REANUDAR", "Volver al escenario", 0, 3, ImVec2(origin.x, startY), width, scale, dt))
	{
		menu.state = GAME_STATE_PLAYING;
		menu.resetMouseLook();
		ResetNavigation(Page::Main);
	}
	if (MenuRow("OPCIONES", "Configurar la experiencia", 1, 3,
		ImVec2(origin.x, startY + 51.0f * scale), width, scale, dt)) PushPage(Page::Options);
	if (MenuRow("MENU PRINCIPAL", "Volver a la pantalla de inicio", 2, 3,
		ImVec2(origin.x, startY + 102.0f * scale), width, scale, dt))
	{
		menu.state = GAME_STATE_MAIN_MENU;
		ResetNavigation(Page::Main);
	}
}

void DrawOptions(const MenuContext& menu, ImVec2 position, float scale, Page activePage)
{
	const float x = position.x + 44.0f * scale;
	const float y = position.y + 140.0f * scale;
	const float panelHeight = activePage == Page::Graphics ? 550.0f : 410.0f;
	BeginPanel("##cinematic-options", position, ImVec2(400.0f * scale, panelHeight * scale), scale);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 p = ImGui::GetWindowPos();
	DrawHeader(draw, ImVec2(p.x + 25.0f * scale, p.y + 23.0f * scale), scale,
		"CONFIGURACION", "OPCIONES", "Ajustes disponibles en esta version");

	if (activePage == Page::Options)
	{
		const std::array<std::pair<const char*, const char*>, 4> rows{{
			{"AUDIO", "Volumen maestro"}, {"GRAFICOS", "Imagen PSX Classic"},
			{"CONTROLES", "Teclas y acciones"}, {"ACCESIBILIDAD", "Subtitulos y avisos"}
		}};
		for (int i = 0; i < static_cast<int>(rows.size()); ++i)
			if (MenuRow(rows[i].first, rows[i].second, i, static_cast<int>(rows.size()),
				ImVec2(x, y + i * 52.0f * scale), 305.0f * scale, scale, ImGui::GetIO().DeltaTime))
				PushPage(static_cast<Page>(static_cast<int>(Page::Audio) + i));
	}
	else if (activePage == Page::Audio)
	{
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "VOLUMEN MAESTRO");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 35.0f * scale));
		ImGui::SetNextItemWidth(300.0f * scale);
		if (ImGui::SliderFloat("##master-volume", &menu.masterVolumePercent, 0.0f, 100.0f, "%.0f%%"))
			menu.audio.setMasterVolume(menu.masterVolumePercent / 100.0f);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 82.0f * scale));
		ImGui::TextWrapped("Controla el nivel general del audio del juego.");
	}
	else if (activePage == Page::Graphics)
	{
		auto& settings = menu.retroSettings;
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "PSX CLASSIC  /  IMAGEN");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 30.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
		bool changed = ImGui::SliderInt("Altura interna", &settings.internalHeight, retro::kMinHeight, retro::kMaxHeight);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 74.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
		changed |= ImGui::SliderInt("Bits de color", &settings.bitsPerChannel, 3, 8);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 118.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
		changed |= ImGui::SliderFloat("Dithering", &settings.ditherStrength, 0.0f, 1.5f, "%.2f");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 162.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
		changed |= ImGui::SliderFloat("Saturacion", &settings.saturation, 0.5f, 1.5f, "%.2f");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 206.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
		changed |= ImGui::SliderFloat("Contraste", &settings.contrast, 0.8f, 1.3f, "%.2f");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 250.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
		changed |= ImGui::SliderFloat("Vineta", &settings.vignette, 0.0f, 0.10f, "%.2f");
		if (changed) { settings.modified = true; retro::Sanitize(settings); }
	}
	else if (activePage == Page::Controls)
	{
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "TECLADO Y RATON");
		const std::array<std::pair<const char*, const char*>, 5> controls{{
			{"W  A  S  D", "Moverse"}, {"RATON", "Mirar alrededor"},
			{"E", "Interactuar / coger"}, {"F", "Linterna"}, {"ESC", "Pausa"}
		}};
		for (int i = 0; i < static_cast<int>(controls.size()); ++i)
		{
			const float lineY = y + (34.0f + i * 34.0f) * scale;
			ImGui::SetCursorScreenPos(ImVec2(x, lineY)); ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "%s", controls[i].first);
			ImGui::SameLine(x + 150.0f * scale); ImGui::TextUnformatted(controls[i].second);
		}
		ImGui::SetCursorScreenPos(ImVec2(x, y + 220.0f * scale));
		ImGui::TextWrapped("Los controles de movimiento se muestran aqui; las opciones de remapeo no estan disponibles.");
	}
	else if (activePage == Page::Accessibility)
	{
		auto& settings = menu.retroSettings;
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "LECTURA Y AVISOS");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 34.0f * scale)); ImGui::Checkbox("Subtitulos", &settings.subtitles);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 72.0f * scale)); ImGui::Checkbox("Describir sonidos", &settings.soundCaptions);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 110.0f * scale)); ImGui::Checkbox("Mostrar textos sin verificar", &settings.unverifiedSubtitles);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 148.0f * scale)); ImGui::Checkbox("Aviso al agarrar objetos", &settings.pickupNotice);
	}

	if (BackLink(ImVec2(x, p.y + (panelHeight - 48.0f) * scale), scale)) PopPage();
	EndPanel();
}

void DrawCredits(ImVec2 position, float scale)
{
	BeginPanel("##cinematic-credits", position, ImVec2(400.0f * scale, 410.0f * scale), scale);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 p = ImGui::GetWindowPos();
	DrawHeader(draw, ImVec2(p.x + 25.0f * scale, p.y + 23.0f * scale), scale,
		"PROYECTO ACADEMICO  /  UAB", "CREDITOS", "Desarrollado para la asignatura VGI");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 145.0f * scale));
	ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "ESCAPE THE UAB");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 180.0f * scale));
	ImGui::TextWrapped("Un proyecto colaborativo de videojuego 3D sobre el motor grafico y las herramientas de VGI.");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 238.0f * scale));
	ImGui::TextUnformatted("C++20  /  OpenGL  /  Dear ImGui");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 270.0f * scale));
	ImGui::TextUnformatted("Universitat Autonoma de Barcelona  /  2026");
	if (BackLink(ImVec2(p.x + 25.0f * scale, p.y + 354.0f * scale), scale)) PopPage();
	EndPanel();
}

void DrawMultiplayerPage(ImVec2 position, float scale, const MultiplayerContext& multiplayer)
{
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float x = position.x;
	draw->AddText(ImVec2(x, position.y), kGold, "ENCUENTRO EN RED");
	draw->AddText(nullptr, 32.0f * scale, ImVec2(x, position.y + 31.0f * scale), kPaper, "MULTIJUGADOR");
	draw->AddText(ImVec2(x, position.y + 78.0f * scale), kMuted, "Crea una sala o conectate a una partida.");
	draw->AddText(ImVec2(x, position.y + 103.0f * scale), kMuted, "La sesion usa el servicio de red existente.");
	if (!multiplayer.panelVisible) PopPage();
}
}

void DrawCinematicMenu(const MenuContext& menu, const MultiplayerContext& multiplayer, float uiScale)
{
	if (menu.state == GAME_STATE_PLAYING) return;
	if (menu.state == GAME_STATE_MAIN_MENU && rememberedStatePage != Page::Main && page == Page::Main)
		ResetNavigation(Page::Main);
	if (menu.state == GAME_STATE_PAUSED && rememberedStatePage != Page::Pause && page == Page::Main)
		ResetNavigation(Page::Pause);
	if (menu.state == GAME_STATE_PLAYING && (page == Page::Pause || page == Page::Main))
		ResetNavigation(Page::Main);
	if (menu.state == GAME_STATE_MAIN_MENU && page == Page::Pause) ResetNavigation(Page::Main);
	if (menu.state == GAME_STATE_PAUSED && page == Page::Main) ResetNavigation(Page::Pause);
	if (page == Page::Multiplayer && !multiplayer.panelVisible) PopPage();

	ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 origin(viewport->Pos.x, viewport->Pos.y);
	const ImVec2 size = viewport->Size;
	const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
	transitionTime = std::min(0.24f, transitionTime + dt);
	if (page == Page::Main || page == Page::Pause || IsInsideMenu())
	{
		ImDrawList* background = ImGui::GetBackgroundDrawList();
		DrawBackdrop(background, origin, size);
	}

	ImGui::SetNextWindowPos(origin, ImGuiCond_Always);
	ImGui::SetNextWindowSize(size, ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(0, 0, 0, 0));
	ImGui::Begin("##cinematic-menu-layer", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground);
	const float left = origin.x + 7.0f * size.x / 1280.0f;
	const float top = origin.y + (page == Page::Main
		? std::max(24.0f * uiScale, size.y * 0.06f)
		: std::max(45.0f * uiScale, size.y * 0.19f));
	if (page == Page::Main) DrawMain(menu, multiplayer, ImVec2(left, top), uiScale, dt);
	else if (page == Page::Pause) DrawPause(menu, ImVec2(left, top), uiScale, dt);
	else if (page == Page::Options) DrawOptions(menu, ImVec2(origin.x + size.x - 435.0f * uiScale,
		origin.y + size.y * 0.5f - 205.0f * uiScale), uiScale, page);
	else if (page == Page::Audio || page == Page::Graphics || page == Page::Controls || page == Page::Accessibility)
		DrawOptions(menu, ImVec2(origin.x + size.x - 435.0f * uiScale,
			origin.y + size.y * 0.5f - 205.0f * uiScale), uiScale, page);
	else if (page == Page::Credits)
		DrawCredits(ImVec2(origin.x + size.x - 435.0f * uiScale, origin.y + size.y * 0.5f - 205.0f * uiScale), uiScale);
	else if (page == Page::Multiplayer)
		DrawMultiplayerPage(ImVec2(origin.x + 54.0f * uiScale, origin.y + size.y - 145.0f * uiScale), uiScale, multiplayer);

	if ((page == Page::Main || page == Page::Pause || page == Page::Multiplayer) && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
		keyboardSelection = (keyboardSelection + 1) % (page == Page::Main ? 5 : page == Page::Pause ? 3 : 1);
	if ((page == Page::Main || page == Page::Pause || page == Page::Multiplayer) && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
		keyboardSelection = (keyboardSelection + (page == Page::Main ? 4 : page == Page::Pause ? 2 : 0)) %
			(page == Page::Main ? 5 : page == Page::Pause ? 3 : 1);

	const float fade = transitionTime < 0.10f ? transitionTime / 0.10f : 1.0f - (transitionTime - 0.10f) / 0.14f;
	if (transitionTime < 0.24f)
		ImGui::GetForegroundDrawList()->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y),
			IM_COL32(0, 0, 0, static_cast<int>(std::clamp(fade, 0.0f, 1.0f) * 150.0f)));

	ImGui::End();
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
}

bool HandleCinematicMenuEscape(GameState state, bool& multiplayerPanelVisible)
{
	if (state != GAME_STATE_MAIN_MENU && state != GAME_STATE_PAUSED) return false;
	if (!IsInsideMenu()) return false;
	if (page == Page::Multiplayer) multiplayerPanelVisible = false;
	PopPage();
	return true;
}

bool IsMultiplayerPageOpen()
{
	return page == Page::Multiplayer;
}
}
