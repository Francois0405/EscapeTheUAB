#pragma once

// Geometry of the Tab screen: the missions sheet drawn by QuestPanel.h (centred, 560 design pixels wide, height
// that depends on its rows) and the inventory grid. QuestPanel.h must stay identical to the integration branch,
// so the sheet's geometry is mirrored here from its source (QuestSheetHeight) and the sheet is steered only
// through the scale passed to DrawQuestPanel.
//
// General rule: the two panels never overlap and neither is cut by the screen, at any window size, UI scale
// and amount of content. The layout degrades in this order and takes the first that fits:
//   1. Side:      4x3 grid at the left of the sheet.
//   2. Stacked:   6x2 grid under the sheet; the sheet shrinks (never below kSheetScaleFloor) to make room.
//   3. Compact:   6x1 grid without title under the sheet (tried at each sheet scale after the 6x2 grid).
//   4. Exclusive: one section at a time (the missions sheet, or the inventory alone), switched with a key; the
//                 sheet page carries a hint band under it, the inventory page carries the hint in its title.
//                 This is the last resort and it ALWAYS works: each page shrinks to fit (the sheet down to
//                 QuestPanel's own minimum scale), and if the sheet still does not fit at that scale the oldest rows
//                 are left out (completed first, then pending, then warnings; the current objective always stays).
//                 The hint band is always inside the screen, so the player can reach both sections in any window.
//                 `fits` is false only when something is still clipped.
// No ImGui here: everything is a pure function of the viewport, the UI scale and the sheet's row counts.
#include <algorithm>

namespace runtimeui
{
	inline constexpr int kInventorySlots = 12;
	inline constexpr float kSheetScaleFloor = 0.6f;   // below this the sheet text stops being readable
	inline constexpr float kSheetScaleMin = 0.5f;     // QuestPanel's own lower limit; exclusive pages may go this low
	inline constexpr float kHintBand = 26.0f;         // height reserved under the sheet for the page hint
	inline constexpr float kScreenMargin = 12.0f;
	// Smallest logical window (width x height, with realistic content: up to 6 objectives and 3 warnings) for
	// which a complete layout is guaranteed. Smaller windows report fits = false and draw only the sheet.
	inline constexpr float kMinSupportedWidth = 480.0f;
	inline constexpr float kMinSupportedHeight = 320.0f;

	struct Rect
	{
		float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
		float Right() const { return x + w; }
		float Bottom() const { return y + h; }
	};

	inline bool Overlaps(const Rect& a, const Rect& b)
	{
		return a.x < b.Right() && b.x < a.Right() && a.y < b.Bottom() && b.y < a.Bottom();
	}

	inline bool InsideScreen(const Rect& r, float viewportW, float viewportH)
	{
		return r.x >= -0.01f && r.y >= -0.01f && r.Right() <= viewportW + 0.01f && r.Bottom() <= viewportH + 0.01f;
	}

	struct QuestSheetCounts { int pending = 0, completed = 0, warnings = 0; };

	struct InventoryLayout
	{
		Rect rect;                                                // panel rectangle, top-left origin
		float slot = 0.0f, gap = 0.0f, padding = 0.0f, header = 0.0f;   // header 0: no title (compact row)
		float scale = 1.0f;                                       // scale of the text drawn in the panel
		int columns = 4, rows = 3;
		bool valid = false;
	};

	enum class TabMode { Side, Stacked, Compact, Exclusive };

	struct TabLayout
	{
		TabMode mode = TabMode::Side;
		float sheetScale = 1.0f;     // pass this as the UI scale of DrawQuestPanel
		Rect sheet;                  // where DrawQuestPanel puts the sheet at that scale
		InventoryLayout inventory;   // in Exclusive mode: the inventory page (the sheet is not drawn on it)
		Rect hint;                   // Exclusive mode, sheet page: band under the sheet for the "switch page" hint
		QuestSheetCounts sheetCounts;   // rows the sheet is asked to show; fewer than the model only in Exclusive mode
		bool fits = false;           // false only for windows too small for any readable layout
	};

	// Same scale rule as DrawQuestPanel.
	inline float QuestSheetScale(float uiScale, float viewportW, float viewportH)
	{
		return std::clamp(std::min({uiScale, viewportW / 640.0f, viewportH / 600.0f}), 0.5f, 2.5f);
	}

