#pragma once

// Quest immersive presentation: which saved preferences still mean something.

#include <optional>

namespace vr::immersive {

// Written by every build with the immersive interface. A preferences file without it was saved by a build
// that wrote subtitles=1 and captions=1 as defaults on any change, so those two are not a choice.
inline constexpr char kPrefsMarker[] = "immersive_ui";

struct TextPrefs {
	bool subtitles = false;
	bool captions = false;
};

inline TextPrefs ResolveTextPrefs(bool hasMarker, std::optional<bool> subtitles, std::optional<bool> captions) {
	if (!hasMarker) return {};
	return {subtitles.value_or(false), captions.value_or(false)};
}

} // namespace vr::immersive
