#pragma once

// Inventory grid shown with the missions sheet (Tab). Drawing only: the items and their icons are lent by
// src/app. Rust-style cells; an item shows its top-down picture with the name underneath.
#include "imgui.h"
#include "src/ui/InventoryLayout.h"

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <span>

namespace runtimeui
{
	struct InventoryItemView
	{
		const char* name = "";
		ImTextureID icon = nullptr;   // nullptr: no picture, only the name
	};

	// `layout` comes from ComputeTabLayout, which keeps the grid clear of the missions sheet. `switchHint` (e.g.
	// "[I] Misiones") is written in the title row when the inventory is a page of its own.
	inline void DrawInventoryPanel(std::span<const InventoryItemView> items, ImFont* font, const InventoryLayout& layout,
		const char* switchHint = nullptr)
	{
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		const ImVec2 origin = viewport->Pos;
		if (!layout.valid) return;
		if (!font) font = ImGui::GetFont();
		const float s = layout.scale;
		ImDrawList* d = ImGui::GetForegroundDrawList();
		const ImVec2 topLeft(origin.x + layout.rect.x, origin.y + layout.rect.y);
		const ImVec2 bottomRight(topLeft.x + layout.rect.w, topLeft.y + layout.rect.h);

		d->AddRectFilled(topLeft, bottomRight, IM_COL32(11, 17, 18, 246));
		d->AddRect(topLeft, bottomRight, IM_COL32(90, 99, 91, 170), 0.0f, 0, std::max(1.0f, s));
		d->AddRectFilled(topLeft, ImVec2(bottomRight.x, topLeft.y + 3.0f * s), IM_COL32(240, 202, 101, 255));

		const auto text = [&](ImVec2 pos, const char* value, ImU32 color, float px, float available) {
			const float measured = font->CalcTextSizeA(px, FLT_MAX, 0.0f, value).x;
			const float fitted = measured > available && measured > 0.0f ? px * available / measured : px;
			d->AddText(font, fitted, ImVec2(pos.x + 1.5f * s, pos.y + 1.5f * s), IM_COL32(0, 0, 0, 240), value);
			d->AddText(font, fitted, pos, color, value);
			return font->CalcTextSizeA(fitted, FLT_MAX, 0.0f, value).x;
		};
		if (layout.header > 0.0f)
		{
			const float room = layout.rect.w - 2.0f * layout.padding;
			// The page hint always gets its share of the title row (up to 45 %), so it is never left out or cut.
			float hintWidth = 0.0f;
			const float hintPx = 14.0f * s;
			if (switchHint)
				hintWidth = std::min(room * 0.45f, font->CalcTextSizeA(hintPx, FLT_MAX, 0.0f, switchHint).x);
			text(ImVec2(topLeft.x + layout.padding, topLeft.y + 10.0f * s), "INVENTARIO",
				IM_COL32(232, 230, 217, 255), 20.0f * s, std::max(1.0f, room - hintWidth - (switchHint ? 6.0f * s : 0.0f)));
			if (switchHint)
				text(ImVec2(topLeft.x + layout.rect.w - layout.padding - hintWidth, topLeft.y + 14.0f * s), switchHint,
					IM_COL32(155, 151, 142, 230), hintPx, hintWidth);
		}

		const float gridTop = topLeft.y + layout.header + layout.padding * (layout.header > 0.0f ? 0.5f : 1.0f);
		for (int index = 0; index < layout.columns * layout.rows; ++index)
		{
			const int column = index % layout.columns, row = index / layout.columns;
			const ImVec2 a(topLeft.x + layout.padding + column * (layout.slot + layout.gap),
				gridTop + row * (layout.slot + layout.gap));
			const ImVec2 b(a.x + layout.slot, a.y + layout.slot);
			const bool filled = static_cast<std::size_t>(index) < items.size();
			d->AddRectFilled(a, b, filled ? IM_COL32(44, 52, 50, 255) : IM_COL32(26, 33, 33, 255));
			d->AddRect(a, b, filled ? IM_COL32(150, 148, 120, 230) : IM_COL32(62, 70, 66, 230), 0.0f, 0, std::max(1.0f, s));
			// Rust-like bevel: a lighter top edge and a darker bottom edge.
			d->AddLine(ImVec2(a.x + 1.0f, a.y + 1.0f), ImVec2(b.x - 1.0f, a.y + 1.0f), IM_COL32(255, 255, 255, 28));
			d->AddLine(ImVec2(a.x + 1.0f, b.y - 1.0f), ImVec2(b.x - 1.0f, b.y - 1.0f), IM_COL32(0, 0, 0, 120));
			if (!filled) continue;
			const InventoryItemView& item = items[static_cast<std::size_t>(index)];
			const float labelPx = std::max(11.0f, layout.slot * 0.2f);
			const float labelH = labelPx + 3.0f * s;
			if (item.icon)
			{
				const float side = std::min(layout.slot - 8.0f * s, layout.slot - labelH - 4.0f * s);
				const ImVec2 imgA(a.x + (layout.slot - side) * 0.5f, a.y + 3.0f * s);
				d->AddImage(item.icon, imgA, ImVec2(imgA.x + side, imgA.y + side));
			}
			const float labelWidth = font->CalcTextSizeA(labelPx, FLT_MAX, 0.0f, item.name).x;
			const float fitted = std::min(labelWidth, layout.slot - 4.0f * s);
			text(ImVec2(a.x + (layout.slot - fitted) * 0.5f, b.y - labelH - 1.0f * s), item.name,
				IM_COL32(232, 230, 217, 255), labelPx, layout.slot - 4.0f * s);
		}
	}
}
