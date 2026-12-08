#include "src/vr/VrMenuModel.h"

#include <iostream>
#include <string>
#include <vector>

namespace
{
	int failures = 0;
	void check(bool condition, const std::string& message)
	{
		if (condition) return;
		std::cerr << "FAIL: " << message << '\n';
		++failures;
	}

	struct Probe
	{
		int resumed = 0, quit = 0;
		std::vector<std::string> activated;
		std::vector<std::pair<std::string, int>> adjusted;
		bool disconnectEnabled = false;
		vr::menu::Bindings Make()
		{
			vr::menu::Bindings b;
			b.resume = [this] { ++resumed; };
			b.quit = [this] { ++quit; };
			b.activate = [this](const std::string& id) { activated.push_back(id); };
			b.adjust = [this](const std::string& id, int step) { adjusted.emplace_back(id, step); };
			b.enabled = [this](const std::string& id) { return id != "net.disconnect" || disconnectEnabled; };
			b.addressValid = [](const std::string& a) { return a.find(':') != std::string::npos && a.size() >= 9; };
			return b;
		}
	};

	int IndexOf(const vr::menu::Model& menu, const std::string& id)
	{
		const auto rows = menu.Rows();
		for (std::size_t i = 0; i < rows.size(); ++i) if (rows[i].id == id) return static_cast<int>(i);
		return -1;
	}
	void Press(vr::menu::Model& menu, const std::string& id) { menu.Activate(IndexOf(menu, id)); }
}

