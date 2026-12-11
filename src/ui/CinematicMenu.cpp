#include "src/ui/CinematicMenu.h"

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "src/audio/AudioManager.h"
#include "src/rendering/RetroSettings.h"
#include "src/app/input/GamepadInput.h"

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

constexpr ImU32 kPaper = IM_COL32(230, 227, 216, 255);
constexpr ImU32 kGold = IM_COL32(233, 193, 110, 255);
constexpr ImU32 kMuted = IM_COL32(170, 178, 166, 255);

Page page = Page::Main;
Page rememberedStatePage = Page::Main;
GameState rememberedGameState = GAME_STATE_MAIN_MENU;
std::array<Page, 5> pageStack{};
int stackSize = 0;
float transitionTime = 0.0f;
float hoverOffset[6]{};
float pressTime[6]{};
int keyboardSelection = 0;
bool keyboardNavigationMode = true;

void ResetItemAnimations()
{
	std::fill(hoverOffset, hoverOffset + 6, 0.0f);
	std::fill(pressTime, pressTime + 6, 0.0f);
}

void PushPage(Page next)
{
	if (stackSize < static_cast<int>(pageStack.size())) pageStack[stackSize++] = page;
	page = next;
	transitionTime = 0.0f;
	keyboardSelection = 0;
	keyboardNavigationMode = true;
	ResetItemAnimations();
}

void PopPage()
{
	if (stackSize > 0) page = pageStack[--stackSize];
	else page = rememberedStatePage;
	transitionTime = 0.0f;
	keyboardSelection = 0;
	keyboardNavigationMode = true;
	ResetItemAnimations();
}

void ResetNavigation(Page root)
{
	page = root;
	rememberedStatePage = root;
	stackSize = 0;
	keyboardSelection = 0;
	keyboardNavigationMode = true;
	ResetItemAnimations();
	transitionTime = 0.0f;
}

// Update even when the menu is not drawn and before keyboard events navigate it.
void SyncNavigation(GameState state)
{
	if (state == rememberedGameState) return;
	rememberedGameState = state;
	ResetNavigation(state == GAME_STATE_PAUSED ? Page::Pause : Page::Main);
}

bool IsInsideMenu()
{
	return page != Page::Main && page != Page::Pause;
}

void DrawBackdrop(ImDrawList* draw, const ImVec2& topLeft, const ImVec2& size)
{
	const ImVec2 bottomRight(topLeft.x + size.x, topLeft.y + size.y);
	// A soft left-to-right ink wash keeps the photographed scene readable without a panel.
	draw->AddRectFilledMultiColor(topLeft, bottomRight,
		IM_COL32(3, 9, 11, 125), IM_COL32(3, 9, 11, 18),
		IM_COL32(3, 9, 11, 86), IM_COL32(3, 9, 11, 8));
	draw->AddRectFilledMultiColor(topLeft, ImVec2(topLeft.x + size.x * 0.43f, bottomRight.y),
		IM_COL32(4, 10, 12, 68), IM_COL32(4, 10, 12, 0),
		IM_COL32(4, 10, 12, 42), IM_COL32(4, 10, 12, 0));
}

bool MenuRow(const char* label, const char* detail, int index, int rowCount,
	ImVec2 position, float width, float scale, float dt)
{
	(void)detail;
	const float rowHeight = 52.0f * scale;
	ImGui::SetCursorScreenPos(position);
	ImGui::PushID(index);
	const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, rowHeight));
	const bool hovered = ImGui::IsItemHovered();
	if (hovered && !keyboardNavigationMode) keyboardSelection = index;
	const bool active = keyboardNavigationMode ? keyboardSelection == index : hovered;
	const float targetOffset = active ? 5.0f * scale : 0.0f;
	hoverOffset[index] += (targetOffset - hoverOffset[index]) * (1.0f - std::exp(-dt / 0.075f));
	if (clicked) pressTime[index] = 0.11f;
	pressTime[index] = std::max(0.0f, pressTime[index] - dt);
	const float pulse = pressTime[index] > 0.0f ? std::sin((0.11f - pressTime[index]) / 0.11f * 3.14159f) : 0.0f;
	const float x = position.x + hoverOffset[index] - pulse * 2.0f * scale;
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImU32 titleColor = active ? kGold : kPaper;
	const float titleSize = 25.0f * scale;
	const ImVec2 labelSize = ImGui::GetFont()->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, label);
	draw->AddText(ImGui::GetFont(), titleSize, ImVec2(x, position.y + (rowHeight - labelSize.y) * 0.5f), titleColor, label);
	ImGui::PopID();
	if (!clicked && keyboardNavigationMode && keyboardSelection == index && rowCount > 0 &&
		(ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Space)))
		return true;
	return clicked;
}