	// Mirror of the height computed in DrawQuestPanel: title, current objective, optional pending and completed
	// lists, sanity, optional warnings and the footer (`clamped` applies the same limit to the screen).
	// `fontBase` is ImGui::GetFontSize().
	inline float QuestSheetContentHeight(const QuestSheetCounts& counts, float fontBase, float s)
	{
		const float rowH = std::max(20.0f * s, fontBase * 1.35f * s);
		float height = 74.0f * s;
		height += 28.0f * s + rowH * 1.4f;
		if (counts.pending > 0) height += 28.0f * s + rowH * static_cast<float>(counts.pending);
		if (counts.completed > 0) height += 28.0f * s + rowH * static_cast<float>(counts.completed);
		height += 28.0f * s + 54.0f * s;
		if (counts.warnings > 0) height += 28.0f * s + rowH * static_cast<float>(counts.warnings);
		height += 58.0f * s;
		return height;
	}

	inline float QuestSheetHeight(const QuestSheetCounts& counts, float fontBase, float s, float viewportH)
	{
		return std::min(QuestSheetContentHeight(counts, fontBase, s), viewportH - 24.0f);
	}

	inline Rect QuestSheetRect(float viewportW, float viewportH, float s, const QuestSheetCounts& counts, float fontBase)
	{
		const float width = std::min(560.0f * s, viewportW - 24.0f);
		return {(viewportW - width) * 0.5f, std::max(12.0f, viewportH * 0.5f - 270.0f * s), width,
			QuestSheetHeight(counts, fontBase, s, viewportH)};
	}

	namespace detail
	{
		inline InventoryLayout MakeInventory(int columns, int rows, float slot, float s, bool title)
		{
			InventoryLayout layout;
			layout.columns = columns;
			layout.rows = rows;
			layout.scale = s;
			layout.slot = slot;
			layout.gap = std::max(2.0f, 4.0f * s);
			layout.padding = std::max(6.0f, title ? 12.0f * s : 6.0f * s);
			layout.header = title ? 30.0f * s : 0.0f;
			layout.rect.w = 2.0f * layout.padding + columns * slot + (columns - 1) * layout.gap;
			layout.rect.h = layout.header + layout.padding * (title ? 1.5f : 2.0f) + rows * slot + (rows - 1) * layout.gap;
			layout.valid = true;
			return layout;
		}

		// Sheet scale: the largest <= s whose content fits the viewport height (QuestPanel would clip it otherwise).
		inline float FitSheetScale(float s, const QuestSheetCounts& counts, float fontBase, float viewportH,
			float floor = kSheetScaleFloor)
		{
			const float original = s;
			for (; s > floor; s -= 0.02f)
			{
				const float top = std::max(12.0f, viewportH * 0.5f - 270.0f * s);
				if (top + QuestSheetContentHeight(counts, fontBase, s) <= viewportH - 12.0f) return s;
			}
			return std::min(original, floor);
		}

		// Inventory page of the exclusive mode: the grid alone, centred, as large as the window allows.
		inline InventoryLayout MakeInventoryPage(float viewportW, float viewportH, float s)
		{
			const float gap = std::max(2.0f, 4.0f * s), padding = std::max(6.0f, 12.0f * s), header = 30.0f * s;
			const float byWidth = (viewportW - 2.0f * kScreenMargin - 2.0f * padding - 3.0f * gap) / 4.0f;
			const float byHeight = (viewportH - 2.0f * kScreenMargin - header - 1.5f * padding - 2.0f * gap) / 3.0f;
			const float slot = std::max(0.0f, std::min({64.0f * s, byWidth, byHeight}));
			InventoryLayout layout = MakeInventory(4, 3, slot, s, true);
			layout.rect.x = (viewportW - layout.rect.w) * 0.5f;
			layout.rect.y = (viewportH - layout.rect.h) * 0.5f;
			return layout;
		}
	}

