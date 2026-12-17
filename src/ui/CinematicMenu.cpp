#include "src/ui/CinematicMenu.h"
#include "src/networking/replication/NetGame.h"

#include <GLFW/glfw3.h>
#include "imgui.h"
#include "src/audio/AudioManager.h"
#include "src/rendering/RetroSettings.h"
#include "src/app/input/GamepadInput.h"
#include "src/app/input/UiPadState.h"
#include "src/app/input/UiPadScript.h"
#include "src/ui/MenuNavigation.h"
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
// Who drives the menu (pad, keyboard or mouse) and this frame's navigation events.
ui::nav::Input navInput;
ui::nav::StickDigitizer navStick;
ui::nav::ModeTracker navMode;
ui::nav::Events ev;
bool confirmHeld = false;
bool swallowPending = true;
std::array<bool, 40> rowDisabled{};      // rows registered disabled while drawing this frame
std::array<bool, 40> rowDisabledLast{};  // layout of the previous frame, used to skip them when moving
bool FocusVisible() { return navMode.mode() != ui::nav::Mode::Mouse; }
void ShowFocus() { navMode.Open(app::input::LastInputWasGamepad() ? ui::nav::Mode::Pad : ui::nav::Mode::Keyboard, 0.0f); }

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
	ResetItemAnimations();
}

void PopPage()
{
	if (stackSize > 0) page = pageStack[--stackSize];
	else page = rememberedStatePage;
	transitionTime = 0.0f;
	keyboardSelection = lastSelection[static_cast<int>(page)];
	rowsLastFrame = 0;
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
	ResetItemAnimations();
	transitionTime = 0.0f;
	rowDisabledLast.fill(false);
}

// Update even when the menu is not drawn and before keyboard events navigate it.
void SyncNavigation(GameState state)
{
	if (state == rememberedGameState) return;
	rememberedGameState = state;
	ResetNavigation(state == GAME_STATE_PAUSED ? Page::Pause : Page::Main);
	// A menu just opened: focus is visible from the first frame, cursor noise is ignored briefly and anything
	// already held (the Options press that opened it, a stick pushed during play) does not fire.
	navMode.Open(app::input::LastInputWasGamepad() ? ui::nav::Mode::Pad : ui::nav::Mode::Keyboard);
	swallowPending = true;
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

// Visual states of an interactive row:
//   normal    paper text
//   hovered   gold text, slight shift (mouse)
//   focused   gold band + bar + chevron (pad/keyboard focus)
//   pressed   brighter band, text sinks (confirm held or just activated)
//   disabled  dim text, never focusable
void DrawFocusBand(ImDrawList* draw, ImVec2 a, ImVec2 b, float scale, bool pressed)
{
	const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.2f);
	const int fill = pressed ? 120 : 46 + static_cast<int>(pulse * 14.0f);
	const float pad = 8.0f * scale;
	const ImVec2 min(a.x - pad - 12.0f * scale, a.y), max(b.x + pad, b.y);
	draw->AddRectFilled(min, max, IM_COL32(233, 193, 110, fill));
	draw->AddRect(min, max, IM_COL32(233, 193, 110, pressed ? 255 : 150 + static_cast<int>(pulse * 70.0f)), 0.0f, 0,
		std::max(1.5f, 1.8f * scale));
	// Chevron pointing at the row, outside the band.
	const float h = (max.y - min.y) * 0.5f, cy = min.y + h, w = std::min(h * 0.9f, 11.0f * scale);
	const float x = min.x - 6.0f * scale;
	draw->AddTriangleFilled(ImVec2(x - w, cy - w * 0.8f), ImVec2(x - w, cy + w * 0.8f), ImVec2(x, cy), kGold);
}