bool BackLink(const ImVec2& position, float scale)
{
	ImGui::SetCursorScreenPos(position);
	const bool back = ImGui::InvisibleButton("<  VOLVER", ImVec2(170.0f * scale, 34.0f * scale));
	const bool active = ImGui::IsItemHovered() || ImGui::IsItemFocused();
	ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), 17.0f * scale, position,
		active ? kGold : kMuted, "<  VOLVER");
	return back;
}

float OptionsPanelHeight(Page activePage)
{
	// Give long settings pages room for their final control and keep VOLVER below it.
	if (activePage == Page::Graphics) return 480.0f;
	if (activePage == Page::Controls) return 530.0f;
	if (activePage == Page::Accessibility) return 520.0f;
	return 410.0f;
}

void DrawHeader(ImDrawList* draw, ImVec2 origin, float scale, const char* eyebrow, const char* title,
	const char* subtitle)
{
	draw->AddText(ImVec2(origin.x, origin.y), kGold, eyebrow);
	draw->AddText(ImGui::GetFont(), 32.0f * scale, ImVec2(origin.x, origin.y + 24.0f * scale), kPaper, title);
	if (subtitle && subtitle[0] != '\0') draw->AddText(ImVec2(origin.x, origin.y + 67.0f * scale), kMuted, subtitle);
}

void BeginPanel(const char* id, ImVec2 position, ImVec2 size, float scale)
{
	ImGui::SetNextWindowPos(position, ImGuiCond_Always);
	ImGui::SetNextWindowSize(size, ImGuiCond_Always);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f * scale, 20.0f * scale));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(7, 16, 18, 0));
	ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(233, 193, 110, 0));
	ImGui::PushStyleColor(ImGuiCol_Text, kPaper);
	ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(20, 31, 31, 255));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(34, 46, 42, 255));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(40, 48, 40, 255));
	ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(233, 193, 110, 255));
	ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(245, 208, 132, 255));
	ImGui::PushStyleColor(ImGuiCol_CheckMark, IM_COL32(233, 193, 110, 255));
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(7, 16, 18, 90));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(7, 16, 18, 125));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(7, 16, 18, 160));
	ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);
	const float globalFontScale = ImGui::GetIO().FontGlobalScale;
	ImGui::SetWindowFontScale(globalFontScale > 0.0f ? scale / globalFontScale : scale);
}

void EndPanel()
{
	ImGui::SetWindowFontScale(1.0f);
	ImGui::End();
	ImGui::PopStyleColor(12);
	ImGui::PopStyleVar(3);
}

void DrawMain(const MenuContext& menu, const MultiplayerContext& multiplayer, ImVec2 origin, float scale, float dt)
{
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float width = std::min(540.0f * scale, ImGui::GetMainViewport()->Size.x * 0.43f);
	draw->AddText(ImGui::GetFont(), 15.0f * scale, ImVec2(origin.x, origin.y), kMuted, "UAB  /  VGI");
	draw->AddText(ImGui::GetFont(), 58.0f * scale, ImVec2(origin.x - 2.0f * scale, origin.y + 28.0f * scale), kPaper, "ESCAPE");
	draw->AddText(ImGui::GetFont(), 58.0f * scale, ImVec2(origin.x - 2.0f * scale, origin.y + 88.0f * scale), kGold, "THE UAB");

	const float startY = origin.y + 174.0f * scale;
	if (MenuRow("JUGAR", nullptr, 0, 5, ImVec2(origin.x, startY), width, scale, dt))
	{
		menu.state = GAME_STATE_PLAYING;
		menu.resetMouseLook();
		ResetNavigation(Page::Main);
	}
	if (MenuRow("MULTIJUGADOR", nullptr, 1, 5,
		ImVec2(origin.x, startY + 52.0f * scale), width, scale, dt))
	{
		multiplayer.panelVisible = true;
		PushPage(Page::Multiplayer);
	}
	if (MenuRow("OPCIONES", nullptr, 2, 5,
		ImVec2(origin.x, startY + 104.0f * scale), width, scale, dt)) PushPage(Page::Options);
	if (MenuRow("CREDITOS", nullptr, 3, 5,
		ImVec2(origin.x, startY + 156.0f * scale), width, scale, dt)) PushPage(Page::Credits);
	if (MenuRow("SALIR", nullptr, 4, 5,
		ImVec2(origin.x, startY + 208.0f * scale), width, scale, dt))
		glfwSetWindowShouldClose(menu.window, true);
}

