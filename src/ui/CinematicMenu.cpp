#include "src/ui/CinematicMenu.h"

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "src/audio/AudioManager.h"
#include "src/rendering/RetroSettings.h"
#include "src/app/input/GamepadInput.h"
#include "src/app/input/GamepadImGui.h"
#include "src/ui/PlayStationGlyphs.h"
#include "src/ui/DualShockGuide.h"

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
	Multiplayer,
	Confirm
};

enum class ConfirmAction { QuitGame, MainMenu };

constexpr ImU32 kPaper = IM_COL32(230, 227, 216, 255);
constexpr ImU32 kGold = IM_COL32(233, 193, 110, 255);
constexpr ImU32 kMuted = IM_COL32(170, 178, 166, 255);

Page page = Page::Main;
Page rememberedStatePage = Page::Main;
GameState rememberedGameState = GAME_STATE_MAIN_MENU;
std::array<Page, 6> pageStack{};
int stackSize = 0;
// The row that had focus on each page, restored when a submenu returns to it.
std::array<int, 10> lastSelection{};
int rowCursor = 0;      // widget rows drawn so far this frame (settings pages)
int rowsLastFrame = 0;  // rows drawn last frame; bounds Up/Down on settings pages
ConfirmAction confirmAction = ConfirmAction::QuitGame;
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
	lastSelection[static_cast<int>(page)] = keyboardSelection;
	if (stackSize < static_cast<int>(pageStack.size())) pageStack[stackSize++] = page;
	page = next;
	transitionTime = 0.0f;
	keyboardSelection = 0;
	rowsLastFrame = 0;
	keyboardNavigationMode = true;
	ResetItemAnimations();
}

void PopPage()
{
	if (stackSize > 0) page = pageStack[--stackSize];
	else page = rememberedStatePage;
	transitionTime = 0.0f;
	keyboardSelection = lastSelection[static_cast<int>(page)];
	rowsLastFrame = 0;
	keyboardNavigationMode = true;
	ResetItemAnimations();
}

void ResetNavigation(Page root)
{
	page = root;
	rememberedStatePage = root;
	stackSize = 0;
	keyboardSelection = 0;
	lastSelection.fill(0);
	rowsLastFrame = 0;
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
		app::input::MenuConfirmPressed())
		return true;
	return clicked;
}

bool RowSelected(int index) { return keyboardNavigationMode && keyboardSelection == index; }

// Outline for the widget just drawn when the controller/keyboard focus is on its row.
void DrawRowMark(bool selected, float scale)
{
	if (!selected) return;
	const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
	ImDrawList* draw = ImGui::GetWindowDrawList();
	draw->AddRect(ImVec2(a.x - 6.0f * scale, a.y - 2.0f * scale), ImVec2(b.x + 6.0f * scale, b.y + 2.0f * scale),
		kGold, 0.0f, 0, std::max(1.0f, 1.5f * scale));
	draw->AddRectFilled(ImVec2(a.x - 14.0f * scale, a.y), ImVec2(a.x - 10.0f * scale, b.y), kGold);
}

bool BackLink(const ImVec2& position, float scale, int row)
{
	ImGui::SetCursorScreenPos(position);
	const bool back = ImGui::InvisibleButton("<  VOLVER", ImVec2(170.0f * scale, 34.0f * scale));
	const bool selected = RowSelected(row);
	const bool active = ImGui::IsItemHovered() || selected;
	ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), 17.0f * scale, position,
		active ? kGold : kMuted, "<  VOLVER");
	if (selected) DrawRowMark(true, scale);
	return back || (selected && app::input::MenuConfirmPressed());
}

// Settings rows: each interactive widget takes the next row index. Left/Right adjust the focused value (with
// ImGui's controlled key repeat), Cross toggles/activates. The mouse keeps working through the ImGui widgets.
bool NavSliderFloat(const char* label, float* value, float low, float high, const char* format, float scale)
{
	const int row = rowCursor++;
	ImGui::SetNextItemWidth(300.0f * scale);
	bool changed = ImGui::SliderFloat(label, value, low, high, format);
	if (RowSelected(row)) {
		const int direction = (app::input::MenuRightPressed() ? 1 : 0) - (app::input::MenuLeftPressed() ? 1 : 0);
		if (direction != 0) { *value = std::clamp(*value + direction * (high - low) / 40.0f, low, high); changed = true; }
	}
	DrawRowMark(RowSelected(row), scale);
	return changed;
}

bool NavSliderInt(const char* label, int* value, int low, int high, const char* format, float scale)
{
	const int row = rowCursor++;
	ImGui::SetNextItemWidth(300.0f * scale);
	bool changed = ImGui::SliderInt(label, value, low, high, format);
	if (RowSelected(row)) {
		const int step = std::max(1, (high - low) / 40);
		const int direction = (app::input::MenuRightPressed() ? 1 : 0) - (app::input::MenuLeftPressed() ? 1 : 0);
		if (direction != 0) { *value = std::clamp(*value + direction * step, low, high); changed = true; }
	}
	DrawRowMark(RowSelected(row), scale);
	return changed;
}

