#include "src/app/input/UiPadScript.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

#ifndef ENTORNVGI_UI_SCRIPT_NO_GL
#include "src/app/AppIncludes.h"
#endif

namespace app::input::script {
namespace {
struct Command { std::string name, arg, arg2; float x = 0.0f, y = 0.0f; int frames = 0; float v[5] = {0, 0, 0, 0, 0}; };
DebugHandler debugHandler = nullptr;

bool KnownButton(const std::string& b) {
	static const char* names[] = { "up", "down", "left", "right", "cross", "circle", "square", "triangle", "options", "l3", "r2", "touchpad" };
	return std::any_of(std::begin(names), std::end(names), [&](const char* n) { return b == n; });
}

bool Parse(const std::string& text, std::vector<Command>& out, std::string& error) {
	std::istringstream in(text);
	std::string line;
	int number = 0;
	while (std::getline(in, line)) {
		++number;
		const auto hash = line.find('#');
		if (hash != std::string::npos) line.erase(hash);
		std::istringstream words(line);
		Command c;
		if (!(words >> c.name)) continue;
		bool ok = true;
		if (c.name == "wait") { ok = static_cast<bool>(words >> c.frames); }
		else if (c.name == "press") { ok = static_cast<bool>(words >> c.arg) && KnownButton(c.arg); c.frames = 4; words >> c.frames; }
		else if (c.name == "stick") { ok = static_cast<bool>(words >> c.x >> c.y); c.frames = 4; words >> c.frames; }
		else if (c.name == "shot") { ok = static_cast<bool>(words >> c.arg); }
		else if (c.name == "mouse") { ok = static_cast<bool>(words >> c.x >> c.y); }
		else if (c.name == "click") { c.frames = 3; words >> c.frames; }
		else if (c.name == "tp") { ok = static_cast<bool>(words >> c.v[0] >> c.v[1] >> c.v[2] >> c.v[3]); words >> c.v[4]; }
		else if (c.name == "do") { ok = static_cast<bool>(words >> c.arg); words >> c.arg2; }
		else if (c.name == "quit") {}
		else ok = false;
		if (!ok) { error = "line " + std::to_string(number) + ": " + line; return false; }
		out.push_back(c);
	}
	return true;
}

std::vector<Command> commands;
std::size_t index = 0;
int busy = 0;             // frames left on the current command
bool inHold = false;      // the current command holds a button/stick
bool finished = false;
SimulatedPad pad;
ScriptMouse mouse;
bool mouseHold = false;
std::string pendingShot;
bool pendingQuit = false;
int loaded = -1;          // -1 unknown, 0 inactive, 1 active

void Load() {
	if (loaded != -1) return;
	loaded = 0;
	const char* path = std::getenv("ENTORNVGI_UI_PAD_SCRIPT");
	if (!path || !*path) return;
	std::ifstream file(path);
	std::stringstream buffer;
	buffer << file.rdbuf();
	std::string error;
	if (!file || !Parse(buffer.str(), commands, error)) {
		std::cerr << "ENTORNVGI_UI_PAD_SCRIPT invalido: " << (error.empty() ? path : error) << '\n';
		pendingQuit = true;
	}
	loaded = 1;
}

void Set(SimulatedPad& p, const std::string& b, bool value) {
	if (b == "up") p.up = value; else if (b == "down") p.down = value; else if (b == "left") p.left = value;
	else if (b == "right") p.right = value; else if (b == "cross") p.cross = value; else if (b == "circle") p.circle = value;
	else if (b == "square") p.square = value; else if (b == "triangle") p.triangle = value; else if (b == "options") p.options = value;
	else if (b == "l3") p.l3 = value; else if (b == "r2") p.r2 = value; else if (b == "touchpad") p.touchpad = value;
}
}

void SetDebugHandler(DebugHandler handler) { debugHandler = handler; }
bool Active() { Load(); return loaded == 1; }
const SimulatedPad& Current() { return pad; }
const ScriptMouse& CurrentMouse() { return mouse; }

bool ValidateScript(const std::string& text, std::string& error) {
	std::vector<Command> parsed;
	return Parse(text, parsed, error);
}

void Advance() {
	Load();
	if (loaded != 1) return;
	if (busy > 0) {
		if (--busy == 0 && inHold) { pad = SimulatedPad{}; inHold = false; busy = 3; }  // release, then 3 idle frames
		if (busy == 0 && mouseHold) { mouse.down = false; mouseHold = false; busy = 3; }
		return;
	}
	if (index >= commands.size()) { finished = true; return; }
	const Command& c = commands[index++];
	if (c.name == "wait") busy = std::max(1, c.frames);
	else if (c.name == "press") { Set(pad, c.arg, true); busy = std::max(1, c.frames); inHold = true; }
	else if (c.name == "stick") { pad.stickX = c.x; pad.stickY = c.y; busy = std::max(1, c.frames); inHold = true; }
	else if (c.name == "shot") pendingShot = c.arg;
	else if (c.name == "mouse") { mouse.active = true; mouse.x = c.x; mouse.y = c.y; busy = 2; }
	else if (c.name == "click") { mouse.active = true; mouse.down = true; mouseHold = true; busy = std::max(1, c.frames); }
	else if (c.name == "tp") { if (debugHandler) debugHandler("tp", "", c.v); busy = 2; }
	else if (c.name == "do") { if (debugHandler) debugHandler(c.arg, c.arg2, c.v); busy = 2; }
	else if (c.name == "quit") pendingQuit = true;
}

void AfterUi(GLFWwindow* window) {
	if (loaded != 1) return;
#ifndef ENTORNVGI_UI_SCRIPT_NO_GL
	if (!pendingShot.empty()) {
		const char* dir = std::getenv("ENTORNVGI_UI_CAPTURE");
		if (dir && *dir) {
			std::filesystem::create_directories(dir);
			int w = 0, h = 0;
			glfwGetFramebufferSize(window, &w, &h);
			const std::string png = (std::filesystem::path(dir) / (pendingShot + ".png")).string();
			SOIL_save_screenshot(png.c_str(), SOIL_SAVE_TYPE_PNG, 0, 0, w, h);
		}
		pendingShot.clear();
	}
	if (pendingQuit || finished) glfwSetWindowShouldClose(window, GLFW_TRUE);
#else
	(void)window;
#endif
}
}
