#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace vr::text
{
	// A single bounded traversal for measuring and drawing the same glyph sequence.
	// The Quest atlas uses BMP glyphs; unsupported or malformed input gets '?'.
	template<class Visitor>
	void ForEachCodepoint(std::string_view text, Visitor visit)
	{
		std::size_t i = 0;
		while (i < text.size()) {
			const auto first = static_cast<unsigned char>(text[i++]);
			if (first < 0x80) { visit(std::uint32_t(first)); continue; }
			std::uint32_t cp = 0, minimum = 0;
			std::size_t count = 0;
			if (first >= 0xC2 && first <= 0xDF) { cp = first & 0x1F; count = 1; minimum = 0x80; }
			else if (first >= 0xE0 && first <= 0xEF) { cp = first & 0x0F; count = 2; minimum = 0x800; }
			else if (first >= 0xF0 && first <= 0xF4) { cp = first & 0x07; count = 3; minimum = 0x10000; }
			bool valid = count != 0 && count <= text.size() - i;
			for (std::size_t j = 0; valid && j < count; ++j) {
				const auto byte = static_cast<unsigned char>(text[i + j]);
				if ((byte & 0xC0) != 0x80) valid = false;
				else cp = (cp << 6) | (byte & 0x3F);
			}
			if (!valid) { visit(std::uint32_t('?')); continue; }
			i += count;
			visit(cp >= minimum && cp <= 0xFFFF && !(cp >= 0xD800 && cp <= 0xDFFF) ? cp : std::uint32_t('?'));
		}
	}

	template<class Advance>
	float Measure(std::string_view text, Advance advance)
	{
		float width = 0.0f;
		ForEachCodepoint(text, [&](std::uint32_t cp) { width += advance(cp); });
		return width;
	}
}