bool NavCheckbox(const char* label, bool* value, float scale)
{
	const int row = rowCursor++;
	bool changed = ImGui::Checkbox(label, value);
	if (RowSelected(row) && app::input::MenuConfirmPressed()) { *value = !*value; changed = true; }
	DrawRowMark(RowSelected(row), scale);
	return changed;
}

bool NavCombo(const char* label, int* value, const char* const* items, int count, float scale)
{
	const int row = rowCursor++;
	ImGui::SetNextItemWidth(300.0f * scale);
	bool changed = ImGui::Combo(label, value, items, count);
	if (RowSelected(row)) {
		const int direction = (app::input::MenuRightPressed() ? 1 : 0) - (app::input::MenuLeftPressed() ? 1 : 0);
		const int next = direction != 0 ? std::clamp(*value + direction, 0, count - 1)
			: (app::input::MenuConfirmPressed() ? (*value + 1) % count : *value);
		if (next != *value) { *value = next; changed = true; }
	}
	DrawRowMark(RowSelected(row), scale);
	return changed;
}

bool NavButton(const char* label, float scale)
{
	const int row = rowCursor++;
	bool pressed = ImGui::Button(label);
	if (RowSelected(row) && app::input::MenuConfirmPressed()) pressed = true;
	DrawRowMark(RowSelected(row), scale);
	return pressed;
}

float OptionsPanelHeight(Page activePage)
{
	// Give long settings pages room for their final control and keep VOLVER below it.
	if (activePage == Page::Graphics) return 480.0f;
	if (activePage == Page::Controls) return 600.0f;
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
	{
		confirmAction = ConfirmAction::QuitGame;
		PushPage(Page::Confirm);
	}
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
		confirmAction = ConfirmAction::MainMenu;
		PushPage(Page::Confirm);
	}
}

// Destructive choices ask first; the safe answer (CANCELAR) has the initial focus and Circle also cancels.
void DrawConfirm(const MenuContext& menu, ImVec2 origin, float scale, float dt)
{
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float width = std::min(540.0f * scale, ImGui::GetMainViewport()->Size.x * 0.43f);
	const bool quit = confirmAction == ConfirmAction::QuitGame;
	draw->AddText(ImGui::GetFont(), 15.0f * scale, ImVec2(origin.x, origin.y), kMuted, "CONFIRMACION");
	draw->AddText(ImGui::GetFont(), 44.0f * scale, ImVec2(origin.x - 2.0f * scale, origin.y + 29.0f * scale), kPaper,
		quit ? "SALIR DEL JUEGO?" : "VOLVER AL MENU?");
	draw->AddText(ImGui::GetFont(), 17.0f * scale, ImVec2(origin.x, origin.y + 86.0f * scale), kMuted,
		quit ? "Se cerrara EscapeTheUAB." : "Se abandonara la partida en curso.");
	const float startY = origin.y + 126.0f * scale;
	if (MenuRow("CANCELAR", nullptr, 0, 2, ImVec2(origin.x, startY), width, scale, dt)) PopPage();
	if (MenuRow(quit ? "SALIR" : "MENU PRINCIPAL", nullptr, 1, 2, ImVec2(origin.x, startY + 57.0f * scale), width, scale, dt))
	{
		if (quit) glfwSetWindowShouldClose(menu.window, true);
		else { menu.state = GAME_STATE_MAIN_MENU; ResetNavigation(Page::Main); }
	}
}

