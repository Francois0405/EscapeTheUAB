#include "src/vr/VrMenuModel.h"
#include "src/ui/DesktopEscape.h"
#include "src/vr/QuestAudioPreferences.h"
#include "src/vr/VrTextLayout.h"
#include "src/vr/VrMenuLayout.h"
#include "src/vr/VrMenuSpace.h"
#include "src/vr/VrTitleCorridor.h"
#include <limits>
#include "src/gameplay/run/RunClock.h"
#include "src/vr/VrMenuTheme.h"
#include "src/vr/QuestComfort.h"
#include "src/vr/QuestClueLighting.h"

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
		int resumed = 0, quit = 0, started = 0, returned = 0;
		std::vector<std::string> activated;
		std::vector<std::pair<std::string, int>> adjusted;
		bool disconnectEnabled = false;
		vr::menu::Bindings Make()
		{
			vr::menu::Bindings b;
			b.start = [this] { ++started; };
			b.returnTitle = [this] { ++returned; };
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
	{
		using runtimeui::EscapeAction;
		using runtimeui::EvaluateDesktopEscape;
		check(EvaluateDesktopEscape(GAME_STATE_PLAYING, false, false) == EscapeAction::Pause, "desktop ESC pauses gameplay independent of camera");
		check(EvaluateDesktopEscape(GAME_STATE_PAUSED, false, false) == EscapeAction::Resume, "desktop ESC resumes from pause root");
		check(EvaluateDesktopEscape(GAME_STATE_PAUSED, false, true) == EscapeAction::Consumed, "ESC in submenu navigates back instead of resuming");
		check(EvaluateDesktopEscape(GAME_STATE_PLAYING, true, false) == EscapeAction::Unhandled, "editor owns ESC");
		check(EvaluateDesktopEscape(GAME_STATE_MAIN_MENU, false, false) == EscapeAction::Consumed, "ESC at title root does not exit");
		check(EvaluateDesktopEscape(GAME_STATE_RESULT, false, false) == EscapeAction::Consumed, "ESC does not leave result screen");
	}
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
	Press(menu, "settings"); Press(menu, "controls"); check(menu.CurrentPage() == Page::Controls, "Controles page");
	menu.Back();
	check(probe.resumed == 0, "navigating does not resume");
	menu.Back(); menu.Back();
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
	menu.Back(); Press(menu, "settings.network");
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
	menu.Back(); check(menu.CurrentPage() == Page::Settings, "back to pause settings");
	menu.Back(); Press(menu, "title"); check(menu.CurrentPage() == Page::Title && probe.returned == 1, "pause returns to title");
	Press(menu, "quit");
	check(menu.CurrentPage() == Page::ConfirmQuit && probe.quit == 0, "Salir asks for confirmation");
	check(menu.Rows()[static_cast<std::size_t>(menu.Selected())].id == "quit.no", "the confirmation defaults to No");
	Press(menu, "quit.no"); check(menu.CurrentPage() == Page::Title && probe.quit == 0, "No stays at title");
	Press(menu, "quit"); Press(menu, "quit.yes"); check(probe.quit == 1, "Si exits");

	// Watch preferences: sound and vibration only. The former HUD alternative must not come back.
	{
		Probe p;
		Model m(p.Make());
		m.Open(); Press(m, "settings"); Press(m, "settings.watch");
		check(m.CurrentPage() == Page::WatchSettings, "Watch settings are accessible");
		for (const char* id : {"watch.sound", "watch.haptic"}) {
			m.Adjust(IndexOf(m, id), 1);
			check(!p.adjusted.empty() && p.adjusted.back().first == id, "Watch preference forwards the correct id");
		}
		check(p.adjusted.size() == 2, "Both watch preferences are adjustable");
		check(IndexOf(m, "watch.mode") < 0 && IndexOf(m, "watch.missions") < 0, "no HUD mode for the watch or missions");
		Press(m, "back"); check(m.CurrentPage() == Page::Settings, "Watch settings return to Ajustes");
	}

	// Atmosphere and audio adjustments use the same menu model and callbacks.
	{
		Probe p;
		Model m(p.Make());
		m.Open(); Press(m, "settings"); Press(m, "settings.graphics");
		for (const char* id : {"gfx.exposure", "gfx.dust", "gfx.headlamp"}) {
			m.Adjust(IndexOf(m, id), -1);
			check(!p.adjusted.empty() && p.adjusted.back() == std::make_pair(std::string(id), -1), "Graphics preference is reachable and adjustable");
		}
		m.Back(); Press(m, "settings.audio");
		for (const char* id : {"audio.master", "audio.voices", "audio.effects", "audio.ambience", "audio.music"}) {
			m.Adjust(IndexOf(m, id), 1);
			check(!p.adjusted.empty() && p.adjusted.back() == std::make_pair(std::string(id), 1), "Audio channel forwards adjustment");
		}
		check(p.adjusted.size() == 8, "All new preferences are wired");
		m.Back(); check(m.CurrentPage() == Page::Settings, "Audio returns to Ajustes");
	}
	{
		using namespace vr::audio_prefs;
		const Mix defaults;
		check(!defaults.effects && !defaults.ambience && !defaults.music, "Absent overrides inherit editor mix");
		check(ParseGain("0.0") == 0.0f && ParseGain("0.5") == 0.5f, "Explicit zero and valid gains retained");
		check(ParseGain("-5") == 0.0f && ParseGain("3") == 1.0f, "Out-of-range gains clamped");
		for (const char* bad : {"", "nan", "inf", "0.5x", "bad"})
			check(!ParseGain(bad), "Malformed/nonfinite gain ignored");
		check(StepGain(0.0f, -1) == 0.0f && StepGain(1.0f, 1) == 1.0f && StepGain(0.5f, 1) == 0.6f,
			"Volume steps are bounded");
	}

	// No dead buttons: every Button row on every page has an observable effect.
	for (Page page : {Page::Title, Page::Credits, Page::Main, Page::Settings, Page::VrSettings, Page::GraphicsSettings, Page::AudioSettings, Page::AccessibilitySettings, Page::WatchSettings, Page::Multiplayer, Page::Controls, Page::ConfirmQuit}) {
		for (const Row& row : PageRows(page)) {
			if (row.kind != RowKind::Button) continue;
			Probe p;
			p.disconnectEnabled = true;
			Model m(p.Make());
			if (page == Page::Title || page == Page::Credits || page == Page::ConfirmQuit) m.OpenTitle(); else m.Open();
			// Walk to the page through real navigation.
			const std::vector<std::string> path = page == Page::Main || page == Page::Title ? std::vector<std::string>{}
				: page == Page::Credits ? std::vector<std::string>{"credits"}
				: page == Page::Settings ? std::vector<std::string>{"settings"}
				: page == Page::VrSettings ? std::vector<std::string>{"settings", "settings.vr"}
				: page == Page::GraphicsSettings ? std::vector<std::string>{"settings", "settings.graphics"}
				: page == Page::AudioSettings ? std::vector<std::string>{"settings", "settings.audio"}
				: page == Page::WatchSettings ? std::vector<std::string>{"settings", "settings.watch"}
				: page == Page::AccessibilitySettings ? std::vector<std::string>{"settings", "settings.access"}
				: page == Page::Multiplayer ? std::vector<std::string>{"settings","settings.network"}
				: page == Page::Controls ? std::vector<std::string>{"settings","controls"} : std::vector<std::string>{"quit"};
			for (const std::string& step : path) Press(m, step);
			check(m.CurrentPage() == page, std::string("reached page ") + PageTitle(page));
			const Page before = m.CurrentPage();
			Press(m, row.id);
			const bool effect = m.CurrentPage() != before || !m.IsOpen() || p.resumed || p.quit || p.started || p.returned || !p.activated.empty();
			check(effect, "button '" + row.id + "' on page " + PageTitle(page) + " is wired");
		}
	}

	// Exact glyph sequence for odd/even ASCII, UTF-8 accents, bounded malformed input.
	const auto glyphs = [](std::string_view text) {
		std::vector<std::uint32_t> result;
		vr::text::ForEachCodepoint(text, [&](std::uint32_t cp) { result.push_back(cp); });
		return result;
	};
	check(glyphs("") == std::vector<std::uint32_t>{}, "empty text");
	check(glyphs("A") == std::vector<std::uint32_t>{'A'}, "one-character label consumed once");
	check(glyphs("ABC") == std::vector<std::uint32_t>{'A', 'B', 'C'}, "odd length label");
	check(glyphs("ABCD") == std::vector<std::uint32_t>{'A', 'B', 'C', 'D'}, "even length label");
	check(glyphs("\xC3\xA1\xC3\xA9\xC3\xAD\xC3\xB3\xC3\xBA\xC3\xB1") ==
		std::vector<std::uint32_t>{0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xF1}, "Spanish glyphs survive UTF-8");
	check(glyphs(std::string_view("\xC3", 1)) == std::vector<std::uint32_t>{'?'}, "truncated sequence stays in bounds");
	check(glyphs("\xE2" "A") == std::vector<std::uint32_t>{'?', 'A'}, "malformed sequence preserves next ASCII");
	check(glyphs("\xF0\x9F\x98\x80") == std::vector<std::uint32_t>{'?'}, "unsupported supplementary glyph has fallback");
	check(vr::text::Measure("ABC", [](std::uint32_t cp) { return cp == 'B' ? 8.0f : 5.0f; }) == 18.0f,
		"measurement includes every glyph advance");
	using namespace vr::menu::layout;
	for (const Page page : {Page::Title, Page::Credits, Page::Main, Page::Settings, Page::VrSettings, Page::GraphicsSettings, Page::AudioSettings,
		Page::AccessibilitySettings, Page::WatchSettings, Page::Multiplayer, Page::Connect, Page::Controls, Page::ConfirmQuit}) {
		const auto rows = PageRows(page);
		const auto panels = MakePage(rows.size(), page == Page::Connect, page == Page::Main, page == Page::Title);
		check(panels.size() == rows.size(), "one rectangle per menu row");
		for (std::size_t i = 0; i < panels.size(); ++i) {
			const auto& p = panels[i];
			check(p.rect.x0 > -Width / 2 && p.rect.x1 < Width / 2 && p.rect.y0 >= -185 && p.rect.y1 < FooterTop,
				"row stays within panel below header and above footer");
			for (std::size_t j = 0; j < i; ++j) {
				const auto& q = panels[j].rect;
				check(p.rect.x0 >= q.x1 || p.rect.x1 <= q.x0 || p.rect.y0 >= q.y1 || p.rect.y1 <= q.y0, "rows do not overlap");
			}
			if (rows[i].kind == RowKind::Choice)
				check(p.left.x0 > p.rect.x0 && p.left.x1 < p.right.x0 && p.right.x1 < p.rect.x1, "label and value have distinct arrow bounds");
		}
	}
	{
		for (Page page : {Page::Title, Page::Main}) {
			const auto rows=PageRows(page);
			const auto panel=MakePage(rows.size(),false,page==Page::Main,page==Page::Title);
			const std::size_t actions=page==Page::Title?5:4;
			for (std::size_t i=0;i<rows.size();++i) {
				const auto r=panel[i].rect;
				check(HitRow(panel,0,(r.y0+r.y1)*.5f)==static_cast<int>(i),"row ray matches rendered index");
				if (i<actions) {
					check(rows[i].kind==RowKind::Button && Model::Selectable(rows[i]),"actions preserve navigation order");
					check(r.x0==-285 && r.x1==285 && r.y1<=206,"VR text list is centered");
					if (i>0) check(r.y0-panel[i-1].rect.y1>=12,"actions have visible breathing room");
				} else check(r.y0>=226 && !Model::Selectable(rows[i]),"footer status never steals input");
			}
			check(HitRow(panel,350,10)==-1,"empty area is not clickable");
		}
		Probe p; Model m(p.Make());
		game::run::Clock clock;
		m.OpenTitle();
		m.Back();
		check(m.IsOpen() && m.CurrentPage()==Page::Title && p.started==0 && p.resumed==0,"Back on title never bypasses JUGAR");
		clock.Advance(10,true);
		check(clock.Elapsed()==0 && !clock.Running(),"unstarted clock does not advance");
		Press(m,"settings"); m.Back();
		check(m.CurrentPage()==Page::Title,"title options return to title");
		Press(m,"multiplayer"); m.Back();
		check(m.CurrentPage()==Page::Title,"title LAN returns to title");
		Press(m,"credits"); m.Back();
		check(m.CurrentPage()==Page::Title,"credits return to title");
		Press(m,"play");
		check(!m.IsOpen() && p.started==1 && p.resumed==0,"JUGAR alone triggers start");
		m.Open(); Press(m,"title");
		check(m.IsOpen() && m.CurrentPage()==Page::Title && p.returned==1,"pause returns to title without resume");
	}
	{
		namespace sp=vr::space;
		namespace ms=vr::menu::space;
		const sp::RigPose raw{{.3f,.14f,-.2f},glm::angleAxis(.6f,glm::vec3(0,1,0))};
		sp::VirtualOriginTransform rig;
		const glm::vec3 eye(2,1.7,-8), heading=glm::normalize(glm::vec3(-6,0,-17));
		check(ms::EstablishTitle(rig,raw,eye,heading),"title rig initializes with tracked head");
		const auto first=sp::ApplyVirtualOrigin(raw,rig,glm::vec3(0));
		check(glm::length(first.position-eye)<1e-4f && glm::length(sp::HorizontalHeadForward(first.orientation)-heading)<1e-4f,
			"title head reaches requested standing position with horizontal heading");
		for (const auto& head:{first,sp::RigPose{{-3,1.5,2},glm::quat(1,0,0,0)}}) {
			const auto panel=ms::Place(head);
			const auto position=glm::vec3(panel[3]);
			const auto turned=glm::angleAxis(glm::pi<float>(),glm::vec3(0,1,0))*head.orientation;
			check(glm::dot(sp::HorizontalHeadForward(turned),glm::normalize(position-head.position))<-.9f,
				"180-degree turn looks away from the unchanged spatial menu");
			check(ms::FrontSide(panel,head.position) && !ms::FrontSide(panel,position+glm::vec3(panel[2])*-1.f),
				"menu is front-sided, never mirrored behind the player");
		}
		const auto panel=ms::Place(first);
		const glm::vec3 rebase(.2f,.15f,-.1f);
		sp::RebaseVirtualOrigin(rig,rebase);
		const auto after=sp::ApplyVirtualOrigin({raw.position-rebase,raw.orientation},rig,glm::vec3(0));
		check(glm::length(first.position-after.position)<1e-4f &&
			glm::length(glm::vec3(panel[3])-glm::vec3(ms::Place(after)[3]))<1e-4f,
			"reference-space recenter preserves title world anchor");
	}
	{
		namespace c=vr::menu::corridor;
		check(c::BoundaryFade(c::Eye)==0, "standing title origin remains unobscured");
		check(c::BoundaryFade(glm::vec3(8,-12,-.5f))==1, "old desktop camera cannot reveal wall interiors");
		check(c::BoundaryFade(glm::vec3(std::numeric_limits<float>::quiet_NaN(),0,0))==1, "invalid tracking fails safely");
		for (int axis=0;axis<3;++axis) for (int sign:{-1,1}) {
			auto p=c::Eye;
			const float boundary=sign<0?c::Min[axis]:c::Max[axis];
			float last=0;
			for (int i=0;i<=10;++i) {
				p[axis]=boundary-sign*c::FadeWidth*(1-i/10.f);
				const float f=c::BoundaryFade(p);
				check(f>=last-1e-5f && f>=0 && f<=1, "fade increases smoothly toward each boundary");
				last=f;
			}
			check(last>.999f, "each boundary is opaque");
			p[axis]=boundary+sign;
			check(c::BoundaryFade(p)==1, "outside corridor remains hidden");
		}
		check(c::BoundaryFade(c::Eye+c::Heading*c::MenuDistance)==0, "menu is within clear corridor");
	}

	{
		namespace t=vr::menu::theme;
		for (auto icon:{t::Icon::Play,t::Icon::Settings,t::Icon::Network,t::Icon::Controls,t::Icon::Exit,t::Icon::Back,
			t::Icon::Headset,t::Icon::Display,t::Icon::Audio,t::Icon::Access,t::Icon::Watch,t::Icon::Arrow}) {
			const auto glyph=t::GlyphFor(icon);
			check(glyph.count>0 && glyph.count<=glyph.lines.size(),"vector icon has bounded geometry");
			for (std::size_t i=0;i<glyph.count;++i) {
				const auto l=glyph.lines[i];
				check(std::abs(l.x0)<=1 && std::abs(l.x1)<=1 && std::abs(l.y0)<=1 && std::abs(l.y1)<=1,"icon remains inside its slot");
				check(l.x0!=l.x1 || l.y0!=l.y1,"nondegenerate icon stroke");
			}
		}
		check(t::IconFor("resume")==t::Icon::Play && t::IconFor("settings.watch")==t::Icon::Watch,"icon semantics");
		check(std::string(t::Description("quit")).size()>0,"exit explains destination");
	}
	check(FitScale(2, 200, 30, 100, 25) == 1, "fit by width");
	check(FitScale(2, 50, 40, 100, 20) == 1, "fit by height");
	check(FitScale(2, 50, 20, 100, 40) == 2, "fitting never enlarges");
	{
		using namespace vr::input;
		namespace qc = vr::quest_comfort;
		const auto defaults = qc::Defaults();
		check(defaults.turn.mode == TurnMode::Snap && defaults.turn.snapDegrees == 30.0f, "Quest uses snap by default");
		check(defaults.moveSpeed == 1.4f, "default walking speed unchanged");
		check(qc::ProfileSettings(ComfortProfile::Comfort).turn.mode == TurnMode::Snap &&
			qc::ProfileSettings(ComfortProfile::Free).turn.mode == TurnMode::Smooth, "explicit comfort/free profiles");
		auto old = ProfileSettings(ComfortProfile::Free);
		old.moveSpeed = 1.8f; old.seated = false; old.locomotion = LocomotionMode::Teleport; old.vignette = 0.6f;
		auto migrated = qc::Parse(SerializeComfortSettings(old));
		check(migrated.turn.mode == TurnMode::Snap && migrated.turn.snapDegrees == 30.0f &&
			migrated.turn.smoothDegreesPerSecond == 60.0f, "saved smooth preferences migrate once to snap");
		check(migrated.profile == ComfortProfile::Custom && migrated.moveSpeed == old.moveSpeed &&
			migrated.vignette == old.vignette && !migrated.seated && migrated.locomotion == old.locomotion,
			"migration preserves unrelated preferences");
		check(qc::Parse("mode=smooth\n").turn.mode == TurnMode::Snap, "legacy preferences migrate");
		old.turn.mode = TurnMode::Snap; old.turn.snapDegrees = 45.0f;
		check(qc::Parse(SerializeComfortSettings(old)).turn.snapDegrees == 45.0f, "existing snap angle preserved");
		migrated.turn.mode = TurnMode::Smooth;
		check(qc::Parse(qc::Serialize(migrated)).turn.mode == TurnMode::Smooth, "explicit choice after migration persists");
		check(qc::HasCurrentVersion("quest_turn_v2=1\r\n") && !qc::HasCurrentVersion("quest_turn_v2=10\n"),
			"version marker parsed exactly");
		auto turn = defaults.turn;
		qc::AdjustTurn(turn, -1);
		check(turn.snapDegrees == 15.0f && turn.smoothDegreesPerSecond == 60.0f, "angle changes, not smooth speed");
		qc::AdjustTurn(turn, -1);
		check(turn.snapDegrees == 15.0f, "minimum snap angle");
		turn.mode = TurnMode::Smooth; qc::AdjustTurn(turn, 1);
		check(turn.smoothDegreesPerSecond == 75.0f && turn.snapDegrees == 15.0f, "smooth speed changes independently");
		for (const int hz : {72, 90, 120}) {
			qc::SnapFade fade;
			SnapTurnState stick;
			const float dt = 1.0f / hz;
			float applied = 0.0f;
			int turns = 0;
			for (int i = 0; i < hz; ++i) {
				const float request = UpdateTurn(stick, defaults.turn, true, i == 0 ? 0.0f : 1.0f, dt);
				const float yaw = fade.Step(true, request, dt);
				if (yaw != 0.0f) {
					++turns;
					check(fade.alpha == 1.0f, "discrete yaw committed only at blackout");
				}
				applied += yaw;
			}
			check(turns == 1 && std::abs(applied + 0.5235988f) < 0.0001f && !fade.Busy() && fade.alpha == 0,
				"holding stick turns exactly once, restores vision at every refresh rate");
			UpdateTurn(stick, defaults.turn, true, 0.0f, dt);
			fade.Step(true, UpdateTurn(stick, defaults.turn, true, -1.0f, dt), dt);
			float cancelled = 0;
			for (int i = 0; i < hz; ++i) cancelled += fade.Step(false, 0.0f, dt);
			check(cancelled == 0 && !fade.Busy(), "focus loss before blackout cancels pending yaw");
		}
	}
	{
		using vr::clues::Readability;
		using vr::clues::BrightnessLimit;
		check(Readability("assets/models/imatges/Material.005_baseColor.png", "Material.005") == 0.28f, "chalkboard floor allows visible light changes");
		check(Readability("assets/models/imatges/cuadro_puzle_1.png", "Material.002") == 0.48f, "UAB picture subdued but readable");
		check(BrightnessLimit("assets/models/imatges/cuadro_puzle_1.png", "Material.002") == .68f &&
			BrightnessLimit("assets/models/imatges/Material.005_baseColor.png", "Material.005") == 0 &&
			BrightnessLimit("assets/models/imatges/UAB-split/1.jpg", "Material.001") == 0,
			"only the classroom picture has a brightness ceiling");
		for (int i = 1; i <= 16; ++i)
			check(Readability("assets/models/imatges/UAB-split/" + std::to_string(i) + ".jpg", "Material.001") == 0.90f,
				"each puzzle image tile receives floor");
		check(Readability("assets/models/imatges/UAB-split/17.jpg", "Material.001") == 0 &&
			Readability("assets/models/imatges/UAB-split/1.jpg", "Material") == 0 &&
			Readability("assets/models/imatges/oak_veneer_03_diff_1k.jpg", "Material.019") == 0 &&
			Readability("assets/models/escape_window_glass.png", "escape_window_glass") == 0 &&
			Readability("assets/models/imatges/Material.005_normal.png", "Material.005") == 0,
			"no floor on frames, puzzle sides, glass, invalid tiles or normal maps");
	}
	if (failures == 0) std::cout << "VrMenuTests: PASS\n";
	return failures;
}