void DrawPause(const MenuContext& menu, ImVec2 origin, float scale, float dt)
{
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float width = std::min(540.0f * scale, ImGui::GetMainViewport()->Size.x * 0.43f);
	draw->AddText(ImGui::GetFont(), 15.0f * scale, ImVec2(origin.x, origin.y), kMuted, "PAUSA");
	draw->AddText(ImGui::GetFont(), 54.0f * scale, ImVec2(origin.x - 2.0f * scale, origin.y + 29.0f * scale), kPaper, "SECTOR EN PAUSA");
	const float startY = origin.y + 113.0f * scale;
	if (MenuRow("REANUDAR", nullptr, 0, 3, ImVec2(origin.x, startY), width, scale, dt))
	{
		menu.state = GAME_STATE_PLAYING;
		menu.resetMouseLook();
		ResetNavigation(Page::Main);
	}
	if (MenuRow("OPCIONES", nullptr, 1, 3,
		ImVec2(origin.x, startY + 57.0f * scale), width, scale, dt)) PushPage(Page::Options);
	if (MenuRow("MENU PRINCIPAL", nullptr, 2, 3,
		ImVec2(origin.x, startY + 114.0f * scale), width, scale, dt))
	{
		menu.state = GAME_STATE_MAIN_MENU;
		ResetNavigation(Page::Main);
	}
}