void DrawOptions(const MenuContext& menu, ImVec2 position, float scale, Page activePage)
{
	const float x = position.x + 44.0f * scale;
	const float y = position.y + 140.0f * scale;
	const float panelHeight = OptionsPanelHeight(activePage);
	// ImGui's spatial navigation stays off here: the page keeps one row selection (rows above and below).
	BeginPanel("##cinematic-options", position, ImVec2(400.0f * scale, panelHeight * scale), scale);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImVec2 p = ImGui::GetWindowPos();
	DrawHeader(draw, ImVec2(p.x + 25.0f * scale, p.y + 23.0f * scale), scale,
		"CONFIGURACION", "OPCIONES", "Ajustes disponibles en esta version");
	const ImVec4 goldText(0.91f, 0.76f, 0.43f, 1.0f);
	int backRow = 0;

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
		backRow = static_cast<int>(rows.size());
	}
	else if (activePage == Page::Audio)
	{
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(goldText, "VOLUMEN MAESTRO");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 35.0f * scale));
		if (NavSliderFloat("##master-volume", &menu.masterVolumePercent, 0.0f, 100.0f, "%.0f%%", scale))
			menu.audio.setMasterVolume(menu.masterVolumePercent / 100.0f);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 82.0f * scale));
		ImGui::TextWrapped("Controla el nivel general del audio del juego.");
		backRow = rowCursor;
	}
	else if (activePage == Page::Graphics)
	{
		auto& settings = menu.retroSettings;
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(goldText, "PSX CLASSIC  /  IMAGEN");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 30.0f * scale));
		bool changed = NavSliderInt("Altura interna", &settings.internalHeight, retro::kMinHeight, retro::kMaxHeight, "%d", scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 74.0f * scale));
		changed |= NavSliderInt("Bits de color", &settings.bitsPerChannel, 3, 8, "%d", scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 118.0f * scale));
		changed |= NavSliderFloat("Dithering", &settings.ditherStrength, 0.0f, 1.5f, "%.2f", scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 162.0f * scale));
		changed |= NavSliderFloat("Saturacion", &settings.saturation, 0.5f, 1.5f, "%.2f", scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 206.0f * scale));
		changed |= NavSliderFloat("Contraste", &settings.contrast, 0.8f, 1.3f, "%.2f", scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 250.0f * scale));
		changed |= NavSliderFloat("Vineta", &settings.vignette, 0.0f, 0.10f, "%.2f", scale);
		if (changed) { settings.modified = true; retro::Sanitize(settings); }
		backRow = rowCursor;
	}
	else if (activePage == Page::Controls)
	{
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(goldText, "TECLADO Y RATON");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 28.0f * scale));
		NavSliderFloat("Sensibilidad del raton", &menu.retroSettings.mouseSensitivity, 0.1f, 4.0f, "%.2fx", scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 76.0f * scale));
		ImGui::TextColored(goldText, "DUALSHOCK 4");
		if (menu.gamepadSettings) {
			ImGui::SetCursorScreenPos(ImVec2(x, y + 98.0f * scale));
			ImGui::Text("%s | Ultimo usado: %s", menu.gamepadConnected ? "Conectado" : "No detectado", menu.lastInputDevice);
			ImGui::SetCursorScreenPos(ImVec2(x, y + 118.0f * scale));
			ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
			ImGui::PushTextWrapPos(x + 340.0f * scale);
			ImGui::TextWrapped("%s", menu.controllerStatus && menu.controllerStatus[0] ? menu.controllerStatus : "Sin informacion HID");
			ImGui::PopTextWrapPos();
			ImGui::PopStyleColor();
			float row = y + 172.0f * scale;
			const float step = 30.0f * scale;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Zona muerta movimiento", &menu.gamepadSettings->moveDeadzone, 0.0f, 0.8f, "%.2f", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Zona muerta camara", &menu.gamepadSettings->lookDeadzone, 0.0f, 0.8f, "%.2f", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Sensibilidad camara DS4", &menu.gamepadSettings->cameraSensitivity, 0.1f, 4.0f, "%.2fx", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderInt("Volumen fisico DS4", &menu.gamepadSettings->speakerVolumePercent, 0, 100, "%d%%", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Ganancia voz DS4", &menu.gamepadSettings->voiceGain, 0.0f, 3.0f, "%.2fx", scale); row += step;
			static const char* voiceModes[] = { "Normal: ordenador", "Inmersivo: mando", "Presentacion: ambos" };
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavCombo("Voz de Hirity", &menu.gamepadSettings->voiceMode, voiceModes, 3, scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavCheckbox("Luz directa (ignora DS4Windows)", &menu.gamepadSettings->forceDirectEffects, scale);
		}
		backRow = rowCursor;
	}
	else if (activePage == Page::Accessibility)
	{
		auto& settings = menu.retroSettings;
		ImGui::SetCursorScreenPos(ImVec2(x, y));
		ImGui::TextColored(goldText, "LECTURA Y AVISOS");
		ImGui::SetCursorScreenPos(ImVec2(x, y + 34.0f * scale)); NavCheckbox("Subtitulos", &settings.subtitles, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 72.0f * scale)); NavCheckbox("Describir sonidos", &settings.soundCaptions, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 110.0f * scale)); NavCheckbox("Mostrar textos sin verificar", &settings.unverifiedSubtitles, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 148.0f * scale)); NavCheckbox("Aviso al agarrar objetos", &settings.pickupNotice, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 194.0f * scale)); NavCheckbox("Escala automatica", &settings.automaticUiScale, scale);
		if (!settings.automaticUiScale) {
			ImGui::SetCursorScreenPos(ImVec2(x, y + 228.0f * scale));
			NavSliderFloat("Escala de interfaz", &settings.manualUiScale, 0.75f, 1.75f, "%.2fx", scale);
		}
		ImGui::SetCursorScreenPos(ImVec2(x, y + 270.0f * scale));
		if (NavButton("Restaurar configuracion", scale)) { settings.automaticUiScale = true; settings.manualUiScale = 1.0f; }
		backRow = rowCursor;
	}

	if (BackLink(ImVec2(x, p.y + (panelHeight - 48.0f) * scale), scale, backRow)) PopPage();
	if (activePage != Page::Options) rowCursor = backRow + 1; // the back link is the last focusable row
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
	if (BackLink(ImVec2(p.x + 25.0f * scale, p.y + 354.0f * scale), scale, 0)) PopPage();
	EndPanel();
}

