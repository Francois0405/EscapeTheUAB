#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace vr::menu::layout
{
	inline constexpr float Width = 1000.0f, Height = 720.0f;
	inline constexpr float FooterTop = 284.0f;
	struct Rect { float x0{}, y0{}, x1{}, y1{}; };
	struct Row { Rect rect{}, left{}, right{}; };

	// Shared between hit testing and rendering. Keep header and footer clear.
	inline std::vector<Row> Make(std::size_t count, bool keypad)
	{
		std::vector<Row> rows(count);
		if (keypad) {
			constexpr float keyW = 180, keyH = 54, gap = 14, startY = -80;
			for (std::size_t i = 0; i < count; ++i) {
				const float cx = (static_cast<int>(i % 3) - 1) * (keyW + gap);
				const float y = startY + static_cast<float>(i / 3) * (keyH + gap);
				rows[i].rect = {cx - keyW / 2, y, cx + keyW / 2, y + keyH};
			}
			return rows;
		}
		constexpr float left = -420, right = 420, startY = -185;
		const float pitch = std::min(60.0f, (FooterTop - 8 - startY) / static_cast<float>(std::max<std::size_t>(1, count)));
		for (std::size_t i = 0; i < count; ++i) {
			const float y = startY + static_cast<float>(i) * pitch, end = y + pitch - 8;
			rows[i] = {{left, y, right, end}, {right - 366, y, right - 322, end}, {right - 52, y, right - 8, end}};
		}
		return rows;
	}

	// VR adaptation: a compact central list of individual text actions, not a panel.
	// Row geometry is stable during hover and is shared by the controller ray.
	inline std::vector<Row> MakePage(std::size_t count, bool keypad, bool pause, bool title = false)
	{
		auto rows = Make(count, keypad);
		if (keypad || (!pause && !title) || count != (title ? 5u : 6u)) return rows;
		const std::size_t actions = title ? 5 : 4;
		for (std::size_t i = 0; i < actions; ++i) {
			const float y = (title ? -140.0f : -130.0f) + static_cast<float>(i) * (title ? 68.0f : 74.0f);
			rows[i] = {{-285.0f, y, 285.0f, y + 56.0f}, {}, {}};
		}
		if (pause) {
			rows[4] = {{-400.0f, 226.0f, 400.0f, 249.0f}, {}, {}};
			rows[5] = {{-400.0f, 251.0f, 400.0f, 275.0f}, {}, {}};
		}
		return rows;
	}

	// Exact hit helper, even when a selection changes colour or outline.
	inline int HitRow(const std::vector<Row>& layout, float x, float y)
	{
		for (std::size_t i = 0; i < layout.size(); ++i) {
			const auto& r = layout[i].rect;
			if (x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1)
				return static_cast<int>(i);
		}
		return -1;
	}

	inline bool Inside(const Rect& r, float x, float y)
	{
		return x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1;
	}

	inline float FitScale(float scale, float width, float height, float maxWidth, float maxHeight)
	{
		const float w = width > 0 ? maxWidth / width : 1.0f;
		const float h = height > 0 ? maxHeight / height : 1.0f;
		return scale * std::clamp(std::min(w, h), 0.0f, 1.0f);
	}
}