bool MenuRow(const char* label, const char* detail, int index, int rowCount,
	ImVec2 position, float width, float scale, float dt)
{
	(void)detail; (void)rowCount;
	const float rowHeight = 52.0f * scale;
	ImGui::SetCursorScreenPos(position);
	ImGui::PushID(index);
	const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, rowHeight));
	const bool hovered = ImGui::IsItemHovered();
	if (hovered && !FocusVisible()) keyboardSelection = index;
	const bool focused = FocusVisible() && keyboardSelection == index;
	const bool active = focused || (hovered && !FocusVisible());
	const float targetOffset = active ? 5.0f * scale : 0.0f;
	hoverOffset[index] += (targetOffset - hoverOffset[index]) * (1.0f - std::exp(-dt / 0.075f));
	const bool activated = clicked || (focused && ev.confirm);
	if (activated) pressTime[index] = 0.14f;
	pressTime[index] = std::max(0.0f, pressTime[index] - dt);
	const bool pressed = pressTime[index] > 0.0f || (focused && confirmHeld);
	const float x = position.x + hoverOffset[index] + (pressed ? 2.0f * scale : 0.0f);
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const float titleSize = 25.0f * scale;
	const ImVec2 labelSize = ImGui::GetFont()->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, label);
	const float textY = position.y + (rowHeight - labelSize.y) * 0.5f + (pressed ? 1.0f * scale : 0.0f);
	if (focused)
		DrawFocusBand(draw, ImVec2(position.x + 8.0f * scale, position.y + 4.0f * scale),
			ImVec2(position.x + width, position.y + rowHeight - 4.0f * scale), scale, pressed);
	const ImU32 titleColor = pressed ? IM_COL32(255, 236, 190, 255) : (active ? kGold : kPaper);
	draw->AddText(ImGui::GetFont(), titleSize, ImVec2(x + (focused ? 14.0f * scale : 0.0f), textY), titleColor, label);
	ImGui::PopID();
	return activated;
}

bool RowSelected(int index) { return FocusVisible() && keyboardSelection == index; }

// Registers the next interactive row of a settings page. Disabled rows are drawn dim and skipped by focus moves.
int NextRow(bool enabled)
{
	const int row = rowCursor++;
	if (row >= 0 && row < static_cast<int>(rowDisabled.size())) rowDisabled[row] = !enabled;
	return row;
}

// Highlight for the widget just drawn when the pad/keyboard focus is on its row.
void DrawRowMark(bool selected, float scale)
{
	if (!selected) return;
	const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
	DrawFocusBand(ImGui::GetWindowDrawList(), ImVec2(a.x - 2.0f * scale, a.y - 2.0f * scale),
		ImVec2(b.x + 2.0f * scale, b.y + 2.0f * scale), scale, confirmHeld);
}

bool BackLink(const ImVec2& position, float scale, int row)
{
	ImGui::SetCursorScreenPos(position);
	const bool back = ImGui::InvisibleButton("<  VOLVER", ImVec2(170.0f * scale, 34.0f * scale));
	const bool selected = RowSelected(row);
	const bool active = ImGui::IsItemHovered() || selected;
	ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), 17.0f * scale, ImVec2(position.x + (selected ? 6.0f * scale : 0.0f), position.y + 4.0f * scale),
		active ? kGold : kMuted, "<  VOLVER");
	if (selected) DrawRowMark(true, scale);
	return back || (selected && ev.confirm);
}

// Settings rows: each interactive widget takes the next row index. Left/Right adjust the focused value (with the
// model's controlled repeat), Cross toggles/activates. The mouse keeps working through the ImGui widgets.
bool NavSliderFloat(const char* label, float* value, float low, float high, const char* format, float scale, bool enabled = true)
{
	const int row = NextRow(enabled);
	ImGui::SetNextItemWidth(200.0f * scale);
	if (!enabled) ImGui::BeginDisabled();
	bool changed = ImGui::SliderFloat(label, value, low, high, format);
	if (!enabled) ImGui::EndDisabled();
	if (enabled && RowSelected(row)) {
		const int direction = (ev.right ? 1 : 0) - (ev.left ? 1 : 0);
		if (direction != 0) { *value = std::clamp(*value + direction * (high - low) / 40.0f, low, high); changed = true; }
	}
	DrawRowMark(enabled && RowSelected(row), scale);
	return changed;
}