// Bottom hint strip: PlayStation glyphs when the last input came from the pad, plain keys otherwise.
void DrawControlHints(const ImVec2& origin, const ImVec2& size, float scale, bool listPage)
{
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	const float glyph = std::clamp(22.0f * scale, 16.0f, 48.0f);
	const float margin = std::max(24.0f * scale, size.x * 0.03f);
	ImVec2 cursor(origin.x + margin, origin.y + size.y - margin - glyph);
	const ImU32 text = IM_COL32(210, 208, 196, 230);
	if (app::input::LastInputWasGamepad())
	{
		cursor.x += ui::ps::DrawHint(draw, cursor, glyph, ui::ps::Glyph::DpadAll, listPage ? "Elegir" : "Elegir / ajustar", text) + glyph;
		cursor.x += ui::ps::DrawHint(draw, cursor, glyph, ui::ps::Glyph::Cross, "Confirmar", text) + glyph;
		ui::ps::DrawHint(draw, cursor, glyph, ui::ps::Glyph::Circle, "Volver", text);
	}
	else
	{
		const float fontSize = glyph * 0.78f;
		draw->AddText(ImGui::GetFont(), fontSize, cursor, text,
			"Flechas: elegir / ajustar     Intro: confirmar     Esc: volver");
	}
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
	const bool settingsPage = page == Page::Audio || page == Page::Graphics || page == Page::Controls ||
		page == Page::Accessibility;
	const int navCount = page == Page::Main ? 5 : page == Page::Pause ? 3 : page == Page::Options ? 5 :
		page == Page::Credits ? 1 : page == Page::Confirm ? 2 : settingsPage ? rowsLastFrame : 0;
	if (navCount > 0)
	{
		// Mouse, keyboard arrows, D-pad and left stick share one row selection; ImGui provides the key repeat.
		const bool down = app::input::MenuDownPressed(), up = app::input::MenuUpPressed();
		if (down) { keyboardNavigationMode = true; keyboardSelection = (keyboardSelection + 1) % navCount; }
		if (up) { keyboardNavigationMode = true; keyboardSelection = (keyboardSelection + navCount - 1) % navCount; }
		if (app::input::MenuLeftPressed() || app::input::MenuRightPressed() || app::input::MenuConfirmPressed())
			keyboardNavigationMode = true;
		keyboardSelection = std::clamp(keyboardSelection, 0, navCount - 1);
	}
	// Circle goes back one level (or resumes from the pause root); it never reaches the character.
	if (app::input::MenuBackPressed())
	{
		keyboardNavigationMode = true;
		if (IsInsideMenu())
		{
			if (page == Page::Multiplayer) multiplayer.panelVisible = false;
			PopPage();
		}
		else if (page == Page::Pause)
		{
			menu.state = GAME_STATE_PLAYING;
			menu.resetMouseLook();
			ResetNavigation(Page::Main);
			return;
		}
	}
	rowCursor = 0;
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
	else if (page == Page::Confirm) DrawConfirm(menu, ImVec2(left, top), uiScale, dt);
	else if (page == Page::Credits)
		DrawCredits(ImVec2(left, origin.y + size.y * 0.5f - 205.0f * uiScale), uiScale);
	else if (page == Page::Multiplayer)
		DrawMultiplayerPage(ImVec2(left, origin.y + 48.0f * uiScale), uiScale, multiplayer);

	if (settingsPage) rowsLastFrame = rowCursor;
	if (page == Page::Pause || page == Page::Controls)
	{
		// Reference picture of the pad on the right; it stays visible with or without a connected controller.
		const float margin = std::max(24.0f * uiScale, size.x * 0.03f);
		const float leftEdge = left + (page == Page::Pause ? 580.0f : 450.0f) * uiScale;
		ui::DrawDualShockGuide(ImGui::GetForegroundDrawList(),
			ImVec2(std::min(leftEdge, origin.x + size.x * 0.6f), origin.y + size.y * 0.12f),
			ImVec2(origin.x + size.x - margin, origin.y + size.y * 0.88f), uiScale, menu.gamepadConnected);
	}
	DrawControlHints(origin, size, uiScale, page == Page::Main || page == Page::Pause || page == Page::Confirm);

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