int main()
{
	using namespace vr::menu;
	Probe probe;
	Model menu(probe.Make());
	check(!menu.IsOpen(), "closed by default");
	menu.Open();
	check(menu.IsOpen() && menu.CurrentPage() == Page::Main, "opens on the main pause page");
	check(menu.Rows()[static_cast<std::size_t>(menu.Selected())].id == "resume", "Continuar is selected first");

	// Navigation tree and Back.
	Press(menu, "settings"); check(menu.CurrentPage() == Page::Settings, "Ajustes opens the settings page");
	Press(menu, "settings.vr"); check(menu.CurrentPage() == Page::VrSettings, "Realidad virtual page");
	menu.Back(); check(menu.CurrentPage() == Page::Settings, "Back returns to Ajustes");
	Press(menu, "settings.audio"); check(menu.CurrentPage() == Page::AudioSettings, "Audio page");
	Press(menu, "back"); check(menu.CurrentPage() == Page::Settings, "the Atras row goes back");
	menu.Back(); check(menu.CurrentPage() == Page::Main && menu.IsOpen(), "Back to the main page keeps the menu open");
	Press(menu, "controls"); check(menu.CurrentPage() == Page::Controls, "Controles page");
	menu.Back();
	check(probe.resumed == 0, "navigating does not resume");
	menu.Back();
	check(!menu.IsOpen() && probe.resumed == 1, "Back from the main page closes the menu and resumes");

	// Resume button.
	menu.Open(); Press(menu, "resume");
	check(!menu.IsOpen() && probe.resumed == 2, "Continuar closes and resumes");

	// Choice rows adjust through the bindings, never activate; info rows are inert and skipped.
	menu.Open(); Press(menu, "settings"); Press(menu, "settings.vr");
	menu.Activate(IndexOf(menu, "vr.profile"));
	check(probe.adjusted.empty() && probe.activated.empty(), "activating a Choice row does nothing by itself");
	menu.Adjust(IndexOf(menu, "vr.walkspeed"), 1); menu.Adjust(IndexOf(menu, "vr.walkspeed"), -5);
	check(probe.adjusted.size() == 2 && probe.adjusted[0] == std::make_pair(std::string("vr.walkspeed"), 1) && probe.adjusted[1].second == -1, "Adjust forwards id and clamped step");
	Press(menu, "vr.recenter");
	check(probe.activated.size() == 1 && probe.activated[0] == "vr.recenter", "Recentrar runs the real action");
	menu.Back(); menu.Back(); Press(menu, "multiplayer");
	check(menu.CurrentPage() == Page::Multiplayer, "Multijugador page");
	// Disabled and info rows are skipped by the joystick; disconnect is disabled while offline.
	menu.Move(0, 1);
	for (int i = 0; i < 12; ++i) {
		const auto rows = menu.Rows();
		const Row& selected = rows[static_cast<std::size_t>(menu.Selected())];
		check(selected.kind != RowKind::Info && selected.enabled, "joystick never lands on an info row or a disabled row");
		menu.Move(0, 1);
	}
	menu.Activate(IndexOf(menu, "net.disconnect"));
	check(probe.activated.size() == 1, "a disabled row cannot be activated");
	probe.disconnectEnabled = true;
	Press(menu, "net.disconnect");
	check(probe.activated.back() == "net.disconnect", "enabled rows run");
	Press(menu, "net.host");
	check(probe.activated.back() == "net.host", "hosting runs the real action");

	// IP keypad: digits, dot, colon, delete, validation, join.
	Press(menu, "net.connect"); check(menu.CurrentPage() == Page::Connect, "Conectar opens the keypad");
	menu.SetAddress("");
	check(!menu.Rows()[static_cast<std::size_t>(IndexOf(menu, "net.join"))].enabled, "Conectar is disabled with an empty address");
	for (const char* key : {"1", "9", "2", ".", "1", "6", "8", ".", "0", ".", "5", ":", "7", "7", "7", "7"}) Press(menu, std::string("key.") + key);
	check(menu.Address() == "192.168.0.5:7777", "keypad builds the address");
	Press(menu, "key.del"); check(menu.Address() == "192.168.0.5:777", "Borrar removes one character");
	for (int i = 0; i < 40; ++i) Press(menu, "key.1");
	check(menu.Address().size() <= 21, "the address length is limited");
	menu.SetAddress("192.168.0.5:7777");
	check(menu.Rows()[static_cast<std::size_t>(IndexOf(menu, "net.join"))].enabled, "Conectar is enabled for a valid address");
	// Grid navigation on the 3-column keypad.
	menu.Select(IndexOf(menu, "key.1")); menu.Move(1, 0); check(menu.Rows()[static_cast<std::size_t>(menu.Selected())].id == "key.2", "grid: right");
	menu.Move(0, 1); check(menu.Rows()[static_cast<std::size_t>(menu.Selected())].id == "key.5", "grid: down");
	menu.Move(-1, 0); menu.Move(-1, 0); check(menu.Rows()[static_cast<std::size_t>(menu.Selected())].id == "key.6", "grid: left wraps within the row");
	probe.activated.clear();
	Press(menu, "net.join");
	check(probe.activated.size() == 1 && probe.activated[0] == "net.join" && menu.CurrentPage() == Page::Multiplayer, "joining runs the action and returns to the multiplayer page");

	// Quit needs confirmation and defaults to the safe answer.
	menu.Back(); check(menu.CurrentPage() == Page::Main, "back to main");
	Press(menu, "quit");
	check(menu.CurrentPage() == Page::ConfirmQuit && probe.quit == 0, "Salir asks for confirmation");
	check(menu.Rows()[static_cast<std::size_t>(menu.Selected())].id == "quit.no", "the confirmation defaults to No");
	Press(menu, "quit.no"); check(menu.CurrentPage() == Page::Main && probe.quit == 0, "No keeps playing");
	Press(menu, "quit"); Press(menu, "quit.yes"); check(probe.quit == 1, "Si exits");

	// Watch preferences and accessible HUD alternative use real choice callbacks.
	{
		Probe p;
		Model m(p.Make());
		m.Open(); Press(m, "settings"); Press(m, "settings.watch");
		check(m.CurrentPage() == Page::WatchSettings, "Watch settings are accessible");
		for (const char* id : {"watch.mode", "watch.sound", "watch.haptic"}) {
			m.Adjust(IndexOf(m, id), 1);
			check(!p.adjusted.empty() && p.adjusted.back().first == id, "Watch preference forwards the correct id");
		}
		check(p.adjusted.size() == 3, "All three watch preferences are adjustable");
		Press(m, "back"); check(m.CurrentPage() == Page::Settings, "Watch settings return to Ajustes");
	}

	// No dead buttons: every Button row on every page has an observable effect.
	for (Page page : {Page::Main, Page::Settings, Page::VrSettings, Page::GraphicsSettings, Page::AudioSettings, Page::AccessibilitySettings, Page::WatchSettings, Page::Multiplayer, Page::Controls, Page::ConfirmQuit}) {
		for (const Row& row : PageRows(page)) {
			if (row.kind != RowKind::Button) continue;
			Probe p;
			p.disconnectEnabled = true;
			Model m(p.Make());
			m.Open();
			// Walk to the page through real navigation.
			const std::vector<std::string> path = page == Page::Main ? std::vector<std::string>{}
				: page == Page::Settings ? std::vector<std::string>{"settings"}
				: page == Page::VrSettings ? std::vector<std::string>{"settings", "settings.vr"}
				: page == Page::GraphicsSettings ? std::vector<std::string>{"settings", "settings.graphics"}
				: page == Page::AudioSettings ? std::vector<std::string>{"settings", "settings.audio"}
				: page == Page::WatchSettings ? std::vector<std::string>{"settings", "settings.watch"}
				: page == Page::AccessibilitySettings ? std::vector<std::string>{"settings", "settings.access"}
				: page == Page::Multiplayer ? std::vector<std::string>{"multiplayer"}
				: page == Page::Controls ? std::vector<std::string>{"controls"} : std::vector<std::string>{"quit"};
			for (const std::string& step : path) Press(m, step);
			check(m.CurrentPage() == page, std::string("reached page ") + PageTitle(page));
			const Page before = m.CurrentPage();
			Press(m, row.id);
			const bool effect = m.CurrentPage() != before || !m.IsOpen() || p.resumed || p.quit || !p.activated.empty();
			check(effect, "button '" + row.id + "' on page " + PageTitle(page) + " is wired");
		}
	}

	if (failures == 0) std::cout << "VrMenuTests: PASS\n";
	return failures;
}