void DrawOptions(const MenuContext& menu, ImVec2 position, float scale, Page activePage)
{
	const float x = position.x + 44.0f * scale;
	const float y = position.y + 140.0f * scale;
	const float panelHeight = OptionsPanelHeight(activePage);
	BeginPanel("##cinematic-options", position, ImVec2(400.0f * scale, panelHeight * scale), scale);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 p = ImGui::GetWindowPos();
	DrawHeader(draw, ImVec2(p.x + 25.0f * scale, p.y + 23.0f * scale), scale,
		"CONFIGURACION", "OPCIONES", "Ajustes disponibles en esta version");

	if (activePage == Page::Options)
	{
		const std::array<std::pair<const char*, const char*>, 4> rows{{
			{"AUDIO", ""}, {"GRAFICOS", ""},
			{"CONTROLES", ""}, {"ACCESIBILIDAD", ""}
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
		ImGui::SetCursorScreenPos(ImVec2(x, y + 32.0f * scale));
		ImGui::SetNextItemWidth(300.0f * scale);
		ImGui::SliderFloat("Sensibilidad del raton", &menu.retroSettings.mouseSensitivity, 0.1f, 4.0f, "%.2fx");
		const std::array<std::pair<const char*, const char*>, 5> controls{{
			{"W  A  S  D", "Moverse"}, {"RATON", "Mirar alrededor"},
			{"E", "Interactuar / coger"}, {"F", "Linterna"}, {"ESC", "Pausa"}
		}};
		for (int i = 0; i < static_cast<int>(controls.size()); ++i)
		{
			const float lineY = y + (72.0f + i * 25.0f) * scale;
			ImGui::SetCursorScreenPos(ImVec2(x, lineY)); ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "%s", controls[i].first);
			ImGui::SameLine(x + 150.0f * scale); ImGui::TextUnformatted(controls[i].second);
		}
		ImGui::SetCursorScreenPos(ImVec2(x, y + 208.0f * scale));
		ImGui::TextColored(ImVec4(0.91f, 0.76f, 0.43f, 1.0f), "DUALSHOCK 4");
		if (menu.gamepadSettings) {
			ImGui::SetCursorScreenPos(ImVec2(x, y + 232.0f * scale));
			ImGui::Text("%s | Ultimo usado: %s", menu.gamepadConnected ? "Conectado" : "No detectado", menu.lastInputDevice);
			ImGui::SetCursorScreenPos(ImVec2(x, y + 258.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::SliderFloat("Zona muerta movimiento", &menu.gamepadSettings->moveDeadzone, 0.0f, 0.8f, "%.2f");
			ImGui::SetCursorScreenPos(ImVec2(x, y + 288.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::SliderFloat("Zona muerta camara", &menu.gamepadSettings->lookDeadzone, 0.0f, 0.8f, "%.2f");
			ImGui::SetCursorScreenPos(ImVec2(x, y + 318.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::SliderFloat("Sensibilidad camara DS4", &menu.gamepadSettings->cameraSensitivity, 0.1f, 4.0f, "%.2fx");
			ImGui::SetCursorScreenPos(ImVec2(x, y + 348.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::SliderInt("Volumen fisico DS4", &menu.gamepadSettings->speakerVolumePercent, 0, 100, "%d%%");
			ImGui::SetCursorScreenPos(ImVec2(x, y + 378.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::SliderFloat("Ganancia voz DS4", &menu.gamepadSettings->voiceGain, 0.0f, 3.0f, "%.2fx");
			static const char* voiceModes[] = { "Normal: ordenador", "Inmersivo: mando", "Presentacion: ambos" };
			ImGui::SetCursorScreenPos(ImVec2(x, y + 408.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::Combo("Voz de Hirity", &menu.gamepadSettings->voiceMode, voiceModes, 3);
			ImGui::SetCursorScreenPos(ImVec2(x, y + 442.0f * scale));
			ImGui::TextWrapped("Stick izq.: mover | stick der.: mirar | L3: correr | L2: agacharse | R2: interactuar / mantener / soltar | Triangulo: linterna | Panel tactil: movil | Options: pausa");
		}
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
		ImGui::SetCursorScreenPos(ImVec2(x, y + 194.0f * scale)); ImGui::Checkbox("Escala automatica", &settings.automaticUiScale);
		if (!settings.automaticUiScale) {
			ImGui::SetCursorScreenPos(ImVec2(x, y + 228.0f * scale)); ImGui::SetNextItemWidth(300.0f * scale);
			ImGui::SliderFloat("Escala de interfaz", &settings.manualUiScale, 0.75f, 1.75f, "%.2fx");
		}
		ImGui::SetCursorScreenPos(ImVec2(x, y + 270.0f * scale));
		if (ImGui::Button("Restaurar configuracion")) { settings.automaticUiScale = true; settings.manualUiScale = 1.0f; }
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
	draw->AddText(ImVec2(x, position.y), kGold, "SECTOR DE RED");
	draw->AddText(ImGui::GetFont(), 42.0f * scale, ImVec2(x, position.y + 25.0f * scale), kPaper, "MULTIJUGADOR");
	if (!multiplayer.panelVisible) PopPage();
}
}

void DrawCinematicMenu(const MenuContext& menu, const MultiplayerContext& multiplayer, float uiScale)
{
	SyncNavigation(menu.state);
	if (menu.state == GAME_STATE_PLAYING || menu.state == GAME_STATE_RESULT) return;
	if (page == Page::Multiplayer && !multiplayer.panelVisible) PopPage();

	ImGuiViewport* viewport = ImGui::GetMainViewport();
	const ImVec2 origin(viewport->Pos.x, viewport->Pos.y);
	const ImVec2 size = viewport->Size;
	const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
	const ImGuiIO& io = ImGui::GetIO();
	if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		keyboardNavigationMode = false;
	transitionTime = std::min(0.24f, transitionTime + dt);
	const int navCount = page == Page::Main ? 5 : page == Page::Pause ? 3 : page == Page::Options ? 4 : 0;
	if (navCount > 0 && ImGui::IsKeyPressed(ImGuiKey_DownArrow))
	{
		keyboardNavigationMode = true;
		keyboardSelection = (keyboardSelection + 1) % navCount;
	}
	if (navCount > 0 && ImGui::IsKeyPressed(ImGuiKey_UpArrow))
	{
		keyboardNavigationMode = true;
		keyboardSelection = (keyboardSelection + navCount - 1) % navCount;
	}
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
	const float left = origin.x + std::max(52.0f * uiScale, size.x * 0.055f);
	const float top = origin.y + (page == Page::Main
		? std::max(28.0f * uiScale, size.y * 0.055f)
		: std::max(42.0f * uiScale, size.y * 0.14f));
	if (page == Page::Main) DrawMain(menu, multiplayer, ImVec2(left, top), uiScale, dt);
	else if (page == Page::Pause) DrawPause(menu, ImVec2(left, top), uiScale, dt);
	else if (page == Page::Options) DrawOptions(menu, ImVec2(left,
		origin.y + (size.y - OptionsPanelHeight(page) * uiScale) * 0.5f), uiScale, page);
	else if (page == Page::Audio || page == Page::Graphics || page == Page::Controls || page == Page::Accessibility)
		DrawOptions(menu, ImVec2(left,
			origin.y + (size.y - OptionsPanelHeight(page) * uiScale) * 0.5f), uiScale, page);
	else if (page == Page::Credits)
		DrawCredits(ImVec2(left, origin.y + size.y * 0.5f - 205.0f * uiScale), uiScale);
	else if (page == Page::Multiplayer)
		DrawMultiplayerPage(ImVec2(left, origin.y + 48.0f * uiScale), uiScale, multiplayer);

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
	SyncNavigation(state);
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