bool NavSliderInt(const char* label, int* value, int low, int high, const char* format, float scale, bool enabled = true)
{
	const int row = NextRow(enabled);
	ImGui::SetNextItemWidth(200.0f * scale);
	if (!enabled) ImGui::BeginDisabled();
	bool changed = ImGui::SliderInt(label, value, low, high, format);
	if (!enabled) ImGui::EndDisabled();
	if (enabled && RowSelected(row)) {
		const int step = std::max(1, (high - low) / 40);
		const int direction = (ev.right ? 1 : 0) - (ev.left ? 1 : 0);
		if (direction != 0) { *value = std::clamp(*value + direction * step, low, high); changed = true; }
	}
	DrawRowMark(enabled && RowSelected(row), scale);
	return changed;
}

bool NavCheckbox(const char* label, bool* value, float scale, bool enabled = true)
{
	const int row = NextRow(enabled);
	if (!enabled) ImGui::BeginDisabled();
	bool changed = ImGui::Checkbox(label, value);
	if (!enabled) ImGui::EndDisabled();
	if (enabled && RowSelected(row) && ev.confirm) { *value = !*value; changed = true; }
	DrawRowMark(enabled && RowSelected(row), scale);
	return changed;
}

bool NavCombo(const char* label, int* value, const char* const* items, int count, float scale, bool enabled = true)
{
	const int row = NextRow(enabled);
	ImGui::SetNextItemWidth(200.0f * scale);
	if (!enabled) ImGui::BeginDisabled();
	bool changed = ImGui::Combo(label, value, items, count);
	if (!enabled) ImGui::EndDisabled();
	if (enabled && RowSelected(row)) {
		const int direction = (ev.right ? 1 : 0) - (ev.left ? 1 : 0);
		const int next = direction != 0 ? std::clamp(*value + direction, 0, count - 1)
			: (ev.confirm ? (*value + 1) % count : *value);
		if (next != *value) { *value = next; changed = true; }
	}
	DrawRowMark(enabled && RowSelected(row), scale);
	return changed;
}

bool NavButton(const char* label, float scale, bool enabled = true)
{
	const int row = NextRow(enabled);
	if (!enabled) ImGui::BeginDisabled();
	bool pressed = ImGui::Button(label);
	if (!enabled) ImGui::EndDisabled();
	if (enabled && RowSelected(row) && ev.confirm) pressed = true;
	DrawRowMark(enabled && RowSelected(row), scale);
	return pressed;
}

