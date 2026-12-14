#pragma once

// Platform-independent model of the VR pause menu: pages, rows, navigation, confirmations and the IP keypad.
// It holds NO game state: every value shown or changed goes through Bindings, supplied by the client that
// owns the real preferences / audio / network (the same actions the desktop menu uses). Presentation
// (panel, pointer, fonts) lives in the Quest client; the desktop keeps its ImGui presentation.

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace vr::menu
{
	enum class Page {
		Title, Main, Settings, VrSettings, GraphicsSettings, AudioSettings, AccessibilitySettings, WatchSettings,
		Multiplayer, Connect, Controls, Credits, ConfirmQuit
	};
	enum class RowKind { Button, Choice, Info };

	struct Row
	{
		std::string id;
		std::string label;
		RowKind kind{RowKind::Button};
		bool enabled{true};
		bool danger{false};
	};

	struct Bindings
	{
		std::function<void()> start;
		std::function<void()> returnTitle;
		std::function<void()> resume;                                  // close the menu and return to the game
		std::function<void()> quit;                                    // leave the application (after confirmation)
		std::function<void(const std::string& id, int step)> adjust;   // change a Choice row (+1 / -1)
		std::function<void(const std::string& id)> activate;           // run a Button row that is not navigation
		std::function<bool(const std::string& id)> enabled;            // row availability (default: enabled)
		std::function<bool(const std::string& address)> addressValid;  // "ip:port" validation (shared network code)
	};

	inline const char* PageTitle(Page page)
	{
		switch (page) {
		case Page::Title: return "ESCAPE THE UAB";
		case Page::Main: return "SECTOR EN PAUSA";
		case Page::Settings: return "OPCIONES";
		case Page::VrSettings: return "REALIDAD VIRTUAL";
		case Page::GraphicsSettings: return "GRÁFICOS";
		case Page::AudioSettings: return "AUDIO";
		case Page::AccessibilitySettings: return "ACCESIBILIDAD";
		case Page::WatchSettings: return "RELOJ Y MISIONES";
		case Page::Multiplayer: return "MULTIJUGADOR";
		case Page::Connect: return "CONECTAR A UNA PARTIDA";
		case Page::Controls: return "CONTROLES";
		case Page::Credits: return "CREDITOS";
		case Page::ConfirmQuit: return "SALIR DEL JUEGO";
		}
		return "";
	}

	inline Page ParentOf(Page page)
	{
		switch (page) {
		case Page::VrSettings: case Page::GraphicsSettings: case Page::AudioSettings: case Page::AccessibilitySettings: case Page::WatchSettings: return Page::Settings;
		case Page::Connect: return Page::Multiplayer;
		case Page::Controls: return Page::Settings;
		case Page::Settings: case Page::Multiplayer: case Page::Credits: case Page::ConfirmQuit: return Page::Main;
		default: return Page::Main;
		}
	}

	inline int ColumnsOf(Page page) { return page == Page::Connect ? 3 : 1; }

	inline std::vector<Row> PageRows(Page page)
	{
		const auto button = [](const char* id, const char* label, bool danger = false) { return Row{id, label, RowKind::Button, true, danger}; };
		const auto choice = [](const char* id, const char* label) { return Row{id, label, RowKind::Choice, true, false}; };
		const auto info = [](const char* id, const char* label) { return Row{id, label, RowKind::Info, true, false}; };
		switch (page) {
		case Page::Title:
			return {button("play", "JUGAR"), button("multiplayer", "MULTIJUGADOR"), button("settings", "OPCIONES"),
				button("credits", "CREDITOS"), button("quit", "SALIR", true)};
		case Page::Main:
			return {button("resume", "REANUDAR"), button("notes", "RELEER NOTAS"), button("settings", "OPCIONES"), button("title", "MENU PRINCIPAL"),
				info("run.status", ""), info("update.status", "")};
		case Page::Settings:
			return {button("settings.vr", "Realidad virtual"), button("settings.graphics", "Gráficos"), button("settings.audio", "Audio"),
				button("settings.access", "Accesibilidad"), button("settings.watch", "Reloj y misiones"), button("controls", "Controles"), button("settings.network", "Multijugador"), button("back", "Atrás")};
		case Page::VrSettings:
			return {choice("vr.profile", "Perfil de confort"), choice("vr.locomotion", "Desplazamiento"), choice("vr.walkspeed", "Velocidad al caminar"),
				choice("vr.turnmode", "Tipo de giro"), choice("vr.turnspeed", "Ángulo / velocidad"), choice("vr.vignette", "Viñeta de confort"),
				choice("vr.posture", "Postura"), button("vr.recenter", "Recentrar altura y posición"), button("back", "Atrás")};
		case Page::GraphicsSettings:
			return {choice("gfx.shader", "Shader de escena"), choice("gfx.pointer", "Rayo del puntero"),
				choice("gfx.exposure", "Brillo (Quest)"), choice("gfx.headlamp", "Linterna frontal"),
				choice("gfx.dust", "Polvo en las luces"),
				info("gfx.info1", "Quest: nativo, sin pixelado. PC: experimental."), button("back", "Atrás")};
		case Page::AudioSettings:
			return {choice("audio.master", "Volumen general"), choice("audio.voices", "Voces y ambiente (Hirity)"),
				choice("audio.effects", "Pasos y puertas"), choice("audio.ambience", "Viento ambiental"),
				choice("audio.music", "Música"), button("back", "Atrás")};
		case Page::WatchSettings:
			return {choice("watch.mode", "Mostrar reloj"), choice("watch.missions", "Mostrar misiones"), choice("watch.sound", "Aviso sonoro"), choice("watch.haptic", "Vibración"),
				info("watch.hint", "Mira la muñeca izquierda (reloj) o derecha (misiones)."), info("watch.hour", "Cada hora son 100 segundos activos."),
				button("back", "Atrás")};
		case Page::AccessibilitySettings:
			return {choice("acc.subtitles", "Subtítulos"), choice("acc.captions", "Describir sonidos"), choice("acc.textsize", "Tamaño del texto"),
				choice("acc.hints", "Ayudas de interacción"), choice("acc.scares", "Sustos intensos"), choice("acc.tutorial", "Tutorial"),
				button("acc.tutorial.reset", "Repetir el tutorial"), button("back", "Atrás")};
		case Page::Multiplayer:
			return {info("net.status", ""), info("net.players", ""), button("net.host", "Crear partida (anfitrión)"),
				button("net.connect", "Conectar a una partida"), button("net.disconnect", "Desconectar"), button("back", "Atrás")};
		case Page::Connect: {
			std::vector<Row> rows;
			for (const char* key : {"1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", ":"}) rows.push_back({std::string("key.") + key, key, RowKind::Button, true, false});
			rows.push_back({"key.del", "Borrar", RowKind::Button, true, false});
			rows.push_back({"net.join", "Conectar", RowKind::Button, true, false});
			rows.push_back({"back", "Atrás", RowKind::Button, true, false});
			return rows;
		}
		case Page::Controls:
			return {info("c1", "Joystick izquierdo: moverte según la mirada"), info("c2", "  (o apuntar y soltar para teletransportarte)"),
				info("c3", "Joystick derecho: girar"), info("c4", "Gatillo derecho: abrir puertas, puzles y confirmar"),
				info("c5", "Grip derecho: agarrar y soltar objetos"), info("c6", "Gatillo con objeto: mantener y soltar = lanzar"),
				info("c7", "Botón Menú (izquierdo): pausa"), info("c8", "Mira el mando izquierdo para ver la hora"), button("back", "Atrás")};
		case Page::Credits:
			return {info("credits.project", "PROYECTO ACADEMICO / UAB"), info("credits.subject", "Desarrollado para la asignatura VGI"),
				info("credits.game", "ESCAPE THE UAB"), info("credits.about", "Proyecto colaborativo de videojuego 3D"),
				info("credits.tech", "C++20 / OpenGL / Dear ImGui / OpenXR"), info("credits.year", "Universitat Autonoma de Barcelona / 2026"), button("back", "ATRAS")};
		case Page::ConfirmQuit:
			return {info("quit.ask", "Volverás al inicio de Quest."), button("quit.yes", "Sí, salir", true), button("quit.no", "No, volver al menú")};
		}
		return {};
	}

	class Model
	{
	public:
		explicit Model(Bindings bindings = {}) : bindings_(std::move(bindings)) {}
		void SetBindings(Bindings bindings) { bindings_ = std::move(bindings); }

		bool IsOpen() const { return open_; }
		Page CurrentPage() const { return page_; }
		int Selected() const { return selected_; }
		const std::string& Address() const { return address_; }
		void SetAddress(std::string address) { address_ = std::move(address); }

		void Open() { open_ = true; root_ = Page::Main; GoTo(root_); }
		void OpenTitle() { open_ = true; root_ = Page::Title; GoTo(root_); }
		void Close() { open_ = false; }

		// Rows with availability resolved through the bindings.
		std::vector<Row> Rows() const
		{
			std::vector<Row> rows = PageRows(page_);
			for (Row& row : rows) {
				if (row.kind == RowKind::Info) continue;
				if (row.id == "net.join") row.enabled = bindings_.addressValid && bindings_.addressValid(address_);
				else if (row.id == "key.del") row.enabled = !address_.empty();
				else if (bindings_.enabled) row.enabled = bindings_.enabled(row.id);
			}
			return rows;
		}

		static bool Selectable(const Row& row) { return row.kind != RowKind::Info && row.enabled; }

		void Select(int index)
		{
			const auto rows = Rows();
			if (index >= 0 && index < static_cast<int>(rows.size()) && Selectable(rows[static_cast<std::size_t>(index)])) selected_ = index;
		}

		// Joystick navigation. Lists move one row per step; the keypad moves on its 3-column grid.
		void Move(int dx, int dy)
		{
			const auto rows = Rows();
			if (rows.empty()) return;
			const int columns = ColumnsOf(page_);
			int index = selected_;
			const int count = static_cast<int>(rows.size());
			for (int attempt = 0; attempt < count; ++attempt) {
				if (columns > 1) {
					int row = index / columns, column = index % columns;
					column = (column + dx + columns) % columns;
					const int rowCount = (count + columns - 1) / columns;
					row = (row + dy + rowCount) % rowCount;
					index = std::min(row * columns + column, count - 1);
				} else {
					index = (index + (dy != 0 ? dy : dx) + count) % count;
				}
				if (Selectable(rows[static_cast<std::size_t>(index)])) { selected_ = index; return; }
				if (dx == 0 && dy == 0) return;
			}
		}

		void Activate(int index)
		{
			const auto rows = Rows();
			if (index < 0 || index >= static_cast<int>(rows.size())) return;
			const Row& row = rows[static_cast<std::size_t>(index)];
			if (!Selectable(row) || row.kind == RowKind::Choice) return;
			const std::string& id = row.id;
			if (id == "back") { Back(); return; }
			if (id == "play") { Close(); if (bindings_.start) bindings_.start(); return; }
			if (id == "title") { OpenTitle(); if (bindings_.returnTitle) bindings_.returnTitle(); return; }
			if (id == "credits") { GoTo(Page::Credits); return; }
			if (id == "resume") { Close(); if (bindings_.resume) bindings_.resume(); return; }
			// Closes the menu and lets the game open the reader; the LAN clock never pauses for it.
			if (id == "notes") { Close(); if (bindings_.resume) bindings_.resume(); if (bindings_.activate) bindings_.activate(id); return; }
			if (id == "settings") { GoTo(Page::Settings); return; }
			if (id == "settings.vr") { GoTo(Page::VrSettings); return; }
			if (id == "settings.graphics") { GoTo(Page::GraphicsSettings); return; }
			if (id == "settings.audio") { GoTo(Page::AudioSettings); return; }
			if (id == "settings.watch") { GoTo(Page::WatchSettings); return; }
			if (id == "settings.access") { GoTo(Page::AccessibilitySettings); return; }
			if (id == "multiplayer" || id == "settings.network") { multiplayerParent_ = page_; GoTo(Page::Multiplayer); return; }
			if (id == "controls") { GoTo(Page::Controls); return; }
			if (id == "net.connect") { GoTo(Page::Connect); return; }
			if (id == "quit") { GoTo(Page::ConfirmQuit); selected_ = 2; return; }   // default to the safe answer
			if (id == "quit.no") { GoTo(root_); return; }
			if (id == "quit.yes") { if (bindings_.quit) bindings_.quit(); return; }
			if (id == "key.del") { if (!address_.empty()) address_.pop_back(); return; }
			if (id.rfind("key.", 0) == 0) { if (address_.size() < 21) address_ += id.substr(4); return; }
			if (id == "net.join") {
				if (bindings_.activate) bindings_.activate(id);
				GoTo(Page::Multiplayer);
				return;
			}
			if (bindings_.activate) bindings_.activate(id);
		}

		void Adjust(int index, int step)
		{
			const auto rows = Rows();
			if (index < 0 || index >= static_cast<int>(rows.size())) return;
			const Row& row = rows[static_cast<std::size_t>(index)];
			if (row.kind != RowKind::Choice || !row.enabled || step == 0) return;
			if (bindings_.adjust) bindings_.adjust(row.id, step > 0 ? 1 : -1);
		}

		// Back button / "Atrás": one level up; from the main page it resumes the game.
		void Back()
		{
			if (page_ == Page::Main) { Close(); if (bindings_.resume) bindings_.resume(); return; }
			if (page_ == Page::Title) return; // Back cannot start a game.
			if (page_ == Page::Multiplayer) { GoTo(multiplayerParent_); return; }
			const Page parent = ParentOf(page_);
			GoTo(parent == Page::Main ? root_ : parent);
		}

	private:
		void GoTo(Page page)
		{
			page_ = page;
			selected_ = 0;
			const auto rows = Rows();
			for (int i = 0; i < static_cast<int>(rows.size()); ++i) if (Selectable(rows[static_cast<std::size_t>(i)])) { selected_ = i; break; }
		}

		Bindings bindings_;
		bool open_{false};
		Page page_{Page::Main};
		Page root_{Page::Main}, multiplayerParent_{Page::Main};
		int selected_{0};
		std::string address_{"192.168.1.10:7777"};
	};
}