	inline TabLayout ComputeTabLayout(float viewportW, float viewportH, float uiScale,
		const QuestSheetCounts& counts, float fontBase)
	{
		TabLayout layout;
		if (viewportW <= 8.0f || viewportH <= 8.0f) return layout;
		constexpr float minSideSlot = 40.0f, minStackSlot = 26.0f;
		layout.sheetCounts = counts;
		const float s0 = QuestSheetScale(uiScale, viewportW, viewportH);
		const float sBase = detail::FitSheetScale(s0, counts, fontBase, viewportH);

		// 1. Side: 4 x 3 cells in the free strip to the left of the sheet, at the full scale.
		{
			const Rect sheet = QuestSheetRect(viewportW, viewportH, sBase, counts, fontBase);
			const float gap = std::max(2.0f, 4.0f * sBase), padding = std::max(6.0f, 12.0f * sBase);
			const float available = sheet.x - 2.0f * kScreenMargin;
			const float slot = std::min(64.0f * sBase, (available - 2.0f * padding - 3.0f * gap) / 4.0f);
			if (slot >= minSideSlot)
			{
				layout.mode = TabMode::Side;
				layout.sheetScale = sBase;
				layout.sheet = sheet;
				layout.inventory = detail::MakeInventory(4, 3, slot, sBase, true);
				layout.inventory.rect.x = sheet.x - kScreenMargin - layout.inventory.rect.w;
				layout.inventory.rect.y = std::min(sheet.y,
					std::max(kScreenMargin, viewportH - kScreenMargin - layout.inventory.rect.h));
				layout.fits = InsideScreen(layout.inventory.rect, viewportW, viewportH) && !Overlaps(layout.inventory.rect, sheet);
				if (layout.fits) return layout;
			}
		}

		// 2 and 3. Under the sheet: 6x2 with title, else 6x1 without it, shrinking the sheet until one fits.
		for (float s = sBase;; s = std::max(kSheetScaleFloor, s - 0.02f))
		{
			const Rect sheet = QuestSheetRect(viewportW, viewportH, s, counts, fontBase);
			const float gap = std::max(2.0f, 4.0f * s), padding = std::max(6.0f, 12.0f * s);
			const float narrow = sheet.w - 2.0f * padding - 5.0f * gap;
			for (int variant = 0; variant < 2; ++variant)
			{
				const bool compact = variant == 1;
				const float slot = std::min(48.0f * s, narrow / 6.0f);
				if (slot < minStackSlot) continue;
				InventoryLayout inventory = detail::MakeInventory(6, compact ? 1 : 2, slot, s, !compact);
				inventory.rect.x = sheet.x + (sheet.w - inventory.rect.w) * 0.5f;
				inventory.rect.y = sheet.Bottom() + kScreenMargin * 0.5f;
				if (inventory.rect.Bottom() <= viewportH - kScreenMargin && inventory.rect.Right() <= viewportW &&
					inventory.rect.x >= 0.0f)
				{
					layout.mode = compact ? TabMode::Compact : TabMode::Stacked;
					layout.sheetScale = s;
					layout.sheet = sheet;
					layout.inventory = inventory;
					layout.fits = true;
					return layout;
				}
			}
			if (s <= kSheetScaleFloor) break;
		}

		// 4. Exclusive pages. Sheet page: as large as possible with a hint band under it.
		layout.mode = TabMode::Exclusive;
		// The page is shrunk (down to QuestPanel's minimum scale, however small) until it and its hint fit.
		float s = detail::FitSheetScale(s0, counts, fontBase, viewportH, kSheetScaleMin);
		Rect sheet = QuestSheetRect(viewportW, viewportH, s, counts, fontBase);
		while (sheet.Bottom() + kHintBand > viewportH - kScreenMargin * 0.5f && s > kSheetScaleMin)
		{
			s = std::max(kSheetScaleMin, s - 0.02f);
			sheet = QuestSheetRect(viewportW, viewportH, s, counts, fontBase);
		}
		// Still too tall at the smallest scale (QuestPanel cannot go lower): leave rows out instead of clipping.
		QuestSheetCounts used = counts;
		const auto room = [&](float scale) {
			return viewportH - kScreenMargin * 0.5f - kHintBand - std::max(12.0f, viewportH * 0.5f - 270.0f * scale);
		};
		while (QuestSheetContentHeight(used, fontBase, s) > room(s))
		{
			if (used.completed > 0) --used.completed;
			else if (used.pending > 0) --used.pending;
			else if (used.warnings > 0) --used.warnings;
			else break;
		}
		sheet = QuestSheetRect(viewportW, viewportH, s, used, fontBase);
		layout.sheetCounts = used;
		layout.sheetScale = s;
		layout.sheet = sheet;
		// The hint is always inside the screen (under the sheet when there is room, else at the bottom edge).
		const float hintH = kHintBand - 4.0f;
		const float hintX = std::clamp(sheet.x, 0.0f, std::max(0.0f, viewportW - 1.0f));
		layout.hint = {hintX, std::max(0.0f, std::min(sheet.Bottom() + 4.0f, viewportH - hintH - 1.0f)),
			std::max(1.0f, std::min(sheet.w, viewportW - hintX)), hintH};
		layout.inventory = detail::MakeInventoryPage(viewportW, viewportH, s0);
		layout.fits = InsideScreen(layout.inventory.rect, viewportW, viewportH) && layout.inventory.slot >= minStackSlot &&
			InsideScreen(layout.hint, viewportW, viewportH) && !Overlaps(layout.hint, layout.sheet) &&
			sheet.Bottom() <= viewportH && QuestSheetContentHeight(used, fontBase, s) <= sheet.h + 0.01f;
		return layout;
	}
}
