#pragma once

// Single source of truth for what each DualShock 4 control does in the game. The controller guide (menus), the
// on-screen prompt texts (FormatPrompt) and the tests all read this table, so the picture, the labels and the
// prompts cannot drift apart. The actual input mapping lives in GamepadInput.cpp (PollGamepad); when it changes,
// this table changes with it (PadBindingsTests checks the names and layout).
#include <array>

namespace app::input {

enum class PadControl { Touchpad, Dpad, LeftStick, RightStick, ShouldersUnused, R2, Options, Triangle, Square, Circle, Cross };
enum class LabelSlot { Left, Right, Top, Bottom };

struct PadBinding {
	PadControl control;
	const char* prompt;   // short name used inside prompts, e.g. "[Cuadrado]"
	const char* guide;    // text of the callout in the controller guide
	float anchorX, anchorY; // position of the control on ds4_front.png, normalised to the picture (0..1)
	LabelSlot slot;
	bool used;            // false: shown dimmed (the game does not use it)
};

inline const std::array<PadBinding, 11>& Bindings() {
	// Anchors were measured on assets/ui/ds4_front.png (top view, 1400 x 932 px).
	static const std::array<PadBinding, 11> table{{
		{PadControl::Touchpad,        "Panel tactil", "Panel tactil (pulsar): misiones y cordura", 0.493f, 0.166f, LabelSlot::Top,    true},
		{PadControl::Dpad,            "Cruceta",      "Cruceta: navegar menus",                      0.179f, 0.231f, LabelSlot::Left,   true},
		{PadControl::LeftStick,       "Stick izq.",   "Stick izq.: mover  |  L3: correr",            0.321f, 0.413f, LabelSlot::Left,   true},
		{PadControl::RightStick,      "Stick der.",   "Stick der.: camara",                          0.654f, 0.413f, LabelSlot::Right,  true},
		{PadControl::ShouldersUnused, "L1/R1/L2",     "L1 / R1 / L2: sin uso",                       0.165f, 0.040f, LabelSlot::Left,   false},
		{PadControl::R2,              "R2",           "R2: cargar y lanzar (mantener y soltar)",     0.805f, 0.035f, LabelSlot::Right,  true},
		{PadControl::Options,         "Options",      "Options: abrir / cerrar pausa",               0.696f, 0.097f, LabelSlot::Right,  true},
		{PadControl::Triangle,        "Triangulo",    "Triangulo: linterna",                         0.804f, 0.123f, LabelSlot::Right,  true},
		{PadControl::Square,          "Cuadrado",     "Cuadrado: interactuar / coger / soltar",      0.739f, 0.231f, LabelSlot::Bottom, true},
		{PadControl::Circle,          "Circulo",      "Circulo: agacharse (menus: volver)",          0.882f, 0.231f, LabelSlot::Right,  true},
		{PadControl::Cross,           "Cruz",         "Cruz: confirmar en menus",                    0.811f, 0.343f, LabelSlot::Right,  true},
	}};
	return table;
}

inline const PadBinding& Binding(PadControl control) {
	for (const PadBinding& b : Bindings()) if (b.control == control) return b;
	return Bindings()[0];
}

}
