#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <glm/glm.hpp>

// Controller diagram of the VR tutorial: the fallback that needs no render model from the runtime.
// Labels follow the real action mapping (left stick moves, right stick turns, right trigger interacts and
// throws, grip grabs, left menu pauses, A/B confirm and go back in menus).
namespace vr::controls
{
	enum class Step { Turn, Move, Door, Grab, Throw, NoControllers };
	enum class Button { None, LeftStick, RightStick, RightTrigger, RightGrip };

	inline Button Highlight(Step step)
	{
		switch (step) {
			case Step::Turn: return Button::RightStick;
			case Step::Move: return Button::LeftStick;
			case Step::Door: case Step::Throw: return Button::RightTrigger;
			case Step::Grab: return Button::RightGrip;
			default: return Button::None;
		}
	}

	// Canvas coordinates: centred, y grows downwards, about 760 x 420 units.
	template <class Canvas>
	void Draw(Canvas& canvas, Step step, const char* instruction, bool teleport, float seconds)
	{
		const glm::vec4 back(.020f, .034f, .040f, .90f), body(.17f, .23f, .25f, 1.0f), part(.36f, .45f, .47f, 1.0f);
		const glm::vec4 line(.45f, .55f, .57f, .9f), text(.93f, .95f, .94f, 1.0f), dim(.62f, .70f, .72f, 1.0f);
		const glm::vec4 gold(1.0f, .80f, .34f, 1.0f), mint(.46f, .90f, .77f, 1.0f);
		const Button active = Highlight(step);
		const float pulse = 0.5f + 0.5f * std::sin(seconds * 4.0f);

		const auto fitted = [&](float centre, float y, float width, const std::string& value, float scale, const glm::vec4& colour) {
			const float w = canvas.CanvasTextWidth(value, scale);
			if (w > width) scale *= width / w;
			canvas.CanvasText(centre - canvas.CanvasTextWidth(value, scale) * 0.5f, y, value, scale, colour);
		};
		const auto disc = [&](float x, float y, float r, const glm::vec4& colour) {
			canvas.CanvasChamferedRect(x - r, y - r, x + r, y + r, r * 0.6f, colour);
		};
		const auto key = [&](float x, float y, float r, Button id) {
			if (id != Button::None && id == active) disc(x, y, r + 4.0f + 3.0f * pulse, glm::vec4(gold.r, gold.g, gold.b, .45f));
			disc(x, y, r, id != Button::None && id == active ? gold : part);
		};
		// Leader line from a control to its label; the label sits outside the controller, never behind it.
		const auto label = [&](float fromX, float fromY, float side, float y, const std::string& value, Button id) {
			const bool on = id != Button::None && id == active;
			const float edge = side * 196.0f;
			canvas.CanvasLine(fromX, fromY, edge, y + 11.0f, on ? 3.0f : 1.6f, on ? gold : line);
			fitted(side * 288.0f, y, 176.0f, value, 1.25f, on ? gold : text);
		};

		canvas.CanvasChamferedRect(-388, -210, 388, 212, 18, back);
		fitted(0, -200, 700, "TUTORIAL: TUS MANDOS", 1.6f, mint);

		for (const float side : { -1.0f, 1.0f }) {
			const float cx = side * 92.0f;
			canvas.CanvasChamferedRect(cx - 24, -38, cx + 24, 82, 18, body);                // handle
			disc(cx, -58, 54, body);                                                        // face
			fitted(cx, 86, 110, side < 0 ? "IZQUIERDO" : "DERECHO", 1.0f, dim);
		}
		// Right trigger and grip (front and inner side of the right controller).
		if (active == Button::RightTrigger) canvas.CanvasChamferedRect(68, -132, 116, -100, 8, glm::vec4(gold.r, gold.g, gold.b, .35f + .3f * pulse));
		canvas.CanvasChamferedRect(74, -126, 110, -108, 6, active == Button::RightTrigger ? gold : part);
		if (active == Button::RightGrip) canvas.CanvasChamferedRect(52, -2, 82, 58, 8, glm::vec4(gold.r, gold.g, gold.b, .35f + .3f * pulse));
		canvas.CanvasChamferedRect(58, 4, 76, 52, 6, active == Button::RightGrip ? gold : part);
		key(-92, -74, 17, Button::LeftStick);
		key(-66, -36, 6, Button::None);                       // left menu button
		key(74, -74, 17, Button::RightStick);
		key(116, -54, 8, Button::None);                       // A
		key(116, -78, 8, Button::None);                       // B
		canvas.CanvasText(111, -61, "A", 0.75f, back);
		canvas.CanvasText(111, -85, "B", 0.75f, back);

		label(-108, -76, -1.0f, -116, teleport ? "Empujar y soltar: teletransporte" : "Joystick: moverte (pulsado: correr)", Button::LeftStick);
		label(-72, -36, -1.0f, -36, "Menú: pausa", Button::None);
		label(92, -117, 1.0f, -160, "Gatillo: interactuar", Button::RightTrigger);
		label(88, -82, 1.0f, -122, "Joystick: girar", Button::RightStick);
		label(122, -78, 1.0f, -84, "B: volver (menú)", Button::None);
		label(122, -54, 1.0f, -46, "A: confirmar (menú)", Button::None);
		label(70, 30, 1.0f, 20, "Lateral (grip): agarrar", Button::RightGrip);

		fitted(0, 118, 730, instruction ? instruction : "", 1.75f, step == Step::NoControllers ? text : gold);
		fitted(0, 170, 730, "Omitir o repetir: botón de menú > Opciones > Accesibilidad > Tutorial", 1.0f, dim);
	}
}