float OptionsPanelHeight(Page activePage)
{
	// Give long settings pages room for their final control and keep VOLVER below it.
	if (activePage == Page::Audio) return 480.0f;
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
		// Online sessions start only from the host's explicit lobby action.
		if (!multiplayer.session.IsOnline()) {
			menu.state = GAME_STATE_PLAYING;
			menu.resetMouseLook();
			ResetNavigation(Page::Main);
		}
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
	if (multiplayer.session.IsOnline() && multiplayer.session.HasSessionPhase() &&
		multiplayer.session.CurrentSessionPhase() == netgame::SessionPhase::Waiting) {
		draw->AddText(ImGui::GetFont(), 13.0f * scale, ImVec2(origin.x, startY + 249.0f * scale), kMuted,
			"La partida online comienza desde la sala de espera.");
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
	// Settings pages are wider so a slider and its label both fit.
	BeginPanel("##cinematic-options", position, ImVec2((activePage == Page::Options ? 400.0f : 450.0f) * scale, panelHeight * scale), scale);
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
		auto& settings = menu.retroSettings;
		const std::array<std::pair<const char*, float*>, 5> channels{{
			{"Musica del menu", &settings.audioMenuMusic}, {"Musica de partida", &settings.audioGameMusic},
			{"Voces de Hirity", &settings.audioVoices}, {"Servidores", &settings.audioServers},
			{"Pasos", &settings.audioFootsteps} }};
		float row = y + 78.0f * scale;
		for (const auto& [label, level] : channels) {
			float percent = *level * 100.0f;
			ImGui::SetCursorScreenPos(ImVec2(x, row));
			if (NavSliderFloat(label, &percent, 0.0f, 100.0f, "%.0f%%", scale)) { *level = percent / 100.0f; settings.modified = true; }
			row += 40.0f * scale;
		}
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
			ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 375.0f * scale);  // window-local, not screen
			ImGui::TextWrapped("%s", menu.controllerStatus && menu.controllerStatus[0] ? menu.controllerStatus : "Sin informacion HID");
			ImGui::PopTextWrapPos();
			ImGui::PopStyleColor();
			const bool voiceToPad = menu.gamepadSettings->voiceMode != 0; // otherwise the voice never reaches the pad
			float row = y + 172.0f * scale;
			const float step = 30.0f * scale;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Zona muerta movimiento", &menu.gamepadSettings->moveDeadzone, 0.0f, 0.8f, "%.2f", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Zona muerta camara", &menu.gamepadSettings->lookDeadzone, 0.0f, 0.8f, "%.2f", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Sensibilidad camara DS4", &menu.gamepadSettings->cameraSensitivity, 0.1f, 4.0f, "%.2fx", scale); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderInt("Volumen fisico DS4", &menu.gamepadSettings->speakerVolumePercent, 0, 100, "%d%%", scale, voiceToPad); row += step;
			ImGui::SetCursorScreenPos(ImVec2(x, row)); NavSliderFloat("Ganancia voz DS4", &menu.gamepadSettings->voiceGain, 0.0f, 3.0f, "%.2fx", scale, voiceToPad); row += step;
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
		ImGui::SetCursorScreenPos(ImVec2(x, y + 110.0f * scale)); NavCheckbox("Aviso al agarrar objetos", &settings.pickupNotice, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 148.0f * scale)); NavCheckbox("Sustos intensos", &settings.intenseScares, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 194.0f * scale)); NavCheckbox("Escala automatica", &settings.automaticUiScale, scale);
		if (!settings.automaticUiScale) {
			ImGui::SetCursorScreenPos(ImVec2(x, y + 228.0f * scale));
			NavSliderFloat("Escala de interfaz", &settings.manualUiScale, 0.75f, 1.75f, "%.2fx", scale);
		}
		static const char* assistLevels[] = { "Orientacion: desactivada", "Orientacion: solo marcadores", "Orientacion: flechas en paredes" };
		ImGui::SetCursorScreenPos(ImVec2(x, y + 270.0f * scale));
		NavCombo("Ayuda de orientacion", &settings.navAssist, assistLevels, 3, scale);
		ImGui::SetCursorScreenPos(ImVec2(x, y + 312.0f * scale));
		if (NavButton("Restaurar configuracion", scale)) { settings.automaticUiScale = true; settings.manualUiScale = 1.0f; settings.navAssist = 2; }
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
	ImGui::TextWrapped("Un projecte colaboratiu de videojoc 3D sobre el motor gràfic de VGI. Fet per Enric Martí Gòdia.");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 238.0f * scale));
	ImGui::TextUnformatted("C++20  /  OpenGL  /  Dear ImGui");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 270.0f * scale));
	ImGui::TextUnformatted("Universitat Autonoma de Barcelona  /  2026");
	ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f * scale, p.y + 296.0f * scale));
	ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
	ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 330.0f * scale);  // window-local, not screen
	ImGui::TextWrapped("Fet per François Liraud Mathieu, Carlos Morales, Jia Fu Yang, Marc Sala, Martí Pagès (Hiro!), Albert Sánchez. Música feta per: Victinitotodilepro");
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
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
	const char* eyebrow = "SECTOR DE RED";
	const char* title = "MULTIJUGADOR";
	const ImVec2 eyebrowSize = ImGui::GetFont()->CalcTextSizeA(14.0f * scale, FLT_MAX, 0.0f, eyebrow);
	const ImVec2 titleSize = ImGui::GetFont()->CalcTextSizeA(42.0f * scale, FLT_MAX, 0.0f, title);
	draw->AddText(ImVec2(x - eyebrowSize.x * 0.5f, position.y), kGold, eyebrow);
	draw->AddText(ImGui::GetFont(), 42.0f * scale, ImVec2(x - titleSize.x * 0.5f, position.y + 25.0f * scale), kPaper, title);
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
	transitionTime = std::min(0.24f, transitionTime + dt);
	const bool settingsPage = page == Page::Audio || page == Page::Graphics || page == Page::Controls ||
		page == Page::Accessibility;
	const int navCount = page == Page::Main ? 5 : page == Page::Pause ? 3 : page == Page::Options ? 5 :
		page == Page::Credits ? 1 : page == Page::Confirm ? 2 : settingsPage ? rowsLastFrame : 0;

	// One input path for pad and keyboard: held state -> events with controlled repeat (ui::nav::Input). The pad is
	// read from the selected controller directly, so this does not depend on ImGui's gamepad plumbing.
	const app::input::UiPadState& pad = app::input::CurrentUiPadState();
	navStick.Update(pad.connected ? pad.stickX : 0.0f, pad.connected ? pad.stickY : 0.0f);
	ui::nav::Held held;
	held.up = ImGui::IsKeyDown(ImGuiKey_UpArrow) || (pad.connected && (pad.dpadUp || navStick.up));
	held.down = ImGui::IsKeyDown(ImGuiKey_DownArrow) || (pad.connected && (pad.dpadDown || navStick.down));
	held.left = ImGui::IsKeyDown(ImGuiKey_LeftArrow) || (pad.connected && (pad.dpadLeft || navStick.left));
	held.right = ImGui::IsKeyDown(ImGuiKey_RightArrow) || (pad.connected && (pad.dpadRight || navStick.right));
	held.confirm = ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_KeypadEnter) ||
		ImGui::IsKeyDown(ImGuiKey_Space) || (pad.connected && pad.confirm);
	held.back = pad.connected && pad.back;  // Escape is handled by HandleCinematicMenuEscape
	if (swallowPending) { navInput.Swallow(held); swallowPending = false; }
	ev = navInput.Update(held, dt);
	confirmHeld = held.confirm;
	const bool padActivity = pad.connected && (pad.dpadUp || pad.dpadDown || pad.dpadLeft || pad.dpadRight ||
		navStick.up || navStick.down || navStick.left || navStick.right || pad.confirm || pad.back);
	const bool keyActivity = ev.any() && !padActivity;
	const bool scripted = app::input::script::Active();  // automated runs ignore the real cursor
	navMode.Frame(dt, scripted ? 0.0f : io.MouseDelta.x, scripted ? 0.0f : io.MouseDelta.y, !scripted && ImGui::IsMouseClicked(ImGuiMouseButton_Left),
		padActivity ? ui::nav::Mode::Pad : ui::nav::Mode::Keyboard, ev.any() || padActivity);
	if (navCount > 0)
	{
		ui::nav::Focus focus;
		focus.Resize(navCount);
		for (int i = 0; i < navCount && i < static_cast<int>(rowDisabledLast.size()); ++i) focus.SetDisabled(i, rowDisabledLast[i]);
		focus.Set(keyboardSelection);
		if (ev.down) focus.Move(+1);
		if (ev.up) focus.Move(-1);
		keyboardSelection = focus.index();
	}
	(void)keyActivity;
	// Circle goes back one level (or resumes from the pause root); it never reaches the character.
	if (ev.back)
	{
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
	rowDisabled.fill(false);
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
		DrawMultiplayerPage(ImVec2(origin.x + size.x * 0.5f, origin.y + 30.0f * uiScale), uiScale, multiplayer);

	if (settingsPage) rowsLastFrame = rowCursor;
	rowDisabledLast = rowDisabled;
	if (page == Page::Pause || page == Page::Controls)
	{
		// Reference picture of the pad on the right; it stays visible with or without a connected controller.
		const float margin = std::max(24.0f * uiScale, size.x * 0.03f);
		const float leftEdge = left + (page == Page::Pause ? 580.0f : 480.0f) * uiScale;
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
